#include "photo_store.h"
#include "esp_partition.h"
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#define SECTOR 4096u
#define SLOT (1024u * 1024u)
#define MAGIC 0x52475031u
/* Header is committed last, in a separate sector from JPEG data. */
typedef struct { uint32_t magic, generation, length, crc, header_crc; } header_t;
static const esp_partition_t *part;
static int active = -1;
static header_t current;
static uint32_t crc_step(uint32_t c, const uint8_t *p, size_t n)
{
    while (n--) {
        c ^= *p++;
        for (int j=0; j<8; j++) c = (c >> 1) ^ (0xedb88320u & (0u-(c & 1u)));
    }
    return c;
}
static uint32_t crc(const void *p, size_t n) { return ~crc_step(~0u,p,n); }
static esp_err_t check_data(int slot, const header_t *h)
{
    uint8_t buf[1024];
    uint32_t c = ~0u;
    for (size_t off=0; off<h->length;) {
        size_t n=h->length-off;
        if (n>sizeof(buf)) n=sizeof(buf);
        esp_err_t e=esp_partition_read(part,slot*SLOT+SECTOR+off,buf,n);
        if (e!=ESP_OK) return e;
        c=crc_step(c,buf,n); off+=n;
    }
    return ~c==h->crc ? ESP_OK : ESP_ERR_INVALID_CRC;
}
esp_err_t rg_photo_init(void)
{
    active=-1; memset(&current,0,sizeof(current));
    part=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,0x40,"photos");
    if (!part) return ESP_ERR_NOT_FOUND;
    /* Refuse old/high-address layouts BEFORE any flash read, erase or write.
     * The supplied runtime configuration lacks >16 MiB flash addressing.
     * Also validate the application extent to avoid writing inside its partition.
     */
    const esp_partition_t *a = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, "app0");
    const esp_partition_t *b = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1, "app1");
    const esp_partition_t *o = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA, "otadata");
    if (!a || !b || !o || a->address!=0x10000u || a->size!=0x800000u ||
        b->address!=0xa20000u || b->size!=0x5e0000u ||
        o->address!=0xa10000u || o->size!=0x2000u ||
        part->address!=0x810000u || part->size!=2*SLOT || part->encrypted) {
        part=NULL;return ESP_ERR_INVALID_SIZE;
    }
    for (int i=0;i<2;i++) {
        header_t h;
        esp_err_t e=esp_partition_read(part,i*SLOT,&h,sizeof(h));
        if (e!=ESP_OK) { part=NULL; return e; }
        if (h.magic!=MAGIC || !h.generation || !h.length || h.length>SLOT-SECTOR ||
            h.header_crc!=crc(&h,offsetof(header_t,header_crc))) continue;
        e=check_data(i,&h);
        if (e==ESP_ERR_INVALID_CRC) continue;
        if (e!=ESP_OK) { part=NULL; return e; }
        if (active<0 || h.generation>current.generation) { active=i; current=h; }
    }
    return ESP_OK;
}
esp_err_t rg_photo_read(uint8_t **data, size_t *len)
{
    if (!data || !len) return ESP_ERR_INVALID_ARG;
    *data=NULL; *len=0;
    if (!part) return ESP_ERR_INVALID_STATE;
    if (active<0) return ESP_ERR_NOT_FOUND;
    uint8_t *p=malloc(current.length);
    if (!p) return ESP_ERR_NO_MEM;
    esp_err_t e=esp_partition_read(part,active*SLOT+SECTOR,p,current.length);
    if (e==ESP_OK && crc(p,current.length)!=current.crc) e=ESP_ERR_INVALID_CRC;
    if (e!=ESP_OK) { free(p); return e; }
    *data=p; *len=current.length; return ESP_OK;
}
esp_err_t rg_photo_write(const uint8_t *data, size_t len)
{
    if (!part) return ESP_ERR_INVALID_STATE;
    if (!data || len<4 || data[0]!=0xff || data[1]!=0xd8 ||
        data[len-2]!=0xff || data[len-1]!=0xd9) return ESP_ERR_INVALID_ARG;
    if (len>SLOT-SECTOR) return ESP_ERR_INVALID_SIZE;
    if (current.generation==UINT32_MAX) return ESP_ERR_INVALID_STATE;
    int next=active==0?1:0;
    size_t base=next*SLOT;
    header_t h={MAGIC,current.generation+1,(uint32_t)len,crc(data,len),0};
    h.header_crc=crc(&h,offsetof(header_t,header_crc));
    /* Invalidate destination before touching its data. Old active slot survives. */
    esp_err_t e=esp_partition_erase_range(part,base,SECTOR);
    if (e!=ESP_OK) return e;
    size_t bytes=(len+SECTOR-1)/SECTOR*SECTOR;
    /* Small erase operations reduce the length of individual flash stalls. */
    for (size_t off=0;off<bytes;off+=SECTOR) {
        e=esp_partition_erase_range(part,base+SECTOR+off,SECTOR);
        if (e!=ESP_OK) return e;
    }
    e=esp_partition_write(part,base+SECTOR,data,len);
    if (e!=ESP_OK) return e;
    e=check_data(next,&h);
    if (e!=ESP_OK) return e;
    e=esp_partition_write(part,base,&h,sizeof(h));
    if (e!=ESP_OK) return e;
    header_t verify;
    e=esp_partition_read(part,base,&verify,sizeof(verify));
    if (e!=ESP_OK) return e;
    if (memcmp(&h,&verify,sizeof(h))) return ESP_ERR_INVALID_CRC;
    active=next; current=h;
    return ESP_OK;
}
// Module: Hardware Integration & Vision System | Author: Alesar Alkateb
اليسار c++ و c
