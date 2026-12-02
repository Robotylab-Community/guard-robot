#pragma once
/* Set to 1 ONLY after physical calibration. Placeholder numbers below are
 * deliberately invalid: no autonomous actuator output is allowed with them. */
#define RG_VISION_CALIBRATED 0
/* Coordinates and area on the 320x320 center-cropped AI image, normalized 0..1000.
 * Record them with the selected object inside the open gripper. */
#define RG_VISION_GOAL_X (-1)
#define RG_VISION_GOAL_Y (-1)
#define RG_VISION_GOAL_AREA (-1)
/* +1 if increasing base/shoulder angle moves the target right/down in image;
 * -1 for opposite. APPROACH_SIGN: +1 if increasing elbow increases target size. */
#define RG_VISION_BASE_SIGN 0
#define RG_VISION_SHOULDER_SIGN 0
#define RG_VISION_APPROACH_SIGN 0
/* Calibrated, collision-free mechanical ranges, NOT the servo's nominal range. */
#define RG_VISION_MIN_ANGLES {0,0,0,0}
#define RG_VISION_MAX_ANGLES {0,0,0,0}
#define RG_VISION_HOME_ANGLES {0,0,0,0}
#define RG_VISION_GRIP_OPEN 0
#define RG_VISION_GRIP_CLOSE 0
#define RG_VISION_LIFT_ANGLE 105
/* Optional supervised forward search, no obstacle sensor. Disabled by default.
 * Each pulse is 200ms at 25%; max 10 pulses, then stops until explicit restart. */
#define RG_VISION_ALLOW_SEARCH 0
// Module: Hardware Integration & Vision System | Author: Alesar Alkateb
اليسار c++ و c
