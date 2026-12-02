#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

bool rg_ai_init(void);
/* Returns true only for a person >= 0.50 in this inference result. */
bool rg_ai_process_objects_rgb565(const uint8_t *rgb565, uint16_t width, uint16_t height);
/* Fresh frame marker: 1..4, zero for no matching QR, -1 if unavailable. */
int rg_ai_process_qr_rgb565(const uint8_t *rgb565, uint16_t width, uint16_t height);
void rg_ai_process_rgb565(const uint8_t *rgb565, uint16_t width, uint16_t height);
size_t rg_ai_detections_json(char *out, size_t out_size);
size_t rg_ai_qr_json(char *out, size_t out_size);
size_t rg_ai_status_json(char *out, size_t out_size);

#ifdef __cplusplus
}
#endif
// Module: Hardware Integration & Vision System | Author: Alesar Alkateb
اليسار c++ و c
