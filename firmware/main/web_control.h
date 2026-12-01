#pragma once
#include "esp_http_server.h"
esp_err_t rg_web_register(httpd_handle_t server);
void rg_ota_boot_watch(void);
void rg_ota_confirm_ready(void);
