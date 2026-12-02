#include "ai_engine.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <new>

#include "coco_detect.hpp"
#include "dl_image_define.hpp"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "quirc.h"

namespace {

constexpr size_t MAX_DETECTIONS = 12;
constexpr size_t QR_TEXT_SIZE = 512;
constexpr int64_t QR_RESULT_HOLD_US = 5000000;

struct detection_t {
    int category;
    float score;
    int x1;
    int y1;
    int x2;
    int y2;
};

struct ai_state_t {
    bool ready;
    bool failed;
    uint32_t sequence;
    uint32_t inference_ms;
    uint16_t width;
    uint16_t height;
    size_t count;
    detection_t detections[MAX_DETECTIONS];
    bool qr_found;
    uint32_t qr_sequence;
    int64_t qr_seen_us;
    char qr_text[QR_TEXT_SIZE];
};

static const char *TAG = "robot_ai";
static COCODetect *s_detector;
static struct quirc *s_quirc;
static int s_qr_width;
static int s_qr_height;
static SemaphoreHandle_t s_lock;
static ai_state_t s_state;

static const char *const COCO_LABELS[] = {
    "person", "bicycle", "car", "motorcycle", "airplane", "bus", "train", "truck", "boat", "traffic light",
    "fire hydrant", "stop sign", "parking meter", "bench", "bird", "cat", "dog", "horse", "sheep", "cow",
    "elephant", "bear", "zebra", "giraffe", "backpack", "umbrella", "handbag", "tie", "suitcase", "frisbee",
    "skis", "snowboard", "sports ball", "kite", "baseball bat", "baseball glove", "skateboard", "surfboard",
    "tennis racket", "bottle", "wine glass", "cup", "fork", "knife", "spoon", "bowl", "banana", "apple",
    "sandwich", "orange", "broccoli", "carrot", "hot dog", "pizza", "donut", "cake", "chair", "couch",
    "potted plant", "bed", "dining table", "toilet", "tv", "laptop", "mouse", "remote", "keyboard",
    "cell phone", "microwave", "oven", "toaster", "sink", "refrigerator", "book", "clock", "vase", "scissors",
    "teddy bear", "hair drier", "toothbrush"
};

static const char *label_for(int category)
{
    if (category >= 0 && category < static_cast<int>(sizeof(COCO_LABELS) / sizeof(COCO_LABELS[0]))) {
        return COCO_LABELS[category];
    }
    return "unknown";
}

static size_t json_escape(char *out, size_t capacity, const char *src)
{
    size_t used = 0;
    if (!capacity) return 0;
    while (*src && used + 1 < capacity) {
        unsigned char c = static_cast<unsigned char>(*src++);
        const char *escape = nullptr;
        if (c == '"') escape = "\\\"";
        else if (c == '\\') escape = "\\\\";
        else if (c == '\n') escape = "\\n";
        else if (c == '\r') escape = "\\r";
        else if (c == '\t') escape = "\\t";

        if (escape) {
            size_t n = std::strlen(escape);
            if (used + n >= capacity) break;
            std::memcpy(out + used, escape, n);
            used += n;
        } else if (c >= 0x20) {
            out[used++] = static_cast<char>(c);
        }
    }
    out[used] = 0;
    return used;
}

static void decode_qr(const uint8_t *rgb565, int width, int height, ai_state_t &next)
{
    next.qr_found = false;
    next.qr_text[0] = 0;

    if (!s_quirc) return;
    if (width != s_qr_width || height != s_qr_height) {
        if (quirc_resize(s_quirc, width, height) != 0) {
            ESP_LOGE(TAG, "quirc_resize failed");
            return;
        }
        s_qr_width = width;
        s_qr_height = height;
    }

    int qw = 0;
    int qh = 0;
    uint8_t *gray = quirc_begin(s_quirc, &qw, &qh);
    if (!gray || qw != width || qh != height) return;

    for (int i = 0; i < width * height; ++i) {
        uint16_t p = static_cast<uint16_t>(rgb565[i * 2]) |
                     (static_cast<uint16_t>(rgb565[i * 2 + 1]) << 8);
        unsigned r = ((p >> 11) & 0x1f) * 255 / 31;
        unsigned g = ((p >> 5) & 0x3f) * 255 / 63;
        unsigned b = (p & 0x1f) * 255 / 31;
        gray[i] = static_cast<uint8_t>((77 * r + 150 * g + 29 * b) >> 8);
    }
    quirc_end(s_quirc);

    int count = quirc_count(s_quirc);
    for (int i = 0; i < count; ++i) {
        struct quirc_code code;
        struct quirc_data data;
        quirc_extract(s_quirc, i, &code);
        quirc_decode_error_t err = quirc_decode(&code, &data);
        if (err != QUIRC_SUCCESS) {
            quirc_flip(&code);
            err = quirc_decode(&code, &data);
        }
        if (err == QUIRC_SUCCESS) {
            size_t n = std::min(static_cast<size_t>(data.payload_len), QR_TEXT_SIZE - 1);
            std::memcpy(next.qr_text, data.payload, n);
            next.qr_text[n] = 0;
            next.qr_found = true;
            return;
        }
    }
}

} // namespace

extern "C" bool rg_ai_init(void)
{
    if (s_state.ready) return true;

    s_state = {};
    s_lock = xSemaphoreCreateMutex();
    if (!s_lock) return false;

    s_quirc = quirc_new();
    if (!s_quirc) {
        if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(1000)) == pdTRUE) {
            s_state.failed = true;
            xSemaphoreGive(s_lock);
        }
        return false;
    }

    ESP_LOGI(TAG, "Loading YOLO11n 320 model from flash...");
    s_detector = new (std::nothrow) COCODetect(COCODetect::YOLO11N_320_S8_V3);
    if (!s_detector) {
        if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(1000)) == pdTRUE) {
            s_state.failed = true;
            xSemaphoreGive(s_lock);
        }
        return false;
    }

    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(1000)) == pdTRUE) {
        s_state.ready = true;
        s_state.failed = false;
        xSemaphoreGive(s_lock);
    }
    ESP_LOGI(TAG, "On-device object detection and QR reader ready");
    return true;
}

extern "C" bool rg_ai_process_objects_rgb565(const uint8_t *rgb565,
                                               uint16_t width,
                                               uint16_t height)
{
    if (!s_detector || !s_lock || !rgb565) return false;

    int64_t started = esp_timer_get_time();
    dl::image::img_t image;
    image.data = const_cast<uint8_t *>(rgb565);
    image.width = width;
    image.height = height;
    image.pix_type = dl::image::DL_IMAGE_PIX_TYPE_RGB565;

    auto &results = s_detector->run(image);
    bool person_found = false;
    for (const auto &result : results) {
        if (result.category == 0 && result.score >= 0.50f && result.box.size() >= 4) {
            person_found = true;
            break;
        }
    }

    ai_state_t next = {};
    next.ready = true;
    next.width = width;
    next.height = height;
    for (const auto &result : results) {
        if (next.count >= MAX_DETECTIONS || result.box.size() < 4) break;
        detection_t &d = next.detections[next.count++];
        d.category = result.category;
        d.score = result.score;
        d.x1 = result.box[0];
        d.y1 = result.box[1];
        d.x2 = result.box[2];
        d.y2 = result.box[3];
    }

    next.inference_ms = static_cast<uint32_t>((esp_timer_get_time() - started) / 1000);

    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(1000)) == pdTRUE) {
        s_state.ready = true;
        s_state.failed = false;
        s_state.sequence++;
        s_state.inference_ms = next.inference_ms;
        s_state.width = next.width;
        s_state.height = next.height;
        s_state.count = next.count;
        std::memcpy(s_state.detections, next.detections, sizeof(s_state.detections));
        xSemaphoreGive(s_lock);
    }
    return person_found;
}

extern "C" int rg_ai_process_qr_rgb565(const uint8_t *rgb565,
                                          uint16_t width,
                                          uint16_t height)
{
    if (!s_quirc || !s_lock || !rgb565) return -1;

    ai_state_t next = {};
    decode_qr(rgb565, width, height, next);
    const int64_t now = esp_timer_get_time();

    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(1000)) == pdTRUE) {
        if (next.qr_found) {
            const bool changed = !s_state.qr_found ||
                                 std::strcmp(s_state.qr_text, next.qr_text) != 0;
            s_state.qr_found = true;
            s_state.qr_seen_us = now;
            std::memcpy(s_state.qr_text, next.qr_text, sizeof(s_state.qr_text));
            s_state.qr_text[sizeof(s_state.qr_text) - 1] = 0;
            if (changed) {
                s_state.qr_sequence++;
                ESP_LOGI(TAG, "QR code decoded");
            }
        } else if (s_state.qr_found && now - s_state.qr_seen_us > QR_RESULT_HOLD_US) {
            s_state.qr_found = false;
            s_state.qr_text[0] = 0;
            s_state.qr_sequence++;
        }
        xSemaphoreGive(s_lock);
    }
    if(next.qr_found && std::strlen(next.qr_text)==3 && next.qr_text[0]=='Q' &&
       next.qr_text[1]=='R' && next.qr_text[2]>='1' && next.qr_text[2]<='4')
        return next.qr_text[2]-'0';
    return 0;
}

extern "C" void rg_ai_process_rgb565(const uint8_t *rgb565,
                                       uint16_t width,
                                       uint16_t height)
{
    /* Compatibility entry point for older callers. New code should run these
     * independently so QR scanning can pre-empt the slower YOLO inference. */
    rg_ai_process_qr_rgb565(rgb565, width, height);
    rg_ai_process_objects_rgb565(rgb565, width, height);
}

extern "C" size_t rg_ai_detections_json(char *out, size_t out_size)
{
    if (!out || !out_size) return 0;
    ai_state_t state = {};
    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(500)) == pdTRUE) {
        state = s_state;
        xSemaphoreGive(s_lock);
    }

    size_t used = static_cast<size_t>(std::snprintf(out, out_size,
        "{\"ready\":%s,\"seq\":%u,\"width\":%u,\"height\":%u,\"inference_ms\":%u,\"objects\":[",
        state.ready ? "true" : "false", (unsigned)state.sequence, (unsigned)state.width, (unsigned)state.height, (unsigned)state.inference_ms));
    if (used >= out_size) return out_size - 1;

    for (size_t i = 0; i < state.count; ++i) {
        const detection_t &d = state.detections[i];
        int n = std::snprintf(out + used, out_size - used,
            "%s{\"class_id\":%d,\"label\":\"%s\",\"confidence\":%.3f,\"x1\":%d,\"y1\":%d,\"x2\":%d,\"y2\":%d}",
            i ? "," : "", d.category, label_for(d.category), d.score, d.x1, d.y1, d.x2, d.y2);
        if (n < 0 || static_cast<size_t>(n) >= out_size - used) break;
        used += static_cast<size_t>(n);
    }
    if (used + 3 <= out_size) {
        out[used++] = ']';
        out[used++] = '}';
        out[used] = 0;
    }
    return used;
}

extern "C" size_t rg_ai_qr_json(char *out, size_t out_size)
{
    if (!out || !out_size) return 0;
    bool found = false;
    uint32_t sequence = 0;
    char text[QR_TEXT_SIZE] = {};
    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(500)) == pdTRUE) {
        found = s_state.qr_found;
        sequence = s_state.qr_sequence;
        std::memcpy(text, s_state.qr_text, sizeof(text));
        text[sizeof(text) - 1] = 0;
        xSemaphoreGive(s_lock);
    }
    char escaped[QR_TEXT_SIZE * 2];
    json_escape(escaped, sizeof(escaped), text);
    int n = std::snprintf(out, out_size, "{\"found\":%s,\"seq\":%u,\"text\":\"%s\"}",
                          found ? "true" : "false", (unsigned)sequence, escaped);
    if (n < 0) return 0;
    return std::min(static_cast<size_t>(n), out_size - 1);
}

extern "C" size_t rg_ai_status_json(char *out, size_t out_size)
{
    if (!out || !out_size) return 0;
    bool ready = false;
    bool failed = false;
    uint32_t sequence = 0;
    uint32_t inference_ms = 0;
    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(500)) == pdTRUE) {
        ready = s_state.ready;
        failed = s_state.failed;
        sequence = s_state.sequence;
        inference_ms = s_state.inference_ms;
        xSemaphoreGive(s_lock);
    }
    int n = std::snprintf(out, out_size,
        "{\"ready\":%s,\"failed\":%s,\"frames_analyzed\":%u,\"inference_ms\":%u}",
        ready ? "true" : "false", failed ? "true" : "false", (unsigned)sequence, (unsigned)inference_ms);
    if (n < 0) return 0;
    return std::min(static_cast<size_t>(n), out_size - 1);
}
// Module: Hardware Integration & Vision System | Author: Alesar Alkateb
اليسار c++ و c
