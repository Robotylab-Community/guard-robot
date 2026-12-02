#include "../../firmware/main/vision_config.h"
#undef RG_VISION_CALIBRATED
#define RG_VISION_CALIBRATED 1
#undef RG_VISION_GOAL_X
#define RG_VISION_GOAL_X 500
#undef RG_VISION_GOAL_Y
#define RG_VISION_GOAL_Y 500
#undef RG_VISION_GOAL_AREA
#define RG_VISION_GOAL_AREA 100
#undef RG_VISION_BASE_SIGN
#define RG_VISION_BASE_SIGN 1
#undef RG_VISION_SHOULDER_SIGN
#define RG_VISION_SHOULDER_SIGN 1
#undef RG_VISION_APPROACH_SIGN
#define RG_VISION_APPROACH_SIGN 1
#undef RG_VISION_MIN_ANGLES
#define RG_VISION_MIN_ANGLES {60,60,60,60}
#undef RG_VISION_MAX_ANGLES
#define RG_VISION_MAX_ANGLES {120,120,120,120}
#undef RG_VISION_HOME_ANGLES
#define RG_VISION_HOME_ANGLES {90,90,90,95}
#undef RG_VISION_GRIP_OPEN
#define RG_VISION_GRIP_OPEN 95
#undef RG_VISION_GRIP_CLOSE
#define RG_VISION_GRIP_CLOSE 80
#include "../../firmware/main/robot_control.c"
static void observe(int x,int y,int area,bool person) {
 rg_visual_target_t t={true,x,y,area};robot_vision_observe(t,person,clock_us);
}
static void advance(int ms) {
 for(int i=0;i<ms/20;i++){clock_us+=20000;if(i%50==0)observe(500,500,100,false);motion_tick();}
}
int main(void){
 assert(robot_control_init()==0);motion_tick();assert(vision_valid());
 clock_us=100000;observe(500,500,100,false);handle_line("vision start");assert(vision_state==V_HOME);
 advance(18000);assert(vision_state==V_TRACK);
 /* A fresh image offset causes one-degree base step only. */
 clock_us+=1000000;observe(700,500,100,false);motion_tick();assert(targets[0]==89&&direction==0);
 advance(1000);assert(positions[0]==89);
 advance(14000);assert(vision_state==V_DONE&&positions[3]==80&&positions[1]==105);
 assert(active[3]&&active[1]&&duties[0]==0&&duties[1]==0);
 handle_line("vision start");assert(vision_state==V_DONE); /* no restart */
 handle_line("stop");assert(vision_state==V_OFF);
 observe(500,500,100,true);handle_line("vision start");assert(vision_state==V_OFF);
 observe(500,500,100,false);handle_line("vision start");motion_tick();
 clock_us+=3000001;motion_tick();assert(vision_state==V_FAULT&&direction==0);
 handle_line("vision stop");observe(500,500,100,false);handle_line("vision start");
 advance(17000);assert(vision_state==V_TRACK);
 clock_us+=1000000;robot_vision_observe((rg_visual_target_t){0},false,clock_us);motion_tick();
 assert(vision_state==V_FAULT&&direction==0);
 handle_line("stop");observe(500,500,100,false);handle_line("vision start");advance(17000);
 clock_us+=1000000;observe(500,500,100,true);motion_tick();assert(vision_state==V_FAULT);
 puts("PASS: synthetic calibrated home/track/grasp/lift, no repeated run, stale/lost/person stops");
}
// Module: Hardware Integration & Vision System | Author: Alesar Alkateb
اليسار c++ و c
