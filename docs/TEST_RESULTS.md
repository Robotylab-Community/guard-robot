# Version 3.1.0 validation

Host tests PASS: patrol sequence, initial right turn, duplicate/stale QR samples, wrong marker, final QR1 stop, leg timeout, camera timeout, stop/servo/OTA interlocks, bounded calibration turn and no arm PWM during patrol.
Existing motion, photo fault injection/reboot simulation, automatic photo policy, vision, OTA mock and web client tests also PASS. JS syntax and generated web asset host compilation PASS.
ESP-IDF target build, OTA upload, hardware patrol, 90-degree turn calibration, camera/YOLO/QR on hardware: NOT PERFORMED for 3.1.0.
User-reported build/flash success earlier refers to 3.0.0 only.

## Previous baseline validation

# Validation performed on 2026-11-08

PASS — host tests executed for this package with GCC C11, warnings as errors, AddressSanitizer and UndefinedBehaviorSanitizer. LeakSanitizer was disabled because this execution environment does not support its process inspection. Legacy misleading-indentation warnings are suppressed. OTA mocks use section garbage collection, so unused HTTP control/status and cJSON paths are not linked or tested by that test.

- Motion: zero output at initialization, direction/PWM outputs, 500 ms expiry, bad inputs, single selected servo, ramp/hold/release, car/servo interlock, 90% duty, web limits, maintenance acknowledgement, rejection of movement while updating.
- Photo storage: empty storage, save, replacement, reboot simulation, 38 interrupted/error cases, 100 saves, invalid lengths and missing partitions. Unexpected layout, application overlap and high addresses rejected before flash I/O.
- Person photo policy: first detection, cooldown, exact time boundary, absence and reappearance.
- Red region detection: RGB565 segmentation, centroid, largest component, empty/green/oversized/occlusion cases.
- Visual controller: synthetic calibrated home/track/grasp/lift, no repeated run, stale/lost target and person stop conditions. Production calibration is disabled. This does not establish real grasping capability.
- OTA handler with host mocks: authentication, idle gate, incomplete startup, size/layout/chip/project rejection, partial receive, failed begin/write/end/boot commit, successful transfer, boot verification timer and confirmation. These mocks do not emulate real flash, power failure, bootloader rollback, image signatures or FreeRTOS concurrency.
- Frontend Node VM test: no motion on page load or Connect, selected servo command, command refusal during update, Stop queued after outstanding movement.
- JavaScript syntax for all bundled scripts; generation and host compilation of compressed web assets.
- Static release checks: partition alignment/non-overlap/end within 16 MiB; unchanged photo address/size; no real credentials/access key/build output in package. Test keys under tests/ota_stubs are deliberately fake and are not compiled into firmware.

Reproduce host tests on a system with Python 3, GCC and Node.js

```sh
python3 tests/run_host_tests.py
```

NOT PERFORMED

- ESP-IDF configure, target compilation or linking. ESP-IDF, target compiler and CMake are unavailable here. Host mocks are not a substitute.
- Actual firmware size or bootloader fit. `python tools/check_release.py` must pass after the Windows target build. It checks the application size/project, not target compilation or hardware operation.
- USB flashing or physical OTA, real rollback, reboot/power-cycle photo persistence, network loss timing, camera/YOLO/QR concurrent with web motion or flash operations.
- Browser visual rendering on a real phone, physical motion, gripper calibration or autonomous grasping.

No compiled application binary is included. Follow README_AR.md and record actual board results before accepting this as a finished hardware release.
