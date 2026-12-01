#include "../../firmware/main/robot_control.c"
int main(void) {
 assert(robot_control_init()==0);motion_tick();
 assert(timer_hz[0]==1000 && timer_hz[1]==50);
 int pins[]={20,21,22,23,32,33};for(int i=0;i<6;i++){assert(channel_pin[i]==pins[i]);assert(duties[i]==0);}
 handle_line("car leftmotor 25");motion_tick();assert(duties[0]>0&&duties[1]==0&&levels[2]==1&&levels[3]==0);
 clock_us=500001;motion_tick();assert(duties[0]==0&&duties[1]==0);
 handle_line("car rightmotor 25");motion_tick();assert(duties[1]>0&&duties[0]==0&&levels[4]==1);
 handle_line("stop");motion_tick();assert(duties[0]==0&&duties[1]==0);
 const char *cmd[]={"car forward 30","car backward 30","car left 30","car right 30"};
 int expected[][4]={{1,0,1,0},{0,1,0,1},{0,1,1,0},{1,0,0,1}};
 for(int i=0;i<4;i++){handle_line(cmd[i]);motion_tick();for(int p=0;p<4;p++)assert(levels[p+2]==expected[i][p]);}
 handle_line("stop");motion_tick();
 const char *bad[]={"car forward 91","car forward nope","car wrong 20","car forward 20 trailing","servo base 181","servo base 14","servo wrist 90","servo base 90.5"};
 for(unsigned i=0;i<sizeof(bad)/sizeof(bad[0]);i++){handle_line(bad[i]);motion_tick();assert(direction==0);for(int j=0;j<4;j++)assert(!active[j]);}
 handle_line("servo base 95");motion_tick();assert(positions[0]==91&&duties[2]>0&&duties[3]==0);
 for(int i=0;i<10;i++)motion_tick();assert(positions[0]==95);
 handle_line("servo base 140");motion_tick();int old=positions[0];handle_line("stop");for(int i=0;i<10;i++)motion_tick();assert(positions[0]==old&&duties[2]>0);
 handle_line("release");motion_tick();for(int i=0;i<6;i++)assert(duties[i]==0);
 for(int j=0;j<4;j++) {char c[50];snprintf(c,sizeof(c),"servo %s 90",joint_names[j]);handle_line(c);for(int k=0;k<90;k++)motion_tick();assert(positions[j]==90);assert(duties[j+2]==1228);handle_line("release");motion_tick();}
 handle_line("servo shoulder 105");motion_tick();
 handle_line("car forward 40");motion_tick();assert(direction==0&&active[1]);
 handle_line("servo gripper 95");motion_tick();assert(!active[1]&&active[3]);
 handle_line("release");motion_tick();handle_line("car forward 40");motion_tick();
 assert(direction==1);handle_line("servo base 95");motion_tick();
 assert(direction==0&&duties[0]==0&&duties[1]==0&&active[0]);
 handle_line("release");motion_tick();
 handle_line("sequence start");motion_tick();assert(direction==0);
 for(int i=0;i<6;i++)assert(duties[i]==0);
 handle_line("vision start");motion_tick();assert(vision_state==V_OFF);
 for(int i=0;i<6;i++)assert(duties[i]==0);
 assert(robot_web_car(1,90));motion_tick();assert(duties[0]==920&&duties[1]==920);
 clock_us=deadline;motion_tick();assert(direction==0);
 assert(!robot_web_car(1,91));assert(!robot_web_servo(4,90));
 assert(robot_web_servo(1,105));motion_tick();assert(!robot_web_car(1,20));
 assert(!robot_update_begin());robot_web_stop(true);motion_tick();
 delay_hook=motion_tick;assert(robot_update_begin());
 assert(maintenance_ack&&duties[0]==0&&duties[1]==0);
 assert(!robot_web_car(1,30)&&!robot_web_servo(0,95));
 handle_line("car forward 25");motion_tick();assert(direction==0);
 robot_update_end();assert(robot_web_car(1,20));robot_web_stop(true);motion_tick();
 char json[512];assert(robot_web_status(json,sizeof(json))>0);
 puts("PASS: web range checks, 90% duty, interlock, update idle ack, movement locked during OTA");
 puts("PASS: manual motion, isolated servo, car/arm interlock, override stops car, timed autonomy disabled");
}
