#include "../../firmware/main/web_control.c"
static esp_partition_t running={0x10000,0x800000},next={0xa20000,0x5e0000};
static int begins,writes,ends,aborts,commits,reboots,unlocks,fail_stage;
static bool idle=true;static size_t bytes,truncate_at;static int image_state;static int validated;
const esp_partition_t *esp_ota_get_running_partition(void){return &running;}
const esp_partition_t *esp_ota_get_next_update_partition(const esp_partition_t *p){(void)p;return &next;}
int esp_ota_get_state_partition(const esp_partition_t*p,esp_ota_img_states_t*s){(void)p;*s=image_state;return 0;}
int esp_ota_mark_app_valid_cancel_rollback(void){validated++;return 0;}
int esp_ota_begin(const esp_partition_t*p,size_t n,esp_ota_handle_t*h){assert(p==&next);assert(n<=next.size);begins++;*h=1;return fail_stage==1?-1:0;}
int esp_ota_write(esp_ota_handle_t h,const void*p,size_t n){assert(h==1);assert(p);writes++;bytes+=n;return fail_stage==2?-1:0;}
int esp_ota_end(esp_ota_handle_t h){assert(h==1);ends++;return fail_stage==3?-1:0;}
int esp_ota_abort(esp_ota_handle_t h){assert(h==1);aborts++;return 0;}
int esp_ota_set_boot_partition(const esp_partition_t*p){assert(p==&next);commits++;return fail_stage==4?-1:0;}
bool robot_update_begin(void){return idle;}
void robot_update_end(void){unlocks++;}
int64_t esp_timer_get_time(void){return 0;}
int esp_timer_create(const esp_timer_create_args_t*a,esp_timer_handle_t*h){assert(a->callback);*h=(void*)1;return 0;}
int esp_timer_start_once(esp_timer_handle_t h,uint64_t t){(void)h;if(t==1500000)reboots++;return 0;}
int esp_timer_stop(esp_timer_handle_t h){(void)h;return 0;}
void esp_restart(void){reboots++;}
size_t httpd_req_get_hdr_value_len(httpd_req_t*r,const char*k){(void)k;return strlen(r->key);}
int httpd_req_get_hdr_value_str(httpd_req_t*r,const char*k,char*b,size_t n){(void)k;snprintf(b,n,"%s",r->key);return 0;}
int httpd_req_recv(httpd_req_t*r,char*b,size_t n){if(truncate_at&&r->consumed>=truncate_at)return 0;if(n>97)n=97;if(truncate_at&&r->consumed+n>truncate_at)n=truncate_at-r->consumed;memcpy(b,r->body+r->consumed,n);r->consumed+=n;return (int)n;}
int httpd_resp_set_status(httpd_req_t*r,const char*s){r->status=s;return 0;}
int httpd_resp_set_type(httpd_req_t*r,const char*s){(void)r;(void)s;return 0;}
int httpd_resp_set_hdr(httpd_req_t*r,const char*k,const char*v){(void)r;(void)k;(void)v;return 0;}
int httpd_resp_sendstr(httpd_req_t*r,const char*s){snprintf(r->response,sizeof(r->response),"%s",s);return 0;}
static unsigned char image[9000];
static httpd_req_t fresh(void){
 begins=writes=ends=aborts=commits=reboots=unlocks=fail_stage=0;bytes=truncate_at=0;idle=true;atomic_store(&confirmed,true);next.address=0xa20000;
 memset(image,0,sizeof(image));esp_image_header_t h={.magic=ESP_IMAGE_HEADER_MAGIC,.chip_id=ESP_CHIP_ID_ESP32P4};esp_app_desc_t d={.magic_word=ESP_APP_DESC_MAGIC_WORD};strcpy(d.project_name,"robotguard_web_ota");memcpy(image,&h,sizeof(h));memcpy(image+32,&d,sizeof(d));
 return (httpd_req_t){.content_len=sizeof(image),.key=ROBOT_ACCESS_KEY,.body=image};
}
int main(void){
 _Static_assert(sizeof(esp_image_header_t)==24,"header");_Static_assert(sizeof(esp_app_desc_t)==256,"descriptor");
 httpd_req_t r=fresh();r.key="wrong";ota_handler(&r);assert(!begins&&!commits&&!strcmp(r.status,"401 Unauthorized"));
 r=fresh();atomic_store(&confirmed,false);ota_handler(&r);assert(!begins&&!commits);
 r=fresh();r.content_len=OTA_LIMIT+1;ota_handler(&r);assert(!begins&&!commits);
 r=fresh();r.content_len=287;ota_handler(&r);assert(!begins&&!commits);
 r=fresh();next.address=0x1100000;ota_handler(&r);assert(!begins&&!commits);
 r=fresh();image[0]=0;ota_handler(&r);assert(!begins&&!commits);
 r=fresh();image[12]=13;ota_handler(&r);assert(!begins&&!commits);
 r=fresh();image[80]='x';ota_handler(&r);assert(!begins&&!commits);
 r=fresh();idle=false;ota_handler(&r);assert(!begins&&!commits);
 for(int stage=1;stage<=4;stage++){r=fresh();fail_stage=stage;ota_handler(&r);assert(begins==1&&unlocks==1&&!reboots);if(stage<4)assert(!commits);if(stage==2)assert(aborts==1);}
 r=fresh();truncate_at=400;ota_handler(&r);assert(begins==1&&aborts==1&&!commits&&unlocks==1);
 r=fresh();ota_handler(&r);assert(begins==1&&bytes==sizeof(image)&&ends==1&&commits==1&&reboots==1&&!unlocks&&!strcmp(r.status,"200 OK"));
 atomic_store(&confirmed,false);image_state=ESP_OTA_IMG_PENDING_VERIFY;rg_ota_boot_watch();verify_timeout(NULL);assert(reboots==2);rg_ota_confirm_ready();assert(validated==1);verify_timeout(NULL);assert(reboots==2);
 puts("PASS: OTA authentication, idle gate, size/layout/chip/project validation, interrupted upload, begin/write/end/commit failures, success, boot verification timer (host mocks)");
}
// Module: Hardware Integration & Vision System | Author: Alesar Alkateb
اليسار c++ و c
