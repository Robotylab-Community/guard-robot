#pragma once
/* P4 only. Motor PWM: timer 0/channels 0,1. Servo PWM: timer 1/channels 2..5. */
#define ROBOT_IN1 2
#define ROBOT_IN2 3
#define ROBOT_IN3 4
#define ROBOT_IN4 5
#define ROBOT_ENA 20
#define ROBOT_ENB 21
#define ROBOT_BASE 22
#define ROBOT_SHOULDER 23
#define ROBOT_ELBOW 32
#define ROBOT_GRIPPER 33
/* Conservative starting pulse span; calibrate with the actual linkage unloaded.
 * These are command angles, not measured mechanical angles. */
#define ROBOT_SERVO_MIN_US 1000
#define ROBOT_SERVO_MAX_US 2000
#define ROBOT_SERVO_MIN_ANGLE 15
#define ROBOT_SERVO_MAX_ANGLE 165
#define ROBOT_GRIP_OPEN 35
#define ROBOT_GRIP_CLOSED 90
