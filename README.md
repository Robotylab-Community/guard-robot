# RobotGuard Web + OTA (`robotguard_web_ota` v3.1.0)

RobotGuard is an ESP32-P4 security patrol robot and camera platform featuring:
- **Live Camera & On-Device AI**: IMX219 MIPI-CSI camera streaming JPEG snapshots over Wi-Fi (via ESP32-C6 hosted coprocessor), YOLO11n object detection (`person` and 80 COCO classes), and Quirc QR-code scanning (`QR1`–`QR4`).
- **L298N Differential-Drive Car & Autonomous Patrol**: Manual web/serial driving and a 1-lap QR-waypoint patrol state machine (`QR1 → QR2 → QR3 → QR4 → QR1`).
- **4-DOF Robotic Arm**: Base, Shoulder, Elbow, and Gripper servo control over HTTP/serial with safety interlocks and an optional (disabled until calibrated) vision-guided red-object tracking/grasping state machine.
- **Flash Photo Archive & Web Dashboard**: Power-loss-safe dual-slot JPEG photo storage in flash (`photos` partition) and an embedded gzipped Web UI.
- **Authenticated Wi-Fi OTA Updates**: Signed/verified application updates to inactive `app0`/`app1` OTA slots with automatic rollback protection.

---

## Hardware Pinout Summary

Defined in `firmware/main/robot_config.h` and `firmware/main/imx219_wifi_snapshot_main.c` (ESP32-P4):

| Subsystem | Signal / Joint | GPIO | PWM / Bus Details |
| :--- | :--- | :--- | :--- |
| **L298N Motor Driver** | `IN1` (Left A) | `GPIO 2` | Digital Output |
| **L298N Motor Driver** | `IN2` (Left B) | `GPIO 3` | Digital Output |
| **L298N Motor Driver** | `IN3` (Right A) | `GPIO 4` | Digital Output |
| **L298N Motor Driver** | `IN4` (Right B) | `GPIO 5` | Digital Output |
| **L298N Motor Driver** | `ENA` (Left PWM) | `GPIO 20` | LEDC Timer 0, Ch 0, 1 kHz (10-bit) |
| **L298N Motor Driver** | `ENB` (Right PWM) | `GPIO 21` | LEDC Timer 0, Ch 1, 1 kHz (10-bit) |
| **Robotic Arm Servo 0** | `ROBOT_BASE` | `GPIO 22` | LEDC Timer 1, Ch 2, 50 Hz (14-bit, 1000–2000 µs, 15°–165°) |
| **Robotic Arm Servo 1** | `ROBOT_SHOULDER` | `GPIO 23` | LEDC Timer 1, Ch 3, 50 Hz (14-bit, 1000–2000 µs, 15°–165°) |
| **Robotic Arm Servo 2** | `ROBOT_ELBOW` | `GPIO 32` | LEDC Timer 1, Ch 4, 50 Hz (14-bit, 1000–2000 µs, 15°–165°) |
| **Robotic Arm Servo 3** | `ROBOT_GRIPPER` | `GPIO 33` | LEDC Timer 1, Ch 5, 50 Hz (14-bit, 1000–2000 µs, open=35°, closed=90°) |
| **IMX219 Camera** | `SCCB_SCL` / `SCCB_SDA` | `GPIO 8` / `GPIO 7` | MIPI-CSI + I2C Port 0 at 100 kHz |

---

## Quick Start (Build, Setup & Tests)

1. **Configure Wi-Fi Credentials (2.4 GHz)**
   ```sh
   python tools/setup_wifi.py
   ```
   Generates gitignored `firmware/components/imx_wifi/include/wifi_credentials.h`.

2. **Generate Robot Access Key**
   ```sh
   python tools/setup_access.py
   ```
   Generates gitignored `firmware/main/robot_access.h`. **Keep this key unchanged across future OTA updates** so existing browsers/clients remain authorized.

3. **Build Firmware (Windows / ESP-IDF)**
   ```cmd
   tools\BUILD_WINDOWS.cmd
   ```
   Or manually:
   ```sh
   cd firmware
   idf.py build
   cd ..
   python tools/check_release.py
   ```

4. **Run Host Unit & Frontend Tests**
   ```sh
   python tools/tests/run_host_tests.py
   ```
   Requires GCC (with AddressSanitizer/UBSan on Linux/macOS) and Node.js.

---

## Complete File-by-File Documentation (Every Code File's Job)

### 1. Firmware Main (`firmware/main/`)

| File | Job / Responsibility |
| :--- | :--- |
| `imx219_wifi_snapshot_main.c` | Application entry point (`app_main`). Initializes OTA rollback watch, motion control, Wi-Fi, MIPI-CSI/V4L2 camera capture (`capture_task`), hardware JPEG encoder, flash photo restore, HTTP server (`/camera`, `/snapshot.jpg`, `/share-photo`, `/shared-meta`, `/shared.jpg`, `/detections`, `/qr`, `/ai-status`), AI/QR FreeRTOS tasks (`ai_task`, `qr_task`), serial console, and final startup health check (`rg_ota_confirm_ready`). |
| `robot_config.h` | Hardware pinout constants for L298N (`ROBOT_IN1..IN4`, `ROBOT_ENA`, `ROBOT_ENB`) and 4 arm servos (`ROBOT_BASE`, `ROBOT_SHOULDER`, `ROBOT_ELBOW`, `ROBOT_GRIPPER`), plus servo pulse bounds (`1000–2000` µs), command angle limits (`15–165`), and gripper presets (`ROBOT_GRIP_OPEN=35`, `ROBOT_GRIP_CLOSED=90`). |
| `robot_control.h` | Public C interface for motion initialization, serial console, web car/servo/stop/status APIs, OTA maintenance lock (`robot_update_begin`/`end`/`active`), QR patrol (`robot_patrol_observe`/`start`), and vision tracking (`robot_vision_observe`). |
| `robot_control.c` | Single-owner 50 Hz FreeRTOS motion worker (`motion_worker` / `motion_tick`) that drives all L298N motor GPIOs/PWMs (`motor_outputs`), smoothly ramps 4 arm servo PWMs (1° per 20 ms tick), enforces car-vs-arm and OTA safety interlocks, runs the QR patrol state machine (`patrol_tick`), runs the vision tracking/grasp state machine (`vision_tick`), and handles serial console commands (`serial_worker`). |
| `web_control.h` | Declares `rg_web_register()`, `rg_ota_boot_watch()`, and `rg_ota_confirm_ready()`. |
| `web_control.c` | Implements constant-time `X-Robot-Key` authentication (`auth`), JSON command endpoint `POST /api/control` (stop, release, car, patrol, turn_test, servo), `GET /api/status`, authenticated `POST /api/update` OTA firmware validation/flashing/reboot, 120-second boot verification rollback timer, and gzipped static asset handler (`/*`). |
| `web_assets.h` | Declares `rg_asset_t` and `rg_asset_find()` used to serve web files compiled into firmware (`web_assets.c` generated at build time by `tools/embed_web.py`). |
| `ai_engine.h` | C-compatible interface to the C++ AI and QR engine (`rg_ai_init`, `rg_ai_process_objects_rgb565`, `rg_ai_process_qr_rgb565`, JSON serializers). |
| `ai_engine.cpp` | Runs on-device YOLO11n (`COCODetect::YOLO11N_320_S8_V3`) for 80-class object detection (returns `true` if `person` >= 0.50 confidence), runs `quirc` grayscale QR decoding (`QR1`–`QR4` matching + 5-second UI hold), and formats thread-safe JSON for `/detections`, `/qr`, and `/ai-status`. |
| `vision_config.h` | Physical calibration parameters for vision-guided arm tracking/grasping (`RG_VISION_CALIBRATED`, goal coordinates/area, axis signs, joint limits, home pose, optional search). Intentionally invalid/disabled (`0`) until physically calibrated. |
| `vision_target.h` | Declares `rg_visual_target_t` and `rg_find_red()`. |
| `vision_target.c` | Downsamples RGB565 frames to a 40×40 grid, segments red pixels, runs BFS connected-component labeling, and returns the centroid (`0..1000`) and area of the largest valid red blob while rejecting noise and full-frame occlusion. |
| `photo_store.h` | Declares flash photo storage init/read/write APIs. |
| `photo_store.c` | Dual-slot (2 × 1 MiB) power-loss-safe JPEG storage in the `photos` flash partition (`0x810000`). Validates the exact 16 MiB OTA partition layout, writes JPEG data before committing the CRC32-protected header sector, and alternates slots (`0`/`1`) on every save. |
| `auto_photo_policy.h` | Inline cooldown helper (`rg_auto_photo_due`) enforcing a 10-second (`RG_AUTO_PHOTO_INTERVAL_US`) interval between automatic person-detection flash saves. |
| `robot_access.h.example` | Example template showing the `ROBOT_ACCESS_KEY` macro format generated by `tools/setup_access.py`. |
| `CMakeLists.txt` | Main ESP-IDF component build script: verifies `robot_access.h` exists, runs `tools/embed_web.py` to generate `web_assets.c`, registers sources/dependencies, and validates the IMX219 ISP tuning JSON path. |
| `idf_component.yml` | ESP-IDF Component Manager manifest pinning `esp_video`, `esp_cam_sensor_imx`, `coco_detect`, `quirc`, and `esp-dl`. |

### 2. Wi-Fi Component (`firmware/components/imx_wifi/`)

| File | Job / Responsibility |
| :--- | :--- |
| `include/imx_wifi.h` | Public API (`imx_wifi_connect`, `imx_wifi_have_credentials`) abstracting ESP32-P4 → ESP32-C6 SDIO hosted Wi-Fi station setup. |
| `imx_wifi.c` | Initializes NVS, `esp_netif`, event loop, and Wi-Fi STA; connects with up to 5 retries; logs diagnostic disconnect hints (e.g., 2.4 GHz vs 5 GHz, auth fail); disables Wi-Fi power-save (`WIFI_PS_NONE`) for low-latency image streaming. |
| `include/wifi_credentials.h.example` | Template for `wifi_credentials.h` (`WIFI_STA_SSID`, `WIFI_STA_PASSWORD`). |
| `CMakeLists.txt` | Registers the `imx_wifi` component and adds `OBJECT_DEPENDS` on `wifi_credentials.h` when present. |
| `idf_component.yml` | Component dependency manifest (`idf >= 5.4`, `espressif/esp_wifi_remote`). |

### 3. Firmware Project Configuration (`firmware/`)

| File | Job / Responsibility |
| :--- | :--- |
| `firmware/CMakeLists.txt` | Top-level ESP-IDF project configuration (`project(robotguard_web_ota)`, `PROJECT_VER "3.1.0"`), sets `ESP_IPA_JSON_CONFIG_FILE_PATH` for IMX219 auto-exposure/AWB, and applies the ESP-IDF `< 5.4.4` `ISP_AWB_WINDOW` ABI fix. |
| `firmware/partitions.csv` | 16 MiB flash partition table: `nvs`, `phy_init`, `app0` (8M `ota_0`), `photos` (2M data at `0x810000`), `otadata` (8K), and `app1` (5.875M `ota_1`). |
| `firmware/sdkconfig.defaults` | Default Kconfig settings (ESP32-P4 target, PSRAM, camera/ISP, rollback support, HTTP/OTA options). |
| `firmware/sdkconfig` | Generated ESP-IDF build configuration (gitignored). |
| `firmware/dependencies.lock` | Exact locked versions of managed ESP-IDF components. |

### 4. Web UI (`web/`)

| File | Job / Responsibility |
| :--- | :--- |
| `index.html` | Primary RobotGuard dashboard: connection/access-key/OTA panel, live status cards, 4-corner QR patrol map, Arabic patrol calibration & start controls, latest alert card, system status, live camera feed with detection `<canvas>`, manual car D-pad, embedded robotic arm panel, alerts archive grid, activity log table, and image modals. (Includes inline CSS.) |
| `style.css` | Shared stylesheet used by `arm.html`, `alerts.html`, and `activity.html` for sidebar layout, cards, tables, modals, and responsive mobile views. |
| `robot-client.js` | Shared frontend API client (`window.RG`). Stores `robotKey` in `sessionStorage`, serializes `POST /api/control` commands via a promise queue, manages hold-to-drive car loops with `blur`/`visibilitychange`/`pagehide` emergency stops, handles Release/Stop buttons, and uploads `.bin` files to `POST /api/update`. |
| `script.js` | Dashboard controller for `index.html`. Polls `/snapshot.jpg`, `/ai-status`, `/detections`, `/qr`, and `/api/status`; renders bounding boxes; updates the live QR map; validates and sends patrol/turn-test commands; creates person alerts, saves them to `localStorage` and IndexedDB, and populates the activity log. |
| `arm.html` | Standalone Robotic Arm Control page with connection/OTA panel, Base/Shoulder/Elbow sliders, Gripper Open/Close buttons, disabled Quick Presets, and interactive SVG arm preview. |
| `arm.js` | Controller for the arm UI (used by both `index.html` and `arm.html`). Restricts sliders to `15°–165°`, updates the SVG arm transforms, sends `servo` commands on slider `change` (never on load/connect), and wires the Gripper Open button (`joint: 3, angle: 95`). |
| `alerts.html` | Standalone Alerts Archive page displaying saved alert cards and a detail modal. |
| `alert-storage.js` | IndexedDB wrapper (`robotGuardArchive` / `alerts` store) providing `saveAlert()` and `getAllAlerts()`. |
| `alerts.js` | Loads saved alerts from `robotGuardArchive` and renders cards and detail modals on `alerts.html` and `index.html`. |
| `activity.html` | Standalone Activity Log page displaying patrol and alert history in a table. |
| `activity.js` | Reads `robotGuardLogEntries` from `localStorage` and appends rows into `activity.html`. |
| `camera_page.html` | Standalone dark-theme camera/AI/QR viewer with flash photo save/view modal (duplicates the fallback HTML embedded in `imx219_wifi_snapshot_main.c` for `/camera`). |

### 5. Build & Setup Tools (`tools/`)

| File | Job / Responsibility |
| :--- | :--- |
| `embed_web.py` | Build-time script invoked by `firmware/main/CMakeLists.txt` to gzip-compress all `.html`, `.js`, and `.css` files in `web/` into `web_assets.c`. |
| `setup_wifi.py` | Interactive CLI prompt that validates SSID/password lengths and writes escaped C strings to `firmware/components/imx_wifi/include/wifi_credentials.h`. |
| `setup_access.py` | Generates a random 24-byte hex `ROBOT_ACCESS_KEY` into `firmware/main/robot_access.h` if missing (preserves existing keys). |
| `check_release.py` | Post-build validator checking `firmware/build/robotguard_web_ota.bin` size (`288` to `0x5e0000` bytes), ESP image magic (`0xe9`), `esp_app_desc` magic (`0xabcd5432`), and project name (`robotguard_web_ota`). |
| `BUILD_WINDOWS.cmd` | Windows batch helper running `setup_access.py`, `idf.py --no-ccache build`, and `check_release.py`. |

### 6. Tests & Host Stubs (`tools/tests/`)

| File | Job / Responsibility |
| :--- | :--- |
| `run_host_tests.py` | Host test runner compiling and executing all 7 C test suites with GCC, checking JS syntax (`node --check`), running `test_web_client.js`, and verifying `embed_web.py` output compiles. |
| `test_motion.c` | Tests `robot_control.c` motor directions, 500 ms car timeout, servo ramping/holding/releasing, car-vs-arm interlock, and invalid command rejection. |
| `test_patrol.c` | Tests `robot_control.c` 1-lap QR patrol state machine: initial right turn, ordered `QR1→QR2→QR3→QR4→QR1`, duplicate/stale frames, wrong-QR fault, leg timeout, turn test, and arm/OTA interlocks. |
| `test_vision_control.c` | Tests `robot_control.c` vision tracking state machine (`V_HOME`, `V_TRACK`, `V_CLOSE`, `V_LIFT`, `V_DONE`) with synthetic calibrated config and person/stale/lost-target faults. |
| `test_vision_target.c` | Tests `vision_target.c` red-blob segmentation, centroid/area calculation, largest-component selection, and noise/occlusion rejection. |
| `test_photo.c` | Tests `photo_store.c` across empty state, save/replace, simulated reboot, 38 interrupted-flash/error cases, 100 writes, and invalid partition layouts. |
| `test_auto_policy.c` | Tests `auto_photo_policy.h` 10-second person-detection cooldown boundaries. |
| `test_ota.c` | Tests `web_control.c` OTA endpoint auth, startup confirmation, partition/size/chip/project validation, error aborts, boot watchdog, and reboot timer using mocks. |
| `test_web_client.js` | Node VM test verifying `robot-client.js` + `arm.js` issue no commands on load/connect, send only the changed servo, block commands during OTA, and queue `stop` after movement. |
| `tools/tests/motion_stubs/`, `tools/tests/ota_stubs/`, `tools/tests/stubs/` | Minimal mock headers (`esp_*.h`, `freertos/*.h`, `driver/*.h`, `cJSON.h`, `mock.h`, `robot_access.h`) allowing firmware C files to compile and run on a host PC. |

### 7. Hardware & Documentation (`hardware/`, `docs/`)

| File / Folder | Job / Responsibility |
| :--- | :--- |
| `hardware/README.md`, `hardware/BOM.md`, `hardware/pinout.md` | Hardware folder overview, Bill of Materials, and GPIO pinout table (note: currently out of sync with ESP32-P4 / `robot_config.h`). |
| `hardware/cad/`, `hardware/schematics/` | Placeholder directories (`.gitkeep`) for 3D CAD models and PCB/wiring schematics. |
| `docs/README_AR.md` | Arabic setup, build, flashing, and operation guide. |
| `docs/PATROL_AR.md` | Arabic guide for QR-based autonomous patrol setup and turn calibration. |
| `docs/MIGRATION_AR.md` | Arabic guide for migrating flash partitions to the OTA layout over USB. |
| `docs/VISION_CALIBRATION.md` | Step-by-step physical calibration procedure required before enabling `RG_VISION_CALIBRATED`. |
| `docs/TEST_RESULTS.md` | Record of host test validation results and unverified hardware items for v3.0.0 and v3.1.0. |
| `docs/CHANGES.md` | Changelog comparing v3.1.0 and v3.0.0 against earlier baselines. |
| `docs/CAMERA_ORIGINAL_README.md` | Original upstream IMX219 Wi-Fi snapshot example documentation. |

---

## Team Git Ownership Lists (Who Owns What for Pushing Code)

To avoid merge conflicts when teammates push changes, files are grouped by subsystem below. **Files marked `[SHARED]` are edited by multiple sub-teams — always `git pull --rebase` and coordinate before pushing.**

### 1. Robotic Arm Code
- `firmware/main/robot_config.h` `[SHARED with L298N]` — Servo pins (`ROBOT_BASE`, `ROBOT_SHOULDER`, `ROBOT_ELBOW`, `ROBOT_GRIPPER`), pulse span, angle limits, gripper open/closed angles.
- `firmware/main/robot_control.h` `[SHARED with L298N]` — `robot_web_servo()`, `robot_web_stop()`, `robot_vision_observe()`.
- `firmware/main/robot_control.c` `[SHARED with L298N]` — Servo PWM ramping (`motion_tick`), `servo` serial command, `release` command, and vision-guided arm tracking (`vision_tick`, `vision_command`).
- `firmware/main/vision_config.h` — Mechanical limits, home/lift/gripper calibration, and axis signs for the arm.
- `firmware/main/vision_target.h` & `firmware/main/vision_target.c` — Red-target centroid detector for eye-in-hand arm tracking.
- `firmware/main/web_control.c` `[SHARED with L298N & UI/OTA]` — `servo` and `release` JSON handling inside `/api/control`.
- `web/arm.html` & `web/arm.js` `[SHARED with UI]` — Standalone Arm Control page and slider/gripper/SVG preview logic.
- `tools/tests/test_vision_control.c`, `tools/tests/test_vision_target.c`, `tools/tests/test_motion.c` `[SHARED]` — Arm and vision unit tests.

### 2. L298N (Motor Driver / Car & Patrol) Code
- `firmware/main/robot_config.h` `[SHARED with Arm]` — L298N pins (`ROBOT_IN1..IN4`, `ROBOT_ENA`, `ROBOT_ENB`).
- `firmware/main/robot_control.h` `[SHARED with Arm]` — `robot_web_car()`, `robot_patrol_observe()`, `robot_patrol_start()`.
- `firmware/main/robot_control.c` `[SHARED with Arm]` — `motor_outputs()`, `car` serial commands, 500 ms watchdog, and QR patrol state machine (`patrol_tick`, `robot_patrol_start`).
- `firmware/main/web_control.c` `[SHARED with Arm & UI/OTA]` — `car`, `patrol`, and `turn_test` JSON handling inside `/api/control`.
- `web/script.js` `[SHARED with UI]` — Patrol calibration inputs, `patrol`/`turn_test` commands, and live patrol status polling.
- `tools/tests/test_patrol.c`, `tools/tests/test_motion.c` `[SHARED]` — Car drive and QR patrol tests.

### 3. UI (Web Frontend) Code
- `web/index.html` `[SHARED with Arm & L298N UI sections]` — Main dashboard HTML & inline CSS.
- `web/style.css` — Shared CSS for subpages (`arm.html`, `alerts.html`, `activity.html`).
- `web/robot-client.js` `[SHARED with Arm & L298N]` — Auth, `/api/control` queue, drive hold loop, and OTA upload client.
- `web/script.js` `[SHARED with L298N]` — Dashboard polling, bounding-box overlay, patrol UI, alerts, and logs.
- `web/arm.html` & `web/arm.js` `[SHARED with Arm]` — Arm control UI page and script.
- `web/alerts.html`, `web/alerts.js`, `web/alert-storage.js` — Alerts Archive page and IndexedDB storage.
- `web/activity.html` & `web/activity.js` — Activity Log page and `localStorage` table renderer.
- `web/camera_page.html` — Standalone camera viewer HTML.
- `tools/embed_web.py` — Packages `web/` files into firmware C assets.
- `tools/tests/test_web_client.js` — Frontend client behavior test.

### 4. Others (Camera, AI/QR, Photo Storage, Wi-Fi, OTA/Build, Hardware, Docs)
- **Camera & App Entry**: `firmware/main/imx219_wifi_snapshot_main.c`
- **AI / Object Detection & QR Decoding**: `firmware/main/ai_engine.h`, `firmware/main/ai_engine.cpp`, `firmware/main/auto_photo_policy.h`
- **Flash Photo Storage**: `firmware/main/photo_store.h`, `firmware/main/photo_store.c`
- **OTA / HTTP Server / Auth**: `firmware/main/web_control.h`, `firmware/main/web_control.c`, `firmware/main/web_assets.h`, `firmware/main/robot_access.h.example`
- **Wi-Fi (ESP32-C6 Hosted)**: `firmware/components/imx_wifi/*`
- **ESP-IDF Build & Partitions**: `firmware/CMakeLists.txt`, `firmware/main/CMakeLists.txt`, `firmware/main/idf_component.yml`, `firmware/partitions.csv`, `firmware/sdkconfig.defaults`, `firmware/dependencies.lock`, `.gitignore`
- **CLI Tools & Scripts**: `tools/setup_wifi.py`, `tools/setup_access.py`, `tools/check_release.py`, `tools/BUILD_WINDOWS.cmd`
- **Test Runner, Photo/OTA/Policy Tests & Stubs**: `tools/tests/run_host_tests.py`, `tools/tests/test_photo.c`, `tools/tests/test_ota.c`, `tools/tests/test_auto_policy.c`, `tools/tests/motion_stubs/*`, `tools/tests/ota_stubs/*`, `tools/tests/stubs/*`
- **Hardware & Docs**: `hardware/*`, `docs/*`, `README.md`, `LICENSE`
