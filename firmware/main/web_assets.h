#pragma once
#include <stddef.h>
typedef struct {const char *path,*mime;const unsigned char *data;size_t length;} rg_asset_t;
const rg_asset_t *rg_asset_find(const char *path);
