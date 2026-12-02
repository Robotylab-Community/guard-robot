#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_partition.h"
#include "photo_store.h"
static unsigned char flash[2*1024*1024], baseline[sizeof(flash)];
static esp_partition_t partition={sizeof(flash),false,0x810000};
static esp_partition_t app_partition={8*1024*1024,false,0x10000};
static esp_partition_t app1={0x5e0000,false,0xa20000};
static esp_partition_t ota={0x2000,false,0xa10000};
static int cut=-1, calls, partial, missing;
const esp_partition_t *esp_partition_find_first(int t,int s,const char *n) {
 if(t==0) {if(s==16){assert(!strcmp(n,"app0"));return &app_partition;}assert(s==17 && !strcmp(n,"app1"));return &app1;}
 if(t==1 && s==0){assert(!strcmp(n,"otadata"));return &ota;}
 assert(t==1 && s==0x40 && !strcmp(n,"photos"));return missing?NULL:&partition;
}
static int fail(void){return calls++==cut;}
esp_err_t esp_partition_read(const esp_partition_t *p,size_t o,void *d,size_t n){
 assert(p==&partition && o+n<=sizeof(flash)); if(fail())return ESP_FAIL; memcpy(d,flash+o,n);return 0;
}
esp_err_t esp_partition_write(const esp_partition_t *p,size_t o,const void *d,size_t n){
 assert(p==&partition && o+n<=sizeof(flash)); int f=fail();size_t count=f?(partial?n/2:0):n;
 for(size_t i=0;i<count;i++){unsigned char b=((const unsigned char*)d)[i];assert((flash[o+i]&b)==b);flash[o+i]&=b;}return f?ESP_FAIL:0;
}
esp_err_t esp_partition_erase_range(const esp_partition_t *p,size_t o,size_t n){
 assert(p==&partition && o+n<=sizeof(flash) && o%4096==0 && n%4096==0);
 int f=fail();memset(flash+o,255,f?(partial?n/2:0):n);return f?ESP_FAIL:0;
}
static void expect(const unsigned char *expected,size_t size){
 unsigned char *p;size_t n;assert(rg_photo_read(&p,&n)==0);assert(n==size && !memcmp(p,expected,n));free(p);
}
int main(void){
 unsigned char a[8192],b[12000];memset(a,23,sizeof(a));memset(b,91,sizeof(b));
 a[0]=b[0]=255;a[1]=b[1]=216;a[sizeof(a)-2]=b[sizeof(b)-2]=255;a[sizeof(a)-1]=b[sizeof(b)-1]=217;
 memset(flash,255,sizeof(flash));assert(rg_photo_init()==0);
 unsigned char *out;size_t n;assert(rg_photo_read(&out,&n)==ESP_ERR_NOT_FOUND);
 assert(rg_photo_write(a,sizeof(a))==0);assert(rg_photo_init()==0);expect(a,sizeof(a));
 memcpy(baseline,flash,sizeof(flash));calls=0;assert(rg_photo_write(b,sizeof(b))==0);int total=calls;
 assert(rg_photo_init()==0);expect(b,sizeof(b));
 for(int mode=0;mode<2;mode++)for(int point=0;point<total;point++){
  memcpy(flash,baseline,sizeof(flash));cut=-1;assert(rg_photo_init()==0);
  calls=0;cut=point;partial=mode;(void)rg_photo_write(b,sizeof(b));cut=-1;
  assert(rg_photo_init()==0);assert(rg_photo_read(&out,&n)==0);
  assert((n==sizeof(a)&&!memcmp(out,a,n))||(n==sizeof(b)&&!memcmp(out,b,n)));free(out);
 }
 cut=-1;for(int i=0;i<100;i++){assert(rg_photo_write(b,sizeof(b))==0);assert(rg_photo_init()==0);expect(b,sizeof(b));}
 assert(rg_photo_write((const unsigned char*)"bad",3)==ESP_ERR_INVALID_ARG);
 missing=1;assert(rg_photo_init()==ESP_ERR_NOT_FOUND);assert(rg_photo_write(a,sizeof(a))==ESP_ERR_INVALID_STATE);
 missing=0;
 unsigned bad_addresses[]={0x1010000,0x1110000,0x10000,0x800000,0};
 for(size_t i=0;i<sizeof(bad_addresses)/sizeof(bad_addresses[0]);i++) {
  partition.address=bad_addresses[i];calls=0;
  assert(rg_photo_init()==ESP_ERR_INVALID_SIZE);
  assert(rg_photo_write(a,sizeof(a))==ESP_ERR_INVALID_STATE);
  assert(calls==0); /* no reads or destructive operations in unsafe layout */
 }
 partition.address=0x810000;app_partition.size=16*1024*1024;calls=0;
 assert(rg_photo_init()==ESP_ERR_INVALID_SIZE);assert(calls==0);
 app_partition.size=8*1024*1024;
 assert(rg_photo_init()==ESP_OK);
 app1.address=0x1010000;calls=0;assert(rg_photo_init()==ESP_ERR_INVALID_SIZE&&calls==0);app1.address=0xa20000;
 assert(rg_photo_init()==ESP_OK);
 puts("PASS: old >16 MiB addresses, app overlap and unexpected addresses rejected before all flash I/O");
 printf("PASS: empty, save, replace, reboot simulation, %d interrupted/error cases, 100 saves, bad input, missing partition\n",total*2);
}
// Module: Hardware Integration & Vision System | Author: Alesar Alkateb
اليسار c++ و c
