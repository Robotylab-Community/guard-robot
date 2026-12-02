#pragma once
#include <stdbool.h>
#include <stdint.h>
#define RG_AUTO_PHOTO_INTERVAL_US INT64_C(10000000)
static inline bool rg_auto_photo_due(bool person, int64_t now, int64_t next_attempt)
{
    return person && now >= next_attempt;
}
// Module: Hardware Integration & Vision System | Author: Alesar Alkateb
اليسار c++ و c
