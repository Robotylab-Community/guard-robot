#include "web_control.h"
#include "robot_control.h"
#include "web_assets.h"
#include "robot_access.h"
#include "esp_ota_ops.h"
#include "esp_app_desc.h"
#include "esp_app_format.h"
#include "esp_system.h"
#include "esp_check.h"
#include "esp_timer.h"
#include "cJSON.h"
#include <stdatomic.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define OTA_LIMIT 0x5e0000u
static atomic_bool confirmed;
static esp_timer_handle_t boot_timer,reboot_timer;
static void restart_cb(void *arg){(void)arg;esp_restart();}
static void verify_timeout(void *arg){(void)arg;if(!atomic_load(&confirmed))esp_restart();}
void rg_ota_boot_watch(void)
{
    esp_ota_img_states_t state;
    if(esp_ota_get_state_partition(esp_ota_get_running_partition(),&state)==ESP_OK && state==ESP_OTA_IMG_PENDING_VERIFY){
        esp_timer_create_args_t a={.callback=verify_timeout,.name="ota_verify"};
        ESP_ERROR_CHECK(esp_timer_create(&a,&boot_timer));
        ESP_ERROR_CHECK(esp_timer_start_once(boot_timer,120000000));
    }
}
void rg_ota_confirm_ready(void)
{
    esp_ota_img_states_t state;
    if(esp_ota_get_state_partition(esp_ota_get_running_partition(),&state)==ESP_OK && state==ESP_OTA_IMG_PENDING_VERIFY)
        ESP_ERROR_CHECK(esp_ota_mark_app_valid_cancel_rollback());
    atomic_store(&confirmed,true);
    if(boot_timer)(void)esp_timer_stop(boot_timer);
}
static esp_err_t reply(httpd_req_t *r,const char *status,const char *body)
{
    httpd_resp_set_status(r,status);httpd_resp_set_type(r,"application/json");
    httpd_resp_set_hdr(r,"Cache-Control","no-store");
    return httpd_resp_sendstr(r,body);
}
static bool auth(httpd_req_t *r)
{
    char provided[80];size_t n=strlen(ROBOT_ACCESS_KEY);
    if(n<32 || n>=sizeof(provided) || httpd_req_get_hdr_value_len(r,"X-Robot-Key")!=n ||
        httpd_req_get_hdr_value_str(r,"X-Robot-Key",provided,sizeof(provided))!=ESP_OK){
        reply(r,"401 Unauthorized","{\"error\":\"Enter the robot access key\"}");return false;
    }
    unsigned diff=0;for(size_t i=0;i<n;i++)diff|=(unsigned char)provided[i]^(unsigned char)ROBOT_ACCESS_KEY[i];
    if(diff){reply(r,"401 Unauthorized","{\"error\":\"Invalid access key\"}");return false;}
    return true;
}
static bool receive_exact(httpd_req_t *r,char *out,size_t length)
{
    size_t done=0;int timeouts=0;
    while(done<length){
        int got=httpd_req_recv(r,out+done,length-done);
        if(got==HTTPD_SOCK_ERR_TIMEOUT && ++timeouts<=2)continue;
        if(got<=0)return false;
        done+=(size_t)got;
    }
    return true;
}
static bool integer(cJSON *o,const char *name,int *out)
{
    cJSON *v=cJSON_GetObjectItemCaseSensitive(o,name);
    if(!cJSON_IsNumber(v) || v->valuedouble!=(double)v->valueint)return false;
    *out=v->valueint;return true;
}
static esp_err_t control(httpd_req_t *r)
{
    if(!auth(r))return ESP_OK;
    if(r->content_len<2 || r->content_len>192)return reply(r,"400 Bad Request","{\"error\":\"Invalid command size\"}");
    char body[193];if(!receive_exact(r,body,r->content_len))return ESP_FAIL;body[r->content_len]=0;
    const char *end=NULL;cJSON *o=cJSON_ParseWithLengthOpts(body,r->content_len+1,&end,true);
    if(!cJSON_IsObject(o)){cJSON_Delete(o);return reply(r,"400 Bad Request","{\"error\":\"Invalid JSON\"}");}
    cJSON *kind=cJSON_GetObjectItemCaseSensitive(o,"kind");bool ok=false;int a,b,c;
    if(cJSON_IsString(kind)){
        if(!strcmp(kind->valuestring,"stop")){robot_web_stop(false);ok=true;}
        else if(!strcmp(kind->valuestring,"release")){robot_web_stop(true);ok=true;}
        else if(!strcmp(kind->valuestring,"car") && integer(o,"direction",&a) && integer(o,"speed",&b))ok=robot_web_car(a,b);
        else if((!strcmp(kind->valuestring,"patrol") || !strcmp(kind->valuestring,"turn_test")) &&
                integer(o,"speed",&a) && integer(o,"turn_ms",&b) && integer(o,"leg_ms",&c))
            ok=robot_patrol_start(a,b,c,!strcmp(kind->valuestring,"turn_test"));
        else if(!strcmp(kind->valuestring,"servo") && integer(o,"joint",&a) && integer(o,"angle",&b))ok=robot_web_servo(a,b);
    }
    cJSON_Delete(o);
    return ok?reply(r,"200 OK","{\"accepted\":true}"):reply(r,"409 Conflict","{\"error\":\"Command rejected: stop motion, release supported arm; patrol needs fresh QR1 and valid speed/turn/timeout\"}");
}
static esp_err_t status_handler(httpd_req_t *r)
{
    if(!auth(r))return ESP_OK;
    char motion[768],out[1024];if(!robot_web_status(motion,sizeof(motion)))return ESP_FAIL;
    const esp_app_desc_t *app=esp_app_get_description();
    /* Project/version from our build; cJSON escapes these strings. */
    cJSON *o=cJSON_CreateObject();if(!o)return ESP_ERR_NO_MEM;
    cJSON_AddStringToObject(o,"project",app->project_name);cJSON_AddStringToObject(o,"version",app->version);
    cJSON_AddNumberToObject(o,"ota_limit",OTA_LIMIT);cJSON_AddItemToObject(o,"motion",cJSON_Parse(motion));
    bool ok=cJSON_PrintPreallocated(o,out,sizeof(out),false);cJSON_Delete(o);
    return ok?reply(r,"200 OK",out):ESP_FAIL;
}
static esp_err_t ota_handler(httpd_req_t *r)
{
    if(!auth(r))return ESP_OK;
    if(!atomic_load(&confirmed))return reply(r,"409 Conflict","{\"error\":\"Startup checks not complete; wait for camera and AI\"}");
    const size_t prefix_size=sizeof(esp_image_header_t)+sizeof(esp_image_segment_header_t)+sizeof(esp_app_desc_t);
    if(r->content_len<prefix_size || r->content_len>OTA_LIMIT)
        return reply(r,"413 Content Too Large","{\"error\":\"Upload only this project's application .bin, at most 6160384 bytes\"}");
    const esp_partition_t *next=esp_ota_get_next_update_partition(NULL);
    if(!next || next==esp_ota_get_running_partition() || next->size<r->content_len ||
       (next->address!=0x10000u && next->address!=0xa20000u) || (uint64_t)next->address+next->size>0x1000000u)
        return reply(r,"409 Conflict","{\"error\":\"OTA partition layout unavailable; install USB migration first\"}");
    unsigned char buffer[4096];
    if(!receive_exact(r,(char*)buffer,prefix_size))return ESP_FAIL;
    esp_image_header_t header;esp_app_desc_t desc;
    memcpy(&header,buffer,sizeof(header));memcpy(&desc,buffer+sizeof(header)+sizeof(esp_image_segment_header_t),sizeof(desc));
    if(header.magic!=ESP_IMAGE_HEADER_MAGIC || header.chip_id!=ESP_CHIP_ID_ESP32P4 ||
       desc.magic_word!=ESP_APP_DESC_MAGIC_WORD || strncmp(desc.project_name,"robotguard_web_ota",sizeof(desc.project_name)))
        return reply(r,"400 Bad Request","{\"error\":\"Wrong image: expected robotguard_web_ota P4 application\"}");
    if(!robot_update_begin())return reply(r,"409 Conflict","{\"error\":\"Stop car, support arm, then Release servo PWM before update\"}");
    esp_ota_handle_t handle=0;esp_err_t e=esp_ota_begin(next,r->content_len,&handle);
    bool begun=e==ESP_OK;size_t received=prefix_size;
    if(begun)e=esp_ota_write(handle,buffer,prefix_size);
    int64_t limit=esp_timer_get_time()+180000000;
    while(e==ESP_OK && received<r->content_len){
        size_t n=r->content_len-received;if(n>sizeof(buffer))n=sizeof(buffer);
        if(esp_timer_get_time()>limit || !receive_exact(r,(char*)buffer,n)){e=ESP_FAIL;break;}
        e=esp_ota_write(handle,buffer,n);received+=n;
    }
    if(e==ESP_OK){e=esp_ota_end(handle);begun=false;}
    if(begun)(void)esp_ota_abort(handle);
    if(e==ESP_OK)e=esp_ota_set_boot_partition(next);
    if(e!=ESP_OK){robot_update_end();return reply(r,"400 Bad Request","{\"error\":\"Update failed validation or transfer; previous boot selection retained unless commit failed\"}");}
    /* Keep maintenance lock until reboot: no drive during the commit interval. */
    esp_err_t sent=reply(r,"200 OK","{\"accepted\":true,\"rebooting\":true}");
    ESP_ERROR_CHECK(esp_timer_start_once(reboot_timer,1500000));
    return sent;
}
static esp_err_t asset_handler(httpd_req_t *r)
{
    char path[96];size_t n=strcspn(r->uri,"?");if(n>=sizeof(path))return httpd_resp_send_404(r);
    memcpy(path,r->uri,n);path[n]=0;if(!strcmp(path,"/"))strcpy(path,"/index.html");
    const rg_asset_t *a=rg_asset_find(path);if(!a)return httpd_resp_send_404(r);
    httpd_resp_set_type(r,a->mime);httpd_resp_set_hdr(r,"Content-Encoding","gzip");
    httpd_resp_set_hdr(r,"Cache-Control","no-store");
    return httpd_resp_send(r,(const char*)a->data,a->length);
}
esp_err_t rg_web_register(httpd_handle_t s)
{
    esp_timer_create_args_t a={.callback=restart_cb,.name="ota_reboot"};
    ESP_RETURN_ON_ERROR(esp_timer_create(&a,&reboot_timer),"web","timer");
    const httpd_uri_t routes[]={
        {.uri="/api/control",.method=HTTP_POST,.handler=control},
        {.uri="/api/status",.method=HTTP_GET,.handler=status_handler},
        {.uri="/api/update",.method=HTTP_POST,.handler=ota_handler},
        {.uri="/*",.method=HTTP_GET,.handler=asset_handler}
    };
    for(size_t i=0;i<sizeof(routes)/sizeof(routes[0]);i++){
        esp_err_t e=httpd_register_uri_handler(s,&routes[i]);if(e!=ESP_OK)return e;
    }
    return ESP_OK;
}
