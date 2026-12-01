# 3.1.0 changes

- main/robot_control.c and .h: one-lap QR state machine on existing motor worker, initial QR1 right turn, ordered markers, duplicate rejection, fresh frame watchdog, segment timeout, single turn calibration test, stop/manual/OTA interlocks, status fields. Arm untouched by patrol.
- main/ai_engine.cpp and .h: return exact current-frame QR1..QR4 match instead of reading cached web result. Existing detection/display behavior retained.
- main/imx219_wifi_snapshot_main.c: forward decoded marker and original frame capture timestamp to patrol controller.
- main/web_control.c: authenticated patrol/turn_test commands and larger status buffers.
- web/index.html and arm.html: connection panel placed inside main content to fix sidebar overlap. Dashboard patrol calibration inputs.
- web/script.js: start one lap, calibrate right turn, poll real state, exact QR match and last-observed location display. No simulated navigation.
- CMakeLists.txt: firmware version 3.1.0, same project identity for OTA.
- tests/test_patrol.c and tests/run_host_tests.py: host regression coverage.
- PATROL_AR.md, README_AR.md, TEST_RESULTS.md, CHANGES.md: build, OTA, calibration, limitations and validation.
- Partitions, flash offsets, photo format, Wi-Fi component, GPIO mapping, camera initialization and YOLO settings unchanged.

## Previous changes

# Changes relative to RobotGuard_Vision_Motion and the supplied frontend

| File | Change |
|---|---|
| CMakeLists.txt | Application identity robotguard_web_ota, version 3.0.0 |
| sdkconfig, sdkconfig.defaults | Enable bootloader application rollback |
| partitions.csv | Convert original app slot to ota_0, add otadata and ota_1 after unchanged photos partition |
| main/CMakeLists.txt | Add web/OTA source, app_update and json dependencies, generate compressed frontend assets during configure outside early dependency expansion |
| main/web_control.c, .h | Authenticated HTTP control/status/update routes, inactive-slot update, image identity/size validation, startup confirmation and restart timer |
| main/web_assets.h | Interface for embedded static assets |
| main/robot_control.c, .h | Web API, 90% PWM maximum, maintenance gate with worker acknowledgement, preserve motor/arm interlock |
| main/imx219_wifi_snapshot_main.c | Keep camera routes at /camera and original endpoints, serve frontend at /, register APIs, startup health handling, pause new inference/save cycles during OTA |
| main/photo_store.c | Validate new app0/app1/otadata layout; preserve image format and photos address |
| web/ | Include user's existing HTML/CSS/JS frontend, without original Arduino/reference/PDF extras |
| web/index.html, web/arm.html | Connection/key/update panel, local robot address, speed capped at 90 |
| web/robot-client.js | Same-origin commands, held-direction refresh, Stop ordering, key entry and firmware upload |
| web/arm.js | Deliberate single-servo changes, no movement at page load/reconnect, no uncalibrated close/preset commands |
| web/script.js | Live local camera/AI/QR endpoints, real direction events, disable simulated autonomous patrol/QR navigation |
| web/alert-storage.js | Replace browser archive with latest snapshot in one transaction |
| setup_access.py, main/robot_access.h.example | Generate per-user control/update key once, preserve it for later updates |
| tools/embed_web.py | Embed HTML/CSS/JS as gzip arrays, exact path whitelist |
| tools/check_release.py, BUILD_WINDOWS.cmd | Build helper and application size/identity check |
| tests/ | Extend motion/photo layout tests; add OTA mocks, frontend tests and host test runner |
| README_AR.md, MIGRATION_AR.md, TEST_RESULTS.md, CHANGES.md | Installation, operation, partition migration, test evidence and limits |
| .gitignore | Exclude local credentials, access key, build and downloaded dependencies |

Camera initialization, Wi-Fi implementation, AI inference source, QR reader source, driver mappings and calibration defaults were retained. Managed component versions remain pinned by the existing manifest and lockfile. Initial build still needs Internet to download dependencies. No C6 firmware is supplied or flashed.

The raw photo implementation still uses two fixed slots for crash-tolerant replacement, exposing only the latest valid image. Browser archive replacement is separate from that flash storage.
