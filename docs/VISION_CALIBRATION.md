# Required physical calibration

The autonomous algorithm is implemented, but production config is intentionally invalid and RG_VISION_CALIBRATED=0. Do not simply toggle this flag. Synthetic values in tests are not values for the user's robot.
No motion is triggered by detection until an explicit vision start, and start is refused until configuration validates.

The camera is mounted above the gripper. Detection uses the center-square-cropped 320x320 AI frame, not the full 640x480 browser image. vision status reports normalized x/y and occupied red area in that cropped frame (0..1000). Image coordinates and red area are not physical distance.

1. Resolve the gripper mechanical closure and combined power supply first. A stalled gripper is not calibrated closed. The automatic controller changes one joint angle at a time but keeps the other joints' PWM holding torque. It cannot power-switch servos. This differs from single-servo manual tests.
2. Choose one light red object of fixed size; it must be visible inside the open jaws. Keep other red objects, including robot parts, out of the crop or change the detection mask/thresholds for the observed image. No object-class verification or multi-target identity tracking is provided.
3. Measure collision-free angular limits for base, shoulder, elbow and gripper using small manual commands with the mechanism supported. Enter MIN_ANGLES and MAX_ANGLES, and HOME_ANGLES for a visible, reachable search pose. These are command angles, not measured physical angles. Releasing joints may invalidate their tracked position.
4. Set GRIP_OPEN and GRIP_CLOSE only from successful unloaded linkage operation, without driving against an end stop. HOME_ANGLES[3] must equal GRIP_OPEN. Set LIFT_ANGLE within the measured shoulder limits.
5. With the object at the physical grasp point inside the open jaws, read vision status and record stable x, y and area as GOAL_X, GOAL_Y and GOAL_AREA. If the object is invisible or out of focus there, this strategy needs a camera mounting change or another ranging method. Do not invent a goal from the outside photo.
6. At a supported pose with the target visible, increment base a small angle. BASE_SIGN is +1 if the target shifts right in the image, -1 if left. Increment shoulder similarly; SHOULDER_SIGN is +1 if the image target moves down, -1 if up. APPROACH_SIGN is +1 if increasing elbow angle enlarges the target area, -1 if it reduces it. Return to the starting pose between observations. If responses change direction or approach causes collisions, restrict the workspace or replace this local controller with calibrated kinematics.
7. Edit main/vision_config.h with those measured values, set RG_VISION_CALIBRATED=1, rebuild and flash. Keep ALLOW_SEARCH=0 initially. Then vision start runs stationary arm alignment. It may converge only in a local neighborhood of the calibrated pose; a moving eye-in-hand camera does not make arbitrary 3D grasping possible from a single image.
8. Optional ALLOW_SEARCH=1 permits at most ten 200ms forward pulses at PWM25 while no target exists and tracking has not started. This is a bounded supervised search only, without obstacle sensing. The real supply must be capable of holding the arm while driving. A person detection stops motion but is not a certified protective sensor.

Commands:
- vision status: data/state; states OFF=0, HOME=1, TRACK=2, CLOSE=3, LIFT=4, DONE=5, FAULT=6.
- vision start: explicit single operation, only from OFF with valid calibration and fresh vision result.
- vision stop or stop: cancel and hold; no automatic restart.
- release: cancel and remove all PWM, support the mechanism first.
- Any valid manual car/servo command cancels the visual operation; car is still refused if servo PWM remains active.

A 60..120-degree range, 90-degree home or any other values in tests are simulations only. Do not copy them into the physical configuration.
