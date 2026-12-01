/* Integration of the supplied car component and Arduino arm command protocol.
 * All motor/servo writes belong to one worker task; serial commands only set targets.
 */
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "robot_control.h"
#include "robot_config.h"
#include "vision_config.h"
#include "vision_target.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

static const char *TAG = "robot_control";
static SemaphoreHandle_t lock;
static int direction, speed;
static int64_t deadline;
static int targets[4] = {90, 90, 90, 90};
static int positions[4] = {90, 90, 90, 90};
static bool active[4];
static bool hold_arm;
static bool maintenance;
static bool maintenance_ack;
enum { P_OFF, P_DRIVE, P_SETTLE, P_TURN, P_DONE, P_FAULT, P_TEST };
static int patrol_state, patrol_last, patrol_expected;
static int patrol_speed, patrol_turn_ms, patrol_leg_ms;
static int qr_marker, qr_count;
static int64_t qr_time, patrol_until, patrol_leg_until, patrol_accept_after;
static const char *patrol_reason="idle";
static bool patrol_running(void) { return patrol_state==P_DRIVE || patrol_state==P_SETTLE || patrol_state==P_TURN || patrol_state==P_TEST; }
static void patrol_cancel(void) { patrol_state=P_OFF; patrol_reason="stopped"; }
static void patrol_fault(const char *why) { patrol_state=P_FAULT; patrol_reason=why; direction=0;speed=0; }

static const int servo_pins[4] = {ROBOT_BASE, ROBOT_SHOULDER, ROBOT_ELBOW, ROBOT_GRIPPER};
static const char *joint_names[4] = {"base", "shoulder", "elbow", "gripper"};
static void pwm(int channel, uint32_t duty)
{
    ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, channel, duty));
    ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, channel));
}

static void motor_outputs(int dir, int percent)
{
    /* Remove drive before changing H-bridge direction. */
    pwm(0, 0); pwm(1, 0);
    gpio_set_level(ROBOT_IN1, 0); gpio_set_level(ROBOT_IN2, 0);
    gpio_set_level(ROBOT_IN3, 0); gpio_set_level(ROBOT_IN4, 0);
    if (dir == 0 || percent == 0) return;
    esp_rom_delay_us(100);
    bool left_forward = dir == 1 || dir == 4;
    bool right_forward = dir == 1 || dir == 3;
    if (dir == 5) { gpio_set_level(ROBOT_IN1,1); pwm(0,1023U*percent/100); return; }
    if (dir == 6) { gpio_set_level(ROBOT_IN3,1); pwm(1,1023U*percent/100); return; }
    gpio_set_level(left_forward ? ROBOT_IN1 : ROBOT_IN2, 1);
    gpio_set_level(right_forward ? ROBOT_IN3 : ROBOT_IN4, 1);
    pwm(0, 1023U * percent / 100); pwm(1, 1023U * percent / 100);
}

/* Vision movement runs on the existing motor worker under the same lock. */
enum { V_OFF, V_HOME, V_TRACK, V_CLOSE, V_LIFT, V_DONE, V_FAULT };
static int vision_state;
static rg_visual_target_t visual;
static int64_t visual_time,visual_used,vision_phase_time,vision_started;
static bool visual_person;
static int vision_home_joint,vision_steps,vision_stable,vision_search;
static int vision_previous_error,vision_worse,vision_axis=-1;
static const int vision_min[4]=RG_VISION_MIN_ANGLES;
static const int vision_max[4]=RG_VISION_MAX_ANGLES;
static const int vision_home[4]=RG_VISION_HOME_ANGLES;
static bool vision_valid(void)
{
    if(!RG_VISION_CALIBRATED || RG_VISION_GOAL_X<0 || RG_VISION_GOAL_X>1000 ||
       RG_VISION_GOAL_Y<0 || RG_VISION_GOAL_Y>1000 || RG_VISION_GOAL_AREA<8 || RG_VISION_GOAL_AREA>600 ||
       abs(RG_VISION_BASE_SIGN)!=1 || abs(RG_VISION_SHOULDER_SIGN)!=1 || abs(RG_VISION_APPROACH_SIGN)!=1) return false;
    for(int i=0;i<4;i++) if(vision_min[i]<15 || vision_max[i]>165 || vision_min[i]>=vision_max[i] ||
        vision_home[i]<vision_min[i] || vision_home[i]>vision_max[i]) return false;
    return RG_VISION_GRIP_OPEN>=vision_min[3] && RG_VISION_GRIP_OPEN<=vision_max[3] &&
        RG_VISION_GRIP_CLOSE>=vision_min[3] && RG_VISION_GRIP_CLOSE<=vision_max[3] &&
        RG_VISION_GRIP_OPEN!=RG_VISION_GRIP_CLOSE &&
        vision_home[3]==RG_VISION_GRIP_OPEN && RG_VISION_LIFT_ANGLE>=vision_min[1] && RG_VISION_LIFT_ANGLE<=vision_max[1];
}
static void vision_cancel(void)
{
    patrol_cancel();vision_state=V_OFF;direction=0;speed=0;
    for(int i=0;i<4;i++)targets[i]=positions[i];
    hold_arm=true;
}
static void vision_fault(const char *reason)
{
    vision_cancel();vision_state=V_FAULT;
    printf("VISION stopped: %s; support arm before release\n",reason);
}
static bool vision_move(int joint,int angle)
{
    if(angle<vision_min[joint] || angle>vision_max[joint]){vision_fault("calibrated joint limit");return false;}
    targets[joint]=angle;active[joint]=true;hold_arm=false;return true;
}
void robot_vision_observe(rg_visual_target_t target,bool person,int64_t frame_time)
{
    xSemaphoreTake(lock,portMAX_DELAY);
    visual=target;visual_person=person;visual_time=frame_time;
    xSemaphoreGive(lock);
}
static void vision_tick(int64_t now)
{
    if(vision_state==V_OFF || vision_state==V_DONE || vision_state==V_FAULT)return;
    if(now<visual_time || now-visual_time>3000000){vision_fault("camera/inference result stale");return;}
    if(visual_person){vision_fault("person detected; automatic motion stopped");return;}
    if(now-vision_started>180000000){vision_fault("180-second operation limit");return;}
    if(vision_state==V_HOME){
        if(now<vision_phase_time)return;
        if(vision_home_joint<4){
            if(vision_move(vision_home_joint,vision_home[vision_home_joint])){
                vision_home_joint++;vision_phase_time=now+4000000;
            }
        }else{vision_state=V_TRACK;visual_used=visual_time;vision_stable=0;}
        return;
    }
    if(vision_state==V_CLOSE){
        if(now>=vision_phase_time && positions[3]==targets[3]){
            if(vision_move(1,RG_VISION_LIFT_ANGLE)){vision_state=V_LIFT;vision_phase_time=now+4000000;}
        }
        return;
    }
    if(vision_state==V_LIFT){
        if(now>=vision_phase_time && positions[1]==targets[1]){
            vision_state=V_DONE;puts("VISION: grasp/lift commands completed; holding. Success is NOT measured.");
        }
        return;
    }
    if(now<vision_phase_time || visual_time<=visual_used || visual_time<vision_phase_time)return;
    visual_used=visual_time;
    for(int i=0;i<4;i++)if(active[i] && positions[i]!=targets[i])return;
    if(!visual.found){
        vision_stable=0;direction=0;speed=0;
        if(RG_VISION_ALLOW_SEARCH && vision_steps==0 && vision_search<10){
            direction=1;speed=25;deadline=now+200000;vision_search++;vision_phase_time=now+1200000;
        }else{vision_fault("target absent or lost; no blind arm movement");}
        return;
    }
    direction=0;speed=0;
    int ex=visual.x-RG_VISION_GOAL_X,ey=visual.y-RG_VISION_GOAL_Y;
    int ea=visual.area-RG_VISION_GOAL_AREA;
    int area_tol=RG_VISION_GOAL_AREA/8;if(area_tol<3)area_tol=3;
    int axis=-1,delta=0,error=0;
    if(abs(ex)>35){axis=0;delta=(ex>0?-1:1)*RG_VISION_BASE_SIGN;error=abs(ex);}
    else if(abs(ey)>35){axis=1;delta=(ey>0?-1:1)*RG_VISION_SHOULDER_SIGN;error=abs(ey);}
    else if(abs(ea)>area_tol){axis=2;delta=(ea>0?-1:1)*RG_VISION_APPROACH_SIGN;error=abs(ea);}
    if(axis<0){
        if(++vision_stable>=3){
            if(vision_move(3,RG_VISION_GRIP_CLOSE)){vision_state=V_CLOSE;vision_phase_time=now+4000000;}
        }
        return;
    }
    vision_stable=0;
    if(axis==vision_axis && error>vision_previous_error+5)vision_worse++;else vision_worse=0;
    vision_axis=axis;vision_previous_error=error;
    if(vision_worse>=3){vision_fault("tracking diverged; check servo sign/calibration");return;}
    if(++vision_steps>120){vision_fault("tracking step limit");return;}
    if(vision_move(axis,positions[axis]+delta))vision_phase_time=now+600000;
}
static bool vision_command(const char *line)
{
    if(!strcmp(line,"vision status")){
        xSemaphoreTake(lock,portMAX_DELAY);
        printf("VISION state=%d calibrated=%d found=%d x=%d y=%d area=%d person=%d age_ms=%lld\n",vision_state,vision_valid(),visual.found,visual.x,visual.y,visual.area,visual_person,(long long)((esp_timer_get_time()-visual_time)/1000));
        xSemaphoreGive(lock);return true;
    }
    if(!strcmp(line,"vision stop")){
        xSemaphoreTake(lock,portMAX_DELAY);vision_cancel();xSemaphoreGive(lock);
        puts("VISION cancelled; car stopped, arm holds");return true;
    }
    if(!strcmp(line,"vision start")){
        xSemaphoreTake(lock,portMAX_DELAY);
        int64_t now=esp_timer_get_time();
        if(!vision_valid()){puts("VISION refused: calibrate main/vision_config.h first");}
        else if(vision_state!=V_OFF || direction || patrol_running()){puts("VISION refused: stop existing motion first");}
        else if(now<visual_time || now-visual_time>3000000 || visual_person || (!visual.found && !RG_VISION_ALLOW_SEARCH)){
            puts("VISION refused: need fresh camera result, no person, and a visible target");
        }else{
            for(int i=0;i<4;i++)targets[i]=positions[i];
            vision_cancel();direction=0;speed=0;hold_arm=true;vision_state=V_HOME;vision_home_joint=0;
            vision_steps=vision_stable=vision_search=vision_worse=0;vision_axis=-1;
            vision_started=now;vision_phase_time=now;
            puts("VISION starting calibrated pose, then tracking. Holding PWM stays ON on other joints.");
        }
        xSemaphoreGive(lock);return true;
    }
    return false;
}

/* QR timestamps refer to captured frames, never the five-second web result cache. */
void robot_patrol_observe(int marker,int64_t frame_time)
{
    xSemaphoreTake(lock,portMAX_DELAY);
    if(frame_time>qr_time){
        qr_count=(marker>0 && marker==qr_marker && frame_time-qr_time<=1500000)?qr_count+1:1;
        if(qr_count>2)qr_count=2;
        qr_marker=marker;qr_time=frame_time;
    }
    xSemaphoreGive(lock);
}
static void patrol_tick(int64_t now)
{
    if(!patrol_running())return;
    if(patrol_state==P_TEST){
        if(now>=patrol_until){direction=0;speed=0;patrol_state=P_DONE;patrol_reason="turn_test_done";}
        return;
    }
    if(now<qr_time || now-qr_time>2000000){patrol_fault("camera_or_qr_stale");return;}
    if(patrol_state==P_SETTLE){
        if(now>=patrol_until){patrol_state=P_TURN;direction=4;speed=patrol_speed;
            patrol_until=now+(int64_t)patrol_turn_ms*1000;deadline=patrol_until;}
        return;
    }
    if(patrol_state==P_TURN){
        if(now>=patrol_until){
            patrol_state=P_DRIVE;direction=1;speed=patrol_speed;
            patrol_leg_until=now+(int64_t)patrol_leg_ms*1000;
            patrol_accept_after=now;qr_count=0;deadline=now+100000;
        }
        return;
    }
    if(now>=patrol_leg_until){patrol_fault("expected_qr_timeout");return;}
    if(qr_time>patrol_accept_after && qr_count>=2 && qr_marker>0 && qr_marker!=patrol_last){
        if(qr_marker!=patrol_expected){patrol_fault("unexpected_qr");return;}
        patrol_last=qr_marker;direction=0;speed=0;
        if(qr_marker==1){patrol_state=P_DONE;patrol_reason="lap_complete";return;}
        patrol_expected=qr_marker==4?1:qr_marker+1;
        patrol_state=P_SETTLE;patrol_until=now+300000;patrol_reason="running";
        return;
    }
    direction=1;speed=patrol_speed;deadline=now+100000;
}
bool robot_patrol_start(int percent,int turn_ms,int leg_ms,bool test)
{
    if(percent<20 || percent>90 || turn_ms<100 || turn_ms>2000 || leg_ms<1000 || leg_ms>30000)return false;
    xSemaphoreTake(lock,portMAX_DELAY);
    int64_t now=esp_timer_get_time();
    bool busy=maintenance || direction || patrol_running() || vision_state!=V_OFF;
    for(int i=0;i<4;i++)if(active[i])busy=true;
    if(busy || (!test && (qr_marker!=1 || qr_count<2 || now<qr_time || now-qr_time>1000000))){
        xSemaphoreGive(lock);return false;
    }
    patrol_speed=percent;patrol_turn_ms=turn_ms;patrol_leg_ms=leg_ms;
    patrol_last=1;patrol_expected=2;patrol_accept_after=now;qr_count=0;
    patrol_state=test?P_TEST:P_SETTLE;patrol_reason=test?"turn_test":"running";
    patrol_until=now+(test?(int64_t)turn_ms*1000:300000);
    patrol_leg_until=now+(int64_t)leg_ms*1000;
    direction=test?4:0;speed=test?percent:0;deadline=patrol_until;
    xSemaphoreGive(lock);return true;
}

static void motion_tick(void)
{
    static int prev_dir = -1, prev_speed = -1;
        int64_t now = esp_timer_get_time();
        xSemaphoreTake(lock, portMAX_DELAY);
        if (maintenance) {
            patrol_cancel();direction=0;speed=0;vision_state=V_OFF;
            for(int i=0;i<4;i++)active[i]=false;
        } else { vision_tick(now);patrol_tick(now); }
        if (direction && now >= deadline) { direction = 0; speed = 0; }
        if (direction != prev_dir || speed != prev_speed) {
            motor_outputs(direction, speed);
            prev_dir = direction; prev_speed = speed;
        }
        for (int i = 0; i < 4; ++i) {
            if (!active[i]) { pwm(i + 2, 0); continue; }
            if (!hold_arm) {
                if (positions[i] < targets[i]) ++positions[i];
                if (positions[i] > targets[i]) --positions[i];
            }
            uint32_t pulse = ROBOT_SERVO_MIN_US +
                (ROBOT_SERVO_MAX_US - ROBOT_SERVO_MIN_US) * positions[i] / 180;
            pwm(i + 2, pulse * 16384U / 20000U);
        }
        if(maintenance)maintenance_ack=true;
        xSemaphoreGive(lock);
}
static void motion_worker(void *arg)
{
    (void)arg;
    while (true) {
        motion_tick();
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

esp_err_t robot_control_init(void)
{
    lock = xSemaphoreCreateMutex();
    if (!lock) return ESP_ERR_NO_MEM;
    gpio_config_t pins = {.pin_bit_mask = (1ULL<<ROBOT_IN1)|(1ULL<<ROBOT_IN2)|
        (1ULL<<ROBOT_IN3)|(1ULL<<ROBOT_IN4), .mode=GPIO_MODE_OUTPUT};
    ESP_ERROR_CHECK(gpio_config(&pins));
    gpio_set_level(ROBOT_IN1,0); gpio_set_level(ROBOT_IN2,0);
    gpio_set_level(ROBOT_IN3,0); gpio_set_level(ROBOT_IN4,0);
    for (int t = 0; t < 2; ++t) {
        ledc_timer_config_t tc = {.speed_mode=LEDC_LOW_SPEED_MODE, .timer_num=t,
            .duty_resolution=t ? LEDC_TIMER_14_BIT : LEDC_TIMER_10_BIT,
            .freq_hz=t ? 50 : 1000, .clk_cfg=LEDC_AUTO_CLK};
        ESP_ERROR_CHECK(ledc_timer_config(&tc));
    }
    for (int ch = 0; ch < 6; ++ch) {
        ledc_channel_config_t cc = {.gpio_num=ch<2 ? (ch==0 ? ROBOT_ENA : ROBOT_ENB) : servo_pins[ch-2],
            .speed_mode=LEDC_LOW_SPEED_MODE, .channel=ch, .timer_sel=ch<2 ? LEDC_TIMER_0 : LEDC_TIMER_1,
            .duty=0, .hpoint=0};
        ESP_ERROR_CHECK(ledc_channel_config(&cc));
    }
    if (xTaskCreatePinnedToCore(motion_worker,"robot_motion",4096,NULL,6,NULL,0) != pdPASS)
        return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG,"Motors stopped; servo pulses OFF until explicit command");
    return ESP_OK;
}


static void print_status(void)
{
    xSemaphoreTake(lock,portMAX_DELAY);
    printf("\nCAR direction=%d speed=%d; ARM command angles (NOT measured):\n",direction,speed);
    for(int i=0;i<4;i++) printf("  %s: %d target=%d pulses=%s\n",joint_names[i],positions[i],targets[i],active[i]?"ON":"OFF");
    xSemaphoreGive(lock);
}
static void stop_motion(void)
{
    xSemaphoreTake(lock,portMAX_DELAY);
    vision_cancel(); direction=0; speed=0; hold_arm=true;
    for(int i=0;i<4;i++) targets[i]=positions[i];
    xSemaphoreGive(lock);
    puts("STOP: car stopped, arm holds its last commanded position");
}
static void handle_line(const char *line)
{
    xSemaphoreTake(lock,portMAX_DELAY);bool updating=maintenance;xSemaphoreGive(lock);
    if(updating){puts("OTA maintenance: movement disabled");return;}
    if(vision_command(line))return;
    if(!strcmp(line,"help")) {
        puts("\nTEST COMMANDS (press Enter):\n"
             "status              : motor/servo command state\n"
             "stop                : stop car and hold arm\n"
             "release             : pulses OFF; support arm before using\n"
             "car leftmotor 25    : left motor pair forward for 0.5 sec\n"
             "car rightmotor 25   : right motor pair forward for 0.5 sec\n"
             "car forward 25      : both forward for 0.5 sec\n"
             "car backward 25     : both backward for 0.5 sec\n"
             "car left 25         : turn left for 0.5 sec\n"
             "car right 25        : turn right for 0.5 sec\n"
             "servo base 90       : base on GPIO22\n"
             "servo shoulder 90   : shoulder on GPIO23\n"
             "servo elbow 90      : elbow on GPIO32\n"
             "servo gripper 90    : gripper on GPIO33\n"
             "Speed 1..90. Servo command angle 15..165.\n"
             "vision status/start/stop : calibrated red-object tracking and grasp attempt\n"
             "Vision requires physical calibration. PWM OFF is NOT power OFF.");
        return;
    }
    if(!strcmp(line,"release")) {
        xSemaphoreTake(lock,portMAX_DELAY);
        vision_cancel();direction=0;speed=0;hold_arm=true;
        for(int i=0;i<4;i++) {active[i]=false;targets[i]=positions[i];}
        xSemaphoreGive(lock);
        puts("Servo pulses OFF; support the arm because it may drop");return;
    }
    if(!strcmp(line,"status")) {print_status();return;}
    if(!strcmp(line,"stop")) {stop_motion();return;}
    char kind[16], name[20], number[16], extra; int value;
    if(sscanf(line,"%15s %19s %15s %c",kind,name,number,&extra)!=3) {
        puts("Unknown/incomplete command; type help"); return;
    }
    char *end; long parsed=strtol(number,&end,10);
    if(!number[0] || *end || parsed<0 || parsed>180) {puts("Invalid integer");return;}
    value=(int)parsed;
    if(!strcmp(kind,"car")) {
        const char *names[]={"stop","forward","backward","left","right","leftmotor","rightmotor"}; int dir=-1;
        for(int i=0;i<7;i++) if(!strcmp(names[i],name))dir=i;
        if(dir<0 || value<1 || value>90) {puts("Car: valid direction and speed 1..90 required");return;}
        xSemaphoreTake(lock,portMAX_DELAY);
        vision_cancel();
        bool arm_on=false;
        for(int i=0;i<4;i++) if(active[i]) arm_on=true;
        if(dir && arm_on) {xSemaphoreGive(lock);puts("Car refused: support arm and release servo pulses first. This does NOT disconnect servo power.");return;}
        direction=dir;speed=dir?value:0;deadline=esp_timer_get_time()+500000;
        xSemaphoreGive(lock);puts("Car test accepted: maximum 0.5 second");return;
    }
    if(!strcmp(kind,"servo")) {
        int joint=-1;
        for(int i=0;i<4;i++)if(!strcmp(name,joint_names[i]))joint=i;
        if(joint<0 || value<ROBOT_SERVO_MIN_ANGLE || value>ROBOT_SERVO_MAX_ANGLE) {
            puts("Servo: valid joint and angle 15..165 required");return;
        }
        xSemaphoreTake(lock,portMAX_DELAY);
        vision_cancel();direction=0;speed=0;hold_arm=false;
        for(int i=0;i<4;i++) active[i]=false;
        targets[joint]=value;active[joint]=true;
        xSemaphoreGive(lock);puts("Servo target accepted; actual angle is not measured");return;
    }
    puts("Unknown command; type help");
}
static void serial_worker(void *arg)
{
    (void)arg;
    char line[96];size_t used=0;bool overflow=false;
    puts("\nRobotGuard Vision + Motion v2 ready. Type help then Enter.\n");
    while(true) {
        int ch=getchar();
        if(ch==EOF) {clearerr(stdin);vTaskDelay(pdMS_TO_TICKS(20));continue;}
        if(ch=='\r'||ch=='\n') {
            if(overflow) puts("\nCommand too long, discarded");
            else if(used) {line[used]=0;putchar('\n');handle_line(line);}
            used=0;overflow=false;
        } else if(ch==8 || ch==127) {
            if(used) {--used;fputs("\b \b",stdout);}
        } else if(ch>=32 && ch<127) {
            if(used+1<sizeof(line)) {line[used++]=(char)ch;putchar(ch);}
            else overflow=true;
        }
        fflush(stdout);
    }
}
esp_err_t robot_control_start_console(void)
{
    if(xTaskCreate(serial_worker,"robot_console",4096,NULL,2,NULL)!=pdPASS)return ESP_ERR_NO_MEM;
    return ESP_OK;
}

bool robot_web_car(int dir,int percent)
{
    if(dir<0 || dir>4 || percent<0 || percent>90 || (dir && !percent))return false;
    xSemaphoreTake(lock,portMAX_DELAY);
    bool busy=maintenance;
    for(int i=0;i<4;i++)if(active[i])busy=true;
    if(busy && dir){xSemaphoreGive(lock);return false;}
    vision_cancel();direction=dir;speed=dir?percent:0;
    deadline=esp_timer_get_time()+500000;
    xSemaphoreGive(lock);return true;
}
bool robot_web_servo(int joint,int angle)
{
    if(joint<0 || joint>3 || angle<15 || angle>165)return false;
    xSemaphoreTake(lock,portMAX_DELAY);
    if(maintenance){xSemaphoreGive(lock);return false;}
    vision_cancel();hold_arm=false;
    for(int i=0;i<4;i++)active[i]=false;
    targets[joint]=angle;active[joint]=true;
    xSemaphoreGive(lock);return true;
}
void robot_web_stop(bool release)
{
    xSemaphoreTake(lock,portMAX_DELAY);vision_cancel();
    if(release)for(int i=0;i<4;i++)active[i]=false;
    xSemaphoreGive(lock);
}
size_t robot_web_status(char *out,size_t size)
{
    xSemaphoreTake(lock,portMAX_DELAY);
    int n=snprintf(out,size,"{\"direction\":%d,\"speed\":%d,\"updating\":%s,\"angles\":[%d,%d,%d,%d],\"targets\":[%d,%d,%d,%d],\"active\":[%s,%s,%s,%s],\"measured\":false,\"vision_calibrated\":%s,\"vision_state\":%d,\"patrol_state\":%d,\"patrol_last\":%d,\"patrol_expected\":%d,\"patrol_reason\":\"%s\"}",direction,speed,maintenance?"true":"false",positions[0],positions[1],positions[2],positions[3],targets[0],targets[1],targets[2],targets[3],active[0]?"true":"false",active[1]?"true":"false",active[2]?"true":"false",active[3]?"true":"false",vision_valid()?"true":"false",vision_state,patrol_state,patrol_last,patrol_expected,patrol_reason);
    xSemaphoreGive(lock);
    return n<0 || (size_t)n>=size?0:(size_t)n;
}
bool robot_update_active(void)
{
    xSemaphoreTake(lock,portMAX_DELAY);bool v=maintenance;xSemaphoreGive(lock);return v;
}
bool robot_update_begin(void)
{
    xSemaphoreTake(lock,portMAX_DELAY);
    bool busy=maintenance || direction || patrol_running();
    for(int i=0;i<4;i++)if(active[i])busy=true;
    if(busy){xSemaphoreGive(lock);return false;}
    maintenance=true;maintenance_ack=false;vision_cancel();xSemaphoreGive(lock);
    for(int i=0;i<10;i++){
        vTaskDelay(pdMS_TO_TICKS(20));
        xSemaphoreTake(lock,portMAX_DELAY);bool ack=maintenance_ack;xSemaphoreGive(lock);
        if(ack)return true;
    }
    robot_update_end();return false;
}
void robot_update_end(void)
{
    xSemaphoreTake(lock,portMAX_DELAY);maintenance=false;maintenance_ack=false;xSemaphoreGive(lock);
}
