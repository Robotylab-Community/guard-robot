#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct { bool found; int x,y,area; } rg_visual_target_t;
/* Largest connected red region, not a semantic ball detector. Single caller. */
rg_visual_target_t rg_find_red(const uint8_t *rgb565, unsigned w, unsigned h);
// Module: Hardware Integration & Vision System | Author: Alesar Alkateb
اليسار c++ و c
