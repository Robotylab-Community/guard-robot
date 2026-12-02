#pragma once
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
/* Single caller or application photo mutex required. */
esp_err_t rg_photo_init(void);
esp_err_t rg_photo_read(uint8_t **data, size_t *len);
esp_err_t rg_photo_write(const uint8_t *data, size_t len);
// Module: Hardware Integration & Vision System | Author: Alesar Alkateb
اليسار c++ و c
