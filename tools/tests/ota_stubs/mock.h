#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <assert.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NO_MEM -2
#define ESP_ERROR_CHECK(x) assert((x)==ESP_OK)
#define ESP_RETURN_ON_ERROR(x,...) do {int e_=(x);if(e_)return e_;}while(0)
#define HTTPD_SOCK_ERR_TIMEOUT -3
#define HTTP_POST 1
#define HTTP_GET 0
typedef void *httpd_handle_t;
typedef struct {size_t content_len;const char *uri;const char *key;unsigned char *body;size_t consumed;const char *status;char response[512];} httpd_req_t;
typedef struct {const char *uri;int method;esp_err_t(*handler)(httpd_req_t*);} httpd_uri_t;
size_t httpd_req_get_hdr_value_len(httpd_req_t*,const char*);
int httpd_req_get_hdr_value_str(httpd_req_t*,const char*,char*,size_t);
int httpd_req_recv(httpd_req_t*,char*,size_t);
int httpd_resp_set_status(httpd_req_t*,const char*);
int httpd_resp_set_type(httpd_req_t*,const char*);
int httpd_resp_set_hdr(httpd_req_t*,const char*,const char*);
int httpd_resp_sendstr(httpd_req_t*,const char*);
int httpd_resp_send(httpd_req_t*,const char*,size_t);
int httpd_resp_send_404(httpd_req_t*);
int httpd_register_uri_handler(httpd_handle_t,const httpd_uri_t*);
typedef struct {uint32_t address,size;} esp_partition_t;
typedef int esp_ota_handle_t;
typedef int esp_ota_img_states_t;
#define ESP_OTA_IMG_PENDING_VERIFY 1
const esp_partition_t *esp_ota_get_running_partition(void);
const esp_partition_t *esp_ota_get_next_update_partition(const esp_partition_t*);
int esp_ota_get_state_partition(const esp_partition_t*,esp_ota_img_states_t*);
int esp_ota_mark_app_valid_cancel_rollback(void);
int esp_ota_begin(const esp_partition_t*,size_t,esp_ota_handle_t*);
int esp_ota_write(esp_ota_handle_t,const void*,size_t);
int esp_ota_end(esp_ota_handle_t);
int esp_ota_abort(esp_ota_handle_t);
int esp_ota_set_boot_partition(const esp_partition_t*);
#define ESP_IMAGE_HEADER_MAGIC 0xe9
#define ESP_CHIP_ID_ESP32P4 18
#define ESP_APP_DESC_MAGIC_WORD 0xabcd5432
/* Host image layout only, not a substitute for ESP-IDF headers. */
typedef struct {uint8_t magic;uint8_t pad[11];uint16_t chip_id;uint8_t rest[10];} esp_image_header_t;
typedef struct {uint32_t address,length;} esp_image_segment_header_t;
typedef struct {uint32_t magic_word,secure_version,reserved[2];char version[32],project_name[32];uint8_t rest[176];} esp_app_desc_t;
const esp_app_desc_t *esp_app_get_description(void);
typedef void *esp_timer_handle_t;
typedef struct {void(*callback)(void*);const char*name;} esp_timer_create_args_t;
int esp_timer_create(const esp_timer_create_args_t*,esp_timer_handle_t*);
int esp_timer_start_once(esp_timer_handle_t,uint64_t);
int esp_timer_stop(esp_timer_handle_t);
int64_t esp_timer_get_time(void);
void esp_restart(void);
typedef struct {int valueint;double valuedouble;char *valuestring;} cJSON;
cJSON *cJSON_GetObjectItemCaseSensitive(cJSON*,const char*);
int cJSON_IsNumber(cJSON*);int cJSON_IsObject(cJSON*);int cJSON_IsString(cJSON*);
cJSON *cJSON_ParseWithLengthOpts(const char*,size_t,const char**,int);
void cJSON_Delete(cJSON*);cJSON *cJSON_CreateObject(void);
void cJSON_AddStringToObject(cJSON*,const char*,const char*);
void cJSON_AddNumberToObject(cJSON*,const char*,double);
void cJSON_AddItemToObject(cJSON*,const char*,cJSON*);
cJSON *cJSON_Parse(const char*);int cJSON_PrintPreallocated(cJSON*,char*,int,int);
