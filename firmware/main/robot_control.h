#pragma once
#include "esp_err.h"
esp_err_t robot_control_init(void);
esp_err_t robot_control_start_console(void);

#include "vision_target.h"
void robot_vision_observe(rg_visual_target_t target, bool person, int64_t frame_time);
#include <stddef.h>
/* Return false on invalid input, interlock, or maintenance lock. */
bool robot_web_car(int dir,int percent);
bool robot_web_servo(int joint,int angle);
void robot_web_stop(bool release);
size_t robot_web_status(char *out,size_t size);
bool robot_update_begin(void);
void robot_update_end(void);
bool robot_update_active(void);

void robot_patrol_observe(int marker,int64_t frame_time);
bool robot_patrol_start(int percent,int turn_ms,int leg_ms,bool test);
