/*
 * SPDX-FileCopyrightText: 2026 esp_cam_sensor_imx contributors
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Adapted for IMX219: continuous camera capture, JPEG snapshots and an
 * automatically refreshing browser view plus one-shot photo sharing between
 * browsers on the same Wi-Fi.
 * Derived from the supplied imx708_wifi_snapshot example (Apache-2.0).
 * No H.264 or fixed frame-rate guarantee. No SD card is used.
 */
#include <stdio.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include "esp_log.h"
#include "esp_check.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "linux/videodev2.h"
#include "esp_video_init.h"
#include "esp_video_device.h"
#include "driver/jpeg_encode.h"
#include "esp_http_server.h"

#include "imx_wifi.h"
#include "ai_engine.h"
#include "photo_store.h"
#include "auto_photo_policy.h"
#include "robot_control.h"
#include "web_control.h"

/* ---- Camera pins (Waveshare ESP32-P4-WIFI6) ----------------------------- */
#define CAM_SCCB_I2C_PORT   0
#define CAM_SCCB_SCL_PIN    8
#define CAM_SCCB_SDA_PIN    7
#define CAM_SCCB_FREQ_HZ    100000
#define CAM_RESET_PIN       (-1)
#define CAM_PWDN_PIN        (-1)

#define CAM_DEV_PATH        ESP_VIDEO_MIPI_CSI_DEVICE_NAME
#define BUFFER_COUNT        2

#define JPEG_QUALITY        75
#define CAMERA_WIDTH        640
#define CAMERA_HEIGHT       480
#define AI_INPUT_WIDTH      320
#define AI_INPUT_HEIGHT     320
#define QR_INPUT_WIDTH      640
#define QR_INPUT_HEIGHT     480
#define AI_INTERVAL_MS      1000
#define QR_INTERVAL_MS      350


static const char *TAG = "imx219_wifi";

static const esp_video_init_csi_config_t csi_config[] = {{
    .sccb_config = {
        .init_sccb = true,
        .i2c_config = { .port = CAM_SCCB_I2C_PORT, .scl_pin = CAM_SCCB_SCL_PIN, .sda_pin = CAM_SCCB_SDA_PIN },
        .freq = CAM_SCCB_FREQ_HZ,
    },
    .reset_pin = CAM_RESET_PIN,
    .pwdn_pin  = CAM_PWDN_PIN,
}};

static const esp_video_init_config_t cam_config = { .csi = csi_config };

/* ---- The published frame ------------------------------------------------ */
/*
 * A capture task keeps the pipeline running and republishes the newest frame
 * here; the HTTP handlers only ever read this copy.
 *
 * Serving straight from a dequeued V4L2 buffer would be simpler and wrong. The
 * camera does not stop while a response is on the wire, and with BUFFER_COUNT
 * buffers - one of them held by the handler - the driver runs out of places to
 * put incoming frames and recycles the one being read. That is exactly how the
 * serial path corrupted its first raw sends: clean at the top, junk at the
 * bottom, CRC computed over something else again.
 *
 * Keeping the stream running between requests also means AE and AWB
 * stay converged, so a request returns a settled frame rather than the first
 * frame after a cold start.
 */
static uint8_t *s_frame;              /* newest complete frame, RGB565 */
static size_t s_frame_len;
static uint32_t s_frame_seq;          /* increments on every publish */
static SemaphoreHandle_t s_frame_lock;
static uint32_t s_w, s_h;

static atomic_bool s_capture_failed = false;
static int64_t s_frame_time;

/* RAM cache of the last committed flash photo. */
static bool s_photo_ready;
static uint8_t *s_shared_jpeg;
static size_t s_shared_jpeg_len;
static uint32_t s_shared_seq;
static SemaphoreHandle_t s_shared_lock;
static SemaphoreHandle_t s_jpeg_lock;
static esp_err_t save_latest_photo(uint32_t *seq);

/* ---- Capture ------------------------------------------------------------ */

struct capture_ctx {
    int fd;
    uint8_t **buffer;   /* the mmap'd V4L2 buffer table, indexed by buf.index */
};

static void capture_task(void *arg)
{
    struct capture_ctx *ctx = arg;
    const int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    uint32_t publish_divider = 0;

    while (1) {
        struct v4l2_buffer buf = { .type = type, .memory = V4L2_MEMORY_MMAP };
        if (ioctl(ctx->fd, VIDIOC_DQBUF, &buf) != 0) {
            ESP_LOGE(TAG, "DQBUF failed - capture task stopping");
            atomic_store(&s_capture_failed, true);
            vTaskDelete(NULL);
            return;
        }

        if (buf.index >= BUFFER_COUNT || buf.bytesused < s_frame_len) {
            ESP_LOGE(TAG, "invalid or incomplete capture buffer");
            atomic_store(&s_capture_failed, true);
            vTaskDelete(NULL);
            return;
        }
        if ((publish_divider++ % 6) == 0 &&
            xSemaphoreTake(s_frame_lock, pdMS_TO_TICKS(1000)) == pdTRUE) {
            memcpy(s_frame, ctx->buffer[buf.index], s_frame_len);
            s_frame_seq++;
            s_frame_time = esp_timer_get_time();
            xSemaphoreGive(s_frame_lock);
        }
        /* Straight back to the driver: the publish above is a memcpy, so the
         * buffer is never held across anything slow. */
        if (ioctl(ctx->fd, VIDIOC_QBUF, &buf) != 0) {
            atomic_store(&s_capture_failed, true);
            ESP_LOGE(TAG, "QBUF failed");
            vTaskDelete(NULL);
            return;
        }
        vTaskDelay(1);
    }
}

static bool copy_latest_scaled(uint8_t *copy,
                               uint16_t out_width,
                               uint16_t out_height,
                               bool center_square,
                               uint32_t *last_seq, int64_t *frame_time)
{
    bool have_frame = false;
    if (xSemaphoreTake(s_frame_lock, pdMS_TO_TICKS(1000)) == pdTRUE) {
        if (s_frame_seq && s_frame_seq != *last_seq) {
            uint16_t *dst = (uint16_t *)copy;
            const uint16_t *src = (const uint16_t *)s_frame;
            uint32_t crop_width = s_w;
            uint32_t crop_height = s_h;
            uint32_t x0 = 0;
            uint32_t y0 = 0;

            if (center_square) {
                uint32_t side = (s_w < s_h) ? s_w : s_h;
                crop_width = side;
                crop_height = side;
                x0 = (s_w - side) / 2;
                y0 = (s_h - side) / 2;
            }

            for (uint32_t y = 0; y < out_height; y++) {
                const uint32_t src_y = y0 + y * crop_height / out_height;
                for (uint32_t x = 0; x < out_width; x++) {
                    const uint32_t src_x = x0 + x * crop_width / out_width;
                    dst[y * out_width + x] = src[src_y * s_w + src_x];
                }
            }
            *last_seq = s_frame_seq;
            if(frame_time)*frame_time=s_frame_time;
            have_frame = true;
        }
        xSemaphoreGive(s_frame_lock);
    }
    return have_frame;
}

static void ai_task(void *arg)
{
    (void)arg;
    uint8_t *copy = heap_caps_malloc(AI_INPUT_WIDTH * AI_INPUT_HEIGHT * 2,
                                     MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!copy) {
        ESP_LOGE(TAG, "no PSRAM for AI frame");
        vTaskDelete(NULL);
        return;
    }

    uint32_t last_seq = 0;
    int64_t next_auto_attempt = 0;
    int64_t frame_time = 0;
    while (1) {
        if(robot_update_active()){vTaskDelay(pdMS_TO_TICKS(500));continue;}
        if (copy_latest_scaled(copy, AI_INPUT_WIDTH, AI_INPUT_HEIGHT,
                               true, &last_seq, &frame_time)) {
            bool person = rg_ai_process_objects_rgb565(copy, AI_INPUT_WIDTH, AI_INPUT_HEIGHT);
            robot_vision_observe(rg_find_red(copy, AI_INPUT_WIDTH, AI_INPUT_HEIGHT), person, frame_time);
            if (s_photo_ready && rg_auto_photo_due(person, esp_timer_get_time(), next_auto_attempt)) {
                esp_err_t err = save_latest_photo(NULL);
                /* Throttle failures too; no pending saves or stale result queue. */
                next_auto_attempt = esp_timer_get_time() + RG_AUTO_PHOTO_INTERVAL_US;
                if (err == ESP_OK) ESP_LOGI(TAG, "Person detected: photo saved automatically");
                else ESP_LOGE(TAG, "Automatic photo save failed: %s", esp_err_to_name(err));
            }
            vTaskDelay(pdMS_TO_TICKS(AI_INTERVAL_MS));
        } else {
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }
}

static void qr_task(void *arg)
{
    (void)arg;
    uint8_t *copy = heap_caps_malloc(QR_INPUT_WIDTH * QR_INPUT_HEIGHT * 2,
                                     MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!copy) {
        ESP_LOGE(TAG, "no PSRAM for QR frame");
        vTaskDelete(NULL);
        return;
    }

    uint32_t last_seq = 0;
    while (1) {
        if(robot_update_active()){vTaskDelay(pdMS_TO_TICKS(500));continue;}
        int64_t qr_frame_time=0;
        if (copy_latest_scaled(copy, QR_INPUT_WIDTH, QR_INPUT_HEIGHT,
                               false, &last_seq, &qr_frame_time)) {
            int marker=rg_ai_process_qr_rgb565(copy, QR_INPUT_WIDTH, QR_INPUT_HEIGHT);
            if(marker>=0)robot_patrol_observe(marker,qr_frame_time);
            vTaskDelay(pdMS_TO_TICKS(QR_INTERVAL_MS));
        } else {
            vTaskDelay(pdMS_TO_TICKS(50));
        }
    }
}

/* ---- Handlers ----------------------------------------------------------- */

/*
 * Encode from the published frame under the lock, then send with the lock
 * released. The encode is tens of milliseconds and costs the capture task at
 * most a dropped frame; the send is hundreds of milliseconds and must never
 * block the pipeline.
 */
static esp_err_t encode_latest_jpeg_unlocked(uint8_t **jpeg, size_t *jpeg_len)
{
    jpeg_encoder_handle_t enc = NULL;
    jpeg_encode_engine_cfg_t eng = { .timeout_ms = 5000 };
    if (jpeg_new_encoder_engine(&eng, &enc) != ESP_OK) {
        return ESP_FAIL;
    }

    size_t cap = s_w * s_h;   /* half the raw size; a q90 frame is far under it */
    jpeg_encode_memory_alloc_cfg_t mem = { .buffer_direction = JPEG_ENC_ALLOC_OUTPUT_BUFFER };
    size_t out_alloc = 0;
    uint8_t *out = jpeg_alloc_encoder_mem(cap, &mem, &out_alloc);
    if (!out) {
        jpeg_del_encoder_engine(enc);
        return ESP_FAIL;
    }

    /*
     * Subsampling is YUV422, not the more usual 420: 1080 is not a multiple of
     * the 16-pixel MCU height 420 needs (it is a multiple of 8, so 422 divides
     * cleanly), and 422 keeps more chroma detail.
     */
    jpeg_encode_cfg_t cfg = {
        .width = s_w,
        .height = s_h,
        .src_type = JPEG_ENCODE_IN_FORMAT_RGB565,
        .sub_sample = JPEG_DOWN_SAMPLING_YUV422,
        .image_quality = JPEG_QUALITY,
    };
    uint32_t out_len = 0;
    esp_err_t ret = ESP_FAIL;
    if (xSemaphoreTake(s_frame_lock, pdMS_TO_TICKS(3000)) == pdTRUE) {
        if (!s_frame_seq || atomic_load(&s_capture_failed) ||
            esp_timer_get_time() - s_frame_time > 3000000) {
            xSemaphoreGive(s_frame_lock);
            free(out);
            jpeg_del_encoder_engine(enc);
            return ESP_ERR_INVALID_STATE;
        }
        ret = jpeg_encoder_process(enc, &cfg, s_frame, s_frame_len, out, out_alloc, &out_len);
        xSemaphoreGive(s_frame_lock);
    }

    if (ret != ESP_OK) {
        free(out);
        jpeg_del_encoder_engine(enc);
        return ESP_FAIL;
    }

    jpeg_del_encoder_engine(enc);
    *jpeg = out;
    *jpeg_len = out_len;
    return ESP_OK;
}

/* HTTP and automatic saving share the hardware JPEG encoder. */
static esp_err_t encode_latest_jpeg(uint8_t **jpeg, size_t *jpeg_len)
{
    if (xSemaphoreTake(s_jpeg_lock, pdMS_TO_TICKS(6000)) != pdTRUE) return ESP_ERR_TIMEOUT;
    esp_err_t err = encode_latest_jpeg_unlocked(jpeg, jpeg_len);
    xSemaphoreGive(s_jpeg_lock);
    return err;
}

static esp_err_t snapshot_jpg_handler(httpd_req_t *req)
{
    uint8_t *out = NULL;
    size_t out_len = 0;
    esp_err_t ret = encode_latest_jpeg(&out, &out_len);
    if (ret != ESP_OK) {
        httpd_resp_set_status(req, ret == ESP_ERR_INVALID_STATE ?
                              "503 Service Unavailable" :
                              "500 Internal Server Error");
        return httpd_resp_sendstr(req, ret == ESP_ERR_INVALID_STATE ?
                                  "Camera not ready; check serial log." :
                                  "JPEG encode failed");
    }

    httpd_resp_set_type(req, "image/jpeg");
    /* No caching: every request should get the live scene, not the last one. */
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");

    ret = httpd_resp_send(req, (const char *)out, out_len);

    free(out);
    return ret;
}

static esp_err_t save_latest_photo(uint32_t *seq)
{
    if(robot_update_active())return ESP_ERR_INVALID_STATE;
    if (!s_photo_ready) return ESP_ERR_INVALID_STATE;
    if (xSemaphoreTake(s_shared_lock, pdMS_TO_TICKS(10000)) != pdTRUE) return ESP_ERR_TIMEOUT;
    uint8_t *out = NULL;
    size_t out_len = 0;
    esp_err_t ret = encode_latest_jpeg(&out, &out_len);
    if (ret == ESP_OK) ret = rg_photo_write(out, out_len);
    if (ret == ESP_OK) {
        free(s_shared_jpeg);
        s_shared_jpeg = out;
        s_shared_jpeg_len = out_len;
        s_shared_seq++;
        if (seq) *seq = s_shared_seq;
        ESP_LOGI(TAG, "Photo committed to flash: %u bytes", (unsigned)out_len);
    } else {
        free(out);
    }
    xSemaphoreGive(s_shared_lock);
    return ret;
}

static esp_err_t share_photo_handler(httpd_req_t *req)
{
    uint32_t seq = 0;
    esp_err_t ret = save_latest_photo(&seq);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Photo save failed: %s", esp_err_to_name(ret));
        httpd_resp_set_status(req, "500 Internal Server Error");
        return httpd_resp_sendstr(req, !s_photo_ready ?
            "Photo storage unavailable. Check partition table and serial log." :
            ret == ESP_ERR_INVALID_SIZE ? "Photo exceeds storage capacity." :
            "Photo capture/save failed. Check camera and serial log.");
    }
    char json[48];
    int n = snprintf(json, sizeof(json), "{\"seq\":%" PRIu32 "}", seq);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, json, n);
}

static esp_err_t shared_meta_handler(httpd_req_t *req)
{
    uint32_t seq;
    if (xSemaphoreTake(s_shared_lock, pdMS_TO_TICKS(1000)) != pdTRUE) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "share busy");
        return ESP_FAIL;
    }
    seq = s_shared_seq;
    xSemaphoreGive(s_shared_lock);

    char json[48];
    int n = snprintf(json, sizeof(json), "{\"seq\":%" PRIu32 "}", seq);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, json, n);
}

static esp_err_t shared_jpg_handler(httpd_req_t *req)
{
    uint8_t *copy = NULL;
    size_t len = 0;
    if (xSemaphoreTake(s_shared_lock, pdMS_TO_TICKS(3000)) == pdTRUE) {
        len = s_shared_jpeg_len;
        if (s_shared_jpeg && len) {
            copy = malloc(len);
            if (copy) memcpy(copy, s_shared_jpeg, len);
        }
        xSemaphoreGive(s_shared_lock);
    } else {
        httpd_resp_set_status(req, "503 Service Unavailable");
        return httpd_resp_sendstr(req, "Photo is being saved. Try again.");
    }
    if (!copy) {
        httpd_resp_set_status(req, len ? "500 Internal Server Error" : "404 Not Found");
        return httpd_resp_sendstr(req, len ? "no memory" : "No saved photo yet");
    }
    httpd_resp_set_type(req, "image/jpeg");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t ret = httpd_resp_send(req, (const char *)copy, len);
    free(copy);
    return ret;
}

static esp_err_t send_ai_json(httpd_req_t *req,
                              size_t (*writer)(char *, size_t),
                              size_t capacity)
{
    char *json = malloc(capacity);
    if (!json) {
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "no memory");
    }
    size_t len = writer(json, capacity);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    esp_err_t ret = httpd_resp_send(req, json, len);
    free(json);
    return ret;
}

static esp_err_t detections_handler(httpd_req_t *req)
{
    return send_ai_json(req, rg_ai_detections_json, 4096);
}

static esp_err_t qr_handler(httpd_req_t *req)
{
    return send_ai_json(req, rg_ai_qr_json, 1200);
}

static esp_err_t ai_status_handler(httpd_req_t *req)
{
    return send_ai_json(req, rg_ai_status_json, 256);
}

static esp_err_t index_handler(httpd_req_t *req)
{
    static const char page[] =
        "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>Robot Guard AI</title><style>body{margin:0;background:#101722;color:#e7edf7;font:16px system-ui}main{max-width:900px;margin:auto;padding:24px}header{display:flex;gap:16px;align-items:center;justify-content:space-between}h1{font-size:24px}button{background:#25384d;color:white;padding:10px 16px;border:0;border-radius:8px;cursor:pointer}#send{background:#6556e8}.camera{position:relative;margin:20px auto;background:#090e16}.camera img{display:block;width:100%;min-height:180px}.camera canvas{position:absolute;inset:0;width:100%;height:100%;pointer-events:none}#status,#objects,#qr{color:#b9c8d9}nav{display:flex;gap:12px}.panel{background:#182334;padding:12px 16px;border-radius:10px;margin-top:12px}.modal{display:none;position:fixed;inset:0;background:#000c;z-index:10;padding:20px}.modal.show{display:grid;place-items:center}.card{max-width:900px;background:#101722;padding:16px;border-radius:12px;text-align:center}.card img{max-width:100%;max-height:75vh}.close{float:right}</style></head><body><main><header><h1>Robot Guard AI</h1><span>ESP32-P4 + IMX219</span></header><p id=\"status\" role=\"status\">Connecting...</p><nav><button id=\"toggle\">Pause</button><button id=\"send\">Save Photo</button><button id=\"openSaved\">View saved photo</button></nav><p id=\"photoStatus\" role=\"status\">No saved photo yet</p><div class=\"camera\"><img id=\"view\" alt=\"Camera preview\"><canvas id=\"overlay\"></canvas></div><div class=\"panel\"><b>Objects</b><p id=\"objects\">AI is starting...</p><b>QR</b><p id=\"qr\">No QR code</p></div><p>Auto-save on person detection (50% confidence), at most once every 10 seconds. Last photo replaces previous photo.</p></main><div id=\"modal\" class=\"modal\"><div class=\"card\"><button id=\"close\" class=\"close\">Close</button><h2>Saved photo</h2><img id=\"received\" alt=\"Saved photo\"></div></div><script>\n"
        "const view=document.getElementById('view'),canvas=document.getElementById('overlay'),objects=document.getElementById('objects'),qr=document.getElementById('qr'),status=document.getElementById('status'),toggle=document.getElementById('toggle'),send=document.getElementById('send'),modal=document.getElementById('modal'),received=document.getElementById('received');\n"
        "let running=true,url=null,lastSeq=0;\n"
        "toggle.onclick=()=>{running=!running;toggle.textContent=running?'Pause':'Resume';status.textContent=running?'Connecting...':'Paused';};\n"
        "const photoStatus=document.getElementById('photoStatus');\n"
        "async function showSaved(){const r=await fetch('/shared.jpg?t='+Date.now(),{cache:'no-store'});if(!r.ok)throw new Error(await r.text());const u=URL.createObjectURL(await r.blob());if(received.dataset.url)URL.revokeObjectURL(received.dataset.url);received.dataset.url=u;received.src=u;modal.classList.add('show');}\n"
        "document.getElementById('openSaved').onclick=()=>showSaved().catch(e=>photoStatus.textContent=e.message);\n"
        "send.onclick=async()=>{send.disabled=true;send.textContent='Saving...';try{const r=await fetch('/share-photo',{method:'POST',cache:'no-store'});if(!r.ok)throw new Error(await r.text());photoStatus.textContent='Photo saved in flash';await showSaved();}catch(e){photoStatus.textContent=e.message;}finally{send.disabled=false;send.textContent='Save Photo';}};\n"
        "document.getElementById('close').onclick=()=>modal.classList.remove('show');\n"
        "modal.onclick=e=>{if(e.target===modal)modal.classList.remove('show');};\n"
        "const delay=ms=>new Promise(r=>setTimeout(r,ms));\n"
        "function draw(d){canvas.width=d.width||640;canvas.height=d.height||480;const c=canvas.getContext('2d');c.clearRect(0,0,canvas.width,canvas.height);c.font='16px system-ui';c.lineWidth=3;const names=[];(d.objects||[]).forEach(o=>{const label=o.label+' '+Math.round(o.confidence*100)+'%';names.push(label);c.strokeStyle='#31f58a';c.fillStyle='#31f58a';c.strokeRect(o.x1,o.y1,o.x2-o.x1,o.y2-o.y1);const w=c.measureText(label).width+10;c.fillRect(o.x1,Math.max(0,o.y1-23),w,23);c.fillStyle='#07120c';c.fillText(label,o.x1+5,Math.max(17,o.y1-6));});objects.textContent=names.length?names.join(' | '):'No objects detected';status.textContent='Live - AI '+(d.inference_ms||0)+' ms';}\n"
        "async function readAI(){try{const [dr,qrR]=await Promise.all([fetch('/detections?t='+Date.now(),{cache:'no-store'}),fetch('/qr?t='+Date.now(),{cache:'no-store'})]);draw(await dr.json());const q=await qrR.json();qr.textContent=q.found?q.text:'No QR code';}catch(e){objects.textContent='Waiting for AI...';}}\n"
        "async function loop(){while(true){if(!running||document.hidden){await delay(500);continue;}const ctrl=new AbortController(),timer=setTimeout(()=>ctrl.abort(),12000);let next=null;try{const response=await fetch('/snapshot.jpg?t='+Date.now(),{cache:'no-store',signal:ctrl.signal});if(!response.ok)throw new Error('Camera not ready');next=URL.createObjectURL(await response.blob());const check=new Image();check.src=next;await check.decode();if(running){view.src=next;if(url)URL.revokeObjectURL(url);url=next;next=null;}}catch(e){if(running)status.textContent='Waiting for camera / Wi-Fi. Retrying...';await delay(1000);}finally{clearTimeout(timer);if(next)URL.revokeObjectURL(next);}await delay(500);}}\n"
        "async function aiLoop(){while(true){if(running&&!document.hidden)await readAI();await delay(500);}}\n"
        "async function watch(){while(true){try{const r=await fetch('/shared-meta?t='+Date.now(),{cache:'no-store'});if(!r.ok)throw 0;const m=await r.json();if(m.seq!==lastSeq){lastSeq=m.seq;photoStatus.textContent=m.seq?'Saved photo available':'No saved photo yet';if(m.seq&&modal.classList.contains('show'))await showSaved();}}catch(e){}await delay(1500);}}\n"
        "loop();aiLoop();watch();\n"
        "</script></body></html>\n"
        ;
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_send(req, page, sizeof(page) - 1);
}

static httpd_handle_t start_server(void)
{
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    /* The JPEG encoder and the handlers need more than the 4 KB default. */
    cfg.stack_size = 12288;
    cfg.max_uri_handlers = 16;
    cfg.uri_match_fn = httpd_uri_match_wildcard;
    cfg.lru_purge_enable = true;
    /* A browser opens several sockets; without headroom the page and the image
     * request each other out. */
    cfg.max_open_sockets = 6;
    cfg.send_wait_timeout = 10;
    cfg.recv_wait_timeout = 10;

    httpd_handle_t server = NULL;
    if (httpd_start(&server, &cfg) != ESP_OK) {
        ESP_LOGE(TAG, "httpd_start failed");
        return NULL;
    }

    static const httpd_uri_t uris[] = {
        { .uri = "/camera",             .method = HTTP_GET, .handler = index_handler },
        { .uri = "/snapshot.jpg", .method = HTTP_GET, .handler = snapshot_jpg_handler },
        { .uri = "/share-photo",  .method = HTTP_POST, .handler = share_photo_handler },
        { .uri = "/shared-meta",  .method = HTTP_GET, .handler = shared_meta_handler },
        { .uri = "/shared.jpg",   .method = HTTP_GET, .handler = shared_jpg_handler },
        { .uri = "/detections",  .method = HTTP_GET, .handler = detections_handler },
        { .uri = "/qr",          .method = HTTP_GET, .handler = qr_handler },
        { .uri = "/ai-status",   .method = HTTP_GET, .handler = ai_status_handler },
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        ESP_ERROR_CHECK(httpd_register_uri_handler(server, &uris[i]));
    }
    ESP_ERROR_CHECK(rg_web_register(server));
    return server;
}

/* ---- Bring-up ----------------------------------------------------------- */

void app_main(void)
{
    /* Set motor outputs to zero before camera/Wi-Fi initialization. No motion
     * console is exposed until initialization has finished. */
    rg_ota_boot_watch();
    ESP_ERROR_CHECK(robot_control_init());
    ESP_LOGI(TAG, "RobotGuard Web + OTA v3 - photo storage below 16MiB");

    /*
     * Credentials before the camera. Discovering they are missing after the
     * sensor is streaming wastes the run and buries the message under ISP logs.
     */
    if (!imx_wifi_have_credentials()) {
        (void)imx_wifi_connect(NULL, 0);   /* prints what to write */
        printf("\n==== done - no credentials ====\n");
        return;
    }

    if (esp_video_init(&cam_config) != ESP_OK) {
        ESP_LOGE(TAG, "esp_video_init failed");
        printf("\n==== done - camera init failed ====\n");
        return;
    }

    int fd = open(CAM_DEV_PATH, O_RDONLY);
    if (fd < 0) {
        ESP_LOGE(TAG, "open %s failed", CAM_DEV_PATH);
        printf("\n==== done - camera open failed ====\n");
        return;
    }

    const int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    struct v4l2_format fmt = { .type = type };
        memset(&fmt, 0, sizeof(fmt));
    fmt.type = type;
    ESP_ERROR_CHECK(ioctl(fd, VIDIOC_G_FMT, &fmt) == 0 ? ESP_OK : ESP_FAIL);
    s_w = fmt.fmt.pix.width;
    s_h = fmt.fmt.pix.height;
    s_frame_len = (size_t)s_w * s_h * 2;
    ESP_LOGI(TAG, "format %" PRIu32 "x%" PRIu32 ", %u bytes/frame",
             s_w, s_h, (unsigned)s_frame_len);
    if (fmt.fmt.pix.pixelformat != V4L2_PIX_FMT_RGB565) {
        ESP_LOGE(TAG, "Expected RGB565; stopping camera setup");
        close(fd);
        return;
    }

    static uint8_t *buffer[BUFFER_COUNT];
    struct v4l2_requestbuffers req = { .count = BUFFER_COUNT, .type = type, .memory = V4L2_MEMORY_MMAP };
    ESP_ERROR_CHECK(ioctl(fd, VIDIOC_REQBUFS, &req) == 0 && req.count >= BUFFER_COUNT ? ESP_OK : ESP_FAIL);
    for (int i = 0; i < BUFFER_COUNT; i++) {
        struct v4l2_buffer b = { .type = type, .memory = V4L2_MEMORY_MMAP, .index = i };
        ESP_ERROR_CHECK(ioctl(fd, VIDIOC_QUERYBUF, &b) == 0 && b.length >= s_frame_len ? ESP_OK : ESP_FAIL);
        buffer[i] = mmap(NULL, b.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, b.m.offset);
        ESP_ERROR_CHECK(buffer[i] && buffer[i] != MAP_FAILED ? ESP_OK : ESP_FAIL);
        ESP_ERROR_CHECK(ioctl(fd, VIDIOC_QBUF, &b) == 0 ? ESP_OK : ESP_FAIL);
    }

    s_frame = heap_caps_malloc(s_frame_len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_frame_lock = xSemaphoreCreateMutex();
    s_shared_lock = xSemaphoreCreateMutex();
    s_jpeg_lock = xSemaphoreCreateMutex();
    if (!s_frame || !s_frame_lock || !s_shared_lock || !s_jpeg_lock) {
        ESP_LOGE(TAG, "no PSRAM for the published frame");
        printf("\n==== done - out of memory ====\n");
        return;
    }

    ESP_ERROR_CHECK(ioctl(fd, VIDIOC_STREAMON, &type) == 0 ? ESP_OK : ESP_FAIL);

    /*
     * WiFi after the camera is streaming, so the AE/AWB convergence that
     * needs a few seconds of frames overlaps the association instead of
     * following it.
     */
    char ip[16] = {0};

    /* static, not a stack local: app_main returns while the task is still
     * running, and the task dereferences this for the life of the program. */
    static struct capture_ctx ctx;
    ctx.fd = fd;
    ctx.buffer = buffer;
    if (xTaskCreatePinnedToCore(capture_task, "capture", 4096, &ctx,
                                5, NULL, 1) != pdPASS) {
        ESP_LOGE(TAG, "could not start the capture task");
        printf("\n==== done - capture task failed ====\n");
        return;
    }

    esp_err_t werr = imx_wifi_connect(ip, sizeof(ip));
    if (werr != ESP_OK) {
        printf("\n==== done - camera up, WiFi failed ====\n");
        return;
    }

    esp_err_t photo_err = rg_photo_init();
    s_photo_ready = photo_err == ESP_OK;
    if (s_photo_ready) {
        photo_err = rg_photo_read(&s_shared_jpeg, &s_shared_jpeg_len);
        if (photo_err == ESP_OK) {
            s_shared_seq = 1;
            ESP_LOGI(TAG, "Restored photo from flash: %u bytes", (unsigned)s_shared_jpeg_len);
        } else if (photo_err != ESP_ERR_NOT_FOUND) {
            ESP_LOGE(TAG, "Photo restore failed: %s", esp_err_to_name(photo_err));
        }
    } else {
        ESP_LOGE(TAG, "Photo storage unavailable (requires OTA app0/app1 layout and photos 2MiB at 0x810000): %s", esp_err_to_name(photo_err));
    }

    if (!start_server()) {
        printf("\n==== done - camera and WiFi up, server failed ====\n");
        return;
    }

    ESP_LOGI(TAG, "serving on http://%s/", ip);
    ESP_LOGI(TAG, "Open the above address from a device on the same Wi-Fi.");

    /* Start the heavy workers only after Wi-Fi and HTTP are ready. Both run on
     * core 1: capture has the highest priority, QR may pre-empt YOLO, and core 0
     * remains available for the Wi-Fi coprocessor and web server. */
    bool healthy=s_photo_ready;
    if (!rg_ai_init()) {
        healthy=false;
        ESP_LOGE(TAG, "AI initialization failed; camera server remains available");
    } else {
        if (xTaskCreatePinnedToCore(qr_task, "qr_reader", 32768, NULL,
                                    2, NULL, 0) != pdPASS) {
            healthy=false;
            ESP_LOGE(TAG, "could not start the QR task");
        }
        if (xTaskCreatePinnedToCore(ai_task, "robot_ai", 16384, NULL,
                                    1, NULL, 1) != pdPASS) {
            healthy=false;
            ESP_LOGE(TAG, "could not start the YOLO task");
        }
    }

    ESP_ERROR_CHECK(robot_control_start_console());
    xSemaphoreTake(s_frame_lock,portMAX_DELAY);
    healthy=healthy && s_frame_seq>0 && !atomic_load(&s_capture_failed);
    xSemaphoreGive(s_frame_lock);
    if(healthy)rg_ota_confirm_ready();
    else ESP_LOGE(TAG,"Startup health check incomplete; pending OTA will roll back on restart");

    /* The marker tools/capture.py waits for. Everything past this point happens
     * in the server, so the serial capture can stop here. */
    printf("\n==== done - serving at http://%s/ ====\n", ip);
}
// Module: Hardware Integration & Vision System | Author: Alesar Alkateb
اليسار c++ و c
