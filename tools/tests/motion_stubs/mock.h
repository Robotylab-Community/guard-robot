#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>
#include <stdio.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_ERR_NO_MEM 1
#define ESP_ERROR_CHECK(x) assert((x)==0)
#define ESP_LOGI(tag,...) do {(void)(tag);}while(0)
#define GPIO_MODE_OUTPUT 1
#define LEDC_LOW_SPEED_MODE 0
#define LEDC_TIMER_14_BIT 14
#define LEDC_TIMER_10_BIT 10
#define LEDC_AUTO_CLK 0
#define LEDC_TIMER_0 0
#define LEDC_TIMER_1 1
#define portMAX_DELAY 0
#define pdPASS 1
#define pdMS_TO_TICKS(n) (n)
typedef void *SemaphoreHandle_t;
typedef struct {uint64_t pin_bit_mask; int mode;} gpio_config_t;
typedef struct {int speed_mode,timer_num,duty_resolution,freq_hz,clk_cfg;} ledc_timer_config_t;
typedef struct {int gpio_num,speed_mode,channel,timer_sel,duty,hpoint;} ledc_channel_config_t;
static int levels[55];static uint32_t duties[8];static int timer_hz[2];static int channel_pin[8];static int64_t clock_us;
static int gpio_config(const gpio_config_t *p){(void)p;return 0;}
static int gpio_set_level(int p,int v){assert(p>=0&&p<55);levels[p]=v;return 0;}
static int ledc_timer_config(const ledc_timer_config_t *c){timer_hz[c->timer_num]=c->freq_hz;return 0;}
static int ledc_channel_config(const ledc_channel_config_t *c){channel_pin[c->channel]=c->gpio_num;duties[c->channel]=c->duty;return 0;}
static int ledc_set_duty(int mode,int c,uint32_t d){(void)mode;duties[c]=d;return 0;}
static int ledc_update_duty(int mode,int c){(void)mode;(void)c;return 0;}
static SemaphoreHandle_t xSemaphoreCreateMutex(void){return (void*)1;}
static int xSemaphoreTake(SemaphoreHandle_t s,int t){(void)s;(void)t;return 1;}
static int xSemaphoreGive(SemaphoreHandle_t s){(void)s;return 1;}
static int xTaskCreatePinnedToCore(void(*fn)(void*),const char*n,int stack,void*arg,int prio,void*out,int core){(void)fn;(void)n;(void)stack;(void)arg;(void)prio;(void)out;(void)core;return 1;}
static int xTaskCreate(void(*fn)(void*),const char*n,int stack,void*arg,int prio,void*out){return xTaskCreatePinnedToCore(fn,n,stack,arg,prio,out,0);}
static void (*delay_hook)(void);
static void vTaskDelay(int t){(void)t;if(delay_hook)delay_hook();}
static int64_t esp_timer_get_time(void){return clock_us;}
static void esp_rom_delay_us(int us){(void)us;}
