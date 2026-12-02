#include "../../firmware/main/robot_control.c"
static void see(int marker) { clock_us+=100000;robot_patrol_observe(marker,clock_us);motion_tick(); }
static void read_twice(int marker) { see(marker);see(marker); }
static void ready(void) { robot_web_stop(true);motion_tick();read_twice(1); }
static void turn(void) {
 assert(patrol_state==P_SETTLE);clock_us=patrol_until;robot_patrol_observe(0,clock_us);motion_tick();
 assert(patrol_state==P_TURN&&direction==4);assert(levels[2]==1&&levels[3]==0&&levels[4]==0&&levels[5]==1);
 clock_us=patrol_until;robot_patrol_observe(0,clock_us);motion_tick();assert(patrol_state==P_DRIVE&&direction==1);
 for(int i=0;i<4;i++)assert(!active[i]&&duties[i+2]==0);
}
int main(void) {
 assert(robot_control_init()==0);clock_us=100;motion_tick();
 assert(!robot_patrol_start(40,400,15000,false));
 assert(!robot_patrol_start(40,0,15000,true));assert(!robot_patrol_start(91,400,15000,true));
 ready();assert(robot_patrol_start(40,400,15000,false));motion_tick();
 assert(!robot_patrol_start(40,400,15000,false));assert(!robot_update_begin());
 turn();read_twice(1);assert(patrol_state==P_DRIVE); // Starting QR cannot retrigger.
 for(int marker=2;marker<=4;marker++) {
   see(marker);assert(patrol_state==P_DRIVE);
   see(marker);assert(patrol_last==marker&&direction==0);turn();
   read_twice(marker);assert(patrol_state==P_DRIVE); // Repeated frame results ignored.
 }
 read_twice(1);assert(patrol_state==P_DONE&&direction==0&&!strcmp(patrol_reason,"lap_complete"));
 for(int i=0;i<6;i++)assert(duties[i]==0);
 read_twice(1);assert(patrol_state==P_DONE); // No restart on another QR1 read.
 ready();assert(robot_patrol_start(40,400,15000,false));turn();read_twice(3);
 assert(patrol_state==P_FAULT&&!direction&&!strcmp(patrol_reason,"unexpected_qr"));
 ready();assert(robot_patrol_start(40,400,1000,false));turn();
 clock_us=patrol_leg_until;robot_patrol_observe(0,clock_us);motion_tick();
 assert(patrol_state==P_FAULT&&!strcmp(patrol_reason,"expected_qr_timeout"));
 ready();assert(robot_patrol_start(40,400,15000,false));turn();
 clock_us=qr_time+2000001;motion_tick();assert(patrol_state==P_FAULT&&!direction);
 ready();assert(robot_patrol_start(40,400,15000,false));robot_web_stop(false);motion_tick();
 assert(patrol_state==P_OFF&&!direction); // Stop also cancels the settle phase.
 ready();assert(robot_patrol_start(40,400,15000,false));turn();
 assert(robot_web_servo(0,95));motion_tick();assert(patrol_state==P_OFF&&!direction&&active[0]);
 assert(!robot_patrol_start(40,400,15000,true));
 ready();assert(robot_patrol_start(40,400,15000,true));motion_tick();assert(direction==4);
 clock_us=patrol_until;motion_tick();assert(patrol_state==P_DONE&&!direction);
 ready();clock_us+=1000001;assert(!robot_patrol_start(40,400,15000,false));
 ready();robot_patrol_observe(2,qr_time);assert(qr_marker==1); // Duplicate timestamps cannot refresh observations.
 delay_hook=motion_tick;assert(robot_update_begin());assert(!robot_patrol_start(40,400,15000,true));robot_update_end();
 char json[512];assert(robot_web_status(json,sizeof(json))>0);assert(strstr(json,"patrol_state"));
 puts("PASS: one lap, initial right turn, four ordered QR markers, duplicate/stale frames, wrong QR, leg timeout, camera timeout, stop/servo/OTA interlocks, bounded turn test, no arm output");
}
// Module: Hardware Integration & Vision System | Author: Alesar Alkateb
اليسار c++ و c
