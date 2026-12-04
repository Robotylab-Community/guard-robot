<div align="center">

<img src="docs/assets/guard-robot-banner.svg" alt="Guard Robot Banner" width="100%" />

<br />

**An Autonomous 4WD Surveillance & Obstacle-Clearing Robot Powered by Dual-ESP32 & Edge AI**

[![ESP32-P4](https://img.shields.io/badge/MCU-ESP32--P4-E7352C?style=for-the-badge&logo=espressif&logoColor=white)]()
[![ESP32-C6](https://img.shields.io/badge/Wi--Fi-ESP32--C6-E7352C?style=for-the-badge&logo=espressif&logoColor=white)]()
[![YOLO](https://img.shields.io/badge/Vision-YOLO%20%2B%20QR-00FFFF?style=for-the-badge&logo=opencv&logoColor=black)]()
[![Web UI](https://img.shields.io/badge/Control-Web%20UI%20%2B%20OTA-1E90FF?style=for-the-badge&logo=html5&logoColor=white)]()
[![License](https://img.shields.io/badge/License-Apache%202.0-blue?style=for-the-badge)](LICENSE)

<!-- Optional: Replace with a real photo or GIF of your Guard Robot in action -->
<!-- ![Guard Robot Demo](docs/assets/guard_robot_demo.jpg) -->

</div>

---

## 📖 Overview

**Guard Robot ** is an intelligent 4WD mobile robot engineered for automated area patrol, real-time field surveillance, and physical obstacle intervention.

By combining **QR Code waypoint navigation** with **real-time YOLO object detection**, the robot patrols designated zones, identifies obstacles or anomalies, and utilizes an onboard **3D-printed robotic arm** to physically clear its path. All telemetry, live video feeds, and manual overrides are accessible remotely through a lightweight **Web Control UI**.

---
## 🚧 Project Status

This project is **under active development** as part of the
**RobotyLAB Community – Cohort 2**. Some features are still being built and tested.

## 🐞 Found a Bug or Have an Idea?

If you run into any issues or have suggestions, please open an
[Issue](https://github.com/Robotylab-Community/guard-robot/issues).
We'd love your feedback!
## ✨ Key Features

* **Dual-Chip Architecture:** Offloads heavy AI vision and motor/servo control to the **ESP32-P4**, while dedicating the **ESP32-C6** to stable Wi-Fi networking and web serving.
* **Smart Navigation:** Follows predefined patrol routes using **QR Code** recognition.
* **Edge AI Vision:** Runs **YOLO** object detection on live camera frames to detect obstacles and trigger automated alerts.
* **Physical Intervention:** Equipped with a **3D-printed 4-DOF Robotic Arm** to grab and remove obstacles blocking the patrol route.
* **Remote Web Dashboard:** Real-time camera streaming, manual 4WD driving (L298N), direct robotic arm control, activity logs, and **OTA (Over-The-Air)** firmware updates.

---

## 🧠 System Architecture

```mermaid
graph LR
    UI[🌐 Web Control UI] <-->|Wi-Fi / HTTP| C6[📡 ESP32-C6<br/>Network & Web]
    C6 <-->|High-Speed Link| P4[🧠 ESP32-P4<br/>Main Controller & AI]
    
    CAM[📷 Camera Module] -->|Video Feed| P4
    P4 -->|YOLO & QR Analysis| P4
    
    P4 -->|PWM Signals| L298N[⚙️ L298N Driver<br/>4WD Motors]
    P4 -->|Servo Control| ARM[🦾 3D-Printed<br/>Robotic Arm]
```

---

## 📂 Repository Structure

The project is organized into five clean, modular directories:

| Directory | Description |
| :--- | :--- |
| **`firmware/`** | Core ESP-IDF C/C++ firmware (`main/`, `components/imx_wifi/`, and build configs). |
| **`web/`** | Frontend Web Control UI (`index.html`, `arm.html`, `alerts.html`, `activity.html`, `camera_page.html`, CSS, and JS clients). |
| **`hardware/`** | Hardware documentation (`BOM.md`, `pinout.md`), wiring schematics, and 3D-printed arm CAD files. |
| **`tools/`** | Python automation scripts (`embed_web.py`, `setup_wifi.py`, `setup_access.py`, `check_release.py`), Windows build script, and host unit `tests/`. |
| **`docs/`** | Technical documentation, patrol guides, vision calibration notes, test results, and visual assets. |

---

## 🛠️ Tech Stack

* **Hardware:** ESP32-P4, ESP32-C6, 4WD Robot Chassis, L298N Motor Driver, 3D-Printed Robotic Arm, Servo Motors, Camera Module.
* **Languages:** C, C++, Python, HTML5, CSS3, JavaScript.
* **Frameworks & Tools:** ESP-IDF, Arduino IDE, Visual Studio Code, YOLO (Edge AI).

---

## 🚀 Quick Start

### 1. Configure Credentials
Before building, create your local credential files from the provided templates (these are git-ignored for security):
* Copy `firmware/components/imx_wifi/include/wifi_credentials.h.example` → `wifi_credentials.h` and add your Wi-Fi SSID/Password.
* Copy `firmware/main/robot_access.h.example` → `robot_access.h` and set your Web UI access credentials.
*(Alternatively, run `python tools/setup_wifi.py` and `python tools/setup_access.py`).*

### 2. Build & Flash
Navigate to the `firmware/` directory and build using ESP-IDF:

```bash
cd firmware
idf.py set-target esp32p4
idf.py build flash monitor
```

### 3. Access the Web UI
Once connected to Wi-Fi, check the serial monitor for the robot's IP address and open it in your browser to view the live camera stream, drive the robot, and control the robotic arm.

---

## 👥 Team & Roles

| Member | Role & Responsibilities | LinkedIn |
| :--- | :--- | :---: |
| **Oubai Ajlouni** | Initial Concept Design & Robotic Arm Programming | [![LinkedIn](https://img.shields.io/badge/LinkedIn-0077B5?style=flat&logo=linkedin&logoColor=white)](https://www.linkedin.com/in/oubai-ajlouni) |
| **Alesar Alkateb** | Hardware Lead (Assembly, Wiring & Power Supply Verification) | [![LinkedIn](https://img.shields.io/badge/LinkedIn-0077B5?style=flat&logo=linkedin&logoColor=white)](https://www.linkedin.com/in/alesar-alkateb-992b603a0) |
| **Khulod Alkasem** | Web UI Design & L298N Motor Control Programming | [![LinkedIn](https://img.shields.io/badge/LinkedIn-0077B5?style=flat&logo=linkedin&logoColor=white)](https://www.linkedin.com/in/khulod-alkasem-3a3164390) |

---

## 📄 License
This project is licensed under the Apache License 2.0

## 📸 Project Photos
<p align="center">
  <img src="docs/car1.jpeg" width="550" alt="RobotGuard Fotoğraf 1">
</p>

<p align="center">
  <img src="docs/car2.jpeg" width="550" alt="RobotGuard Fotoğraf 2">
</p>

<p align="center">
  <img src="docs/car3.jpeg" width="550" alt="RobotGuard Fotoğraf 3">
</p>
