# Hardware 
This folder contains all hardware documentation, schematics, pinouts, Bill of Materials (BOM), and 3D CAD/enclosure files for **RobotGuard**.

## Robot Guard · Wiring Diagram

<p align="center">
  <img src="schematics/fotp.jpeg" alt="Robot Guard wiring diagram showing the controller, motor drivers, and servo connections" width="850">
</p>

<p align="center">
  <a href="schematics/fotp.jpeg">Open full-size diagram</a> ·
  <a href="pinout.md">View GPIO pinout</a>
</p>

| Circuit | What to look for |
| --- | --- |
| Drive system | Motor driver connections to the four DC motors |
| Robotic arm | Base, shoulder, elbow, and gripper servo signals |
| Power distribution | 5 V servo supply and common ground (GND) |

## Contents
- `BOM.md` — List of electronic and mechanical components
- `pinout.md` — ESP32-P4 / camera / motor / servo GPIO mapping
- `schematics/` — Wiring diagrams and PCB schematics (KiCad, PDF, PNG)
- `cad/` — 3D-printable parts and chassis models (STL, STEP)
