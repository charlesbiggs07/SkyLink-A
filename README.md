# SkyLink-A
*A modular, low-latency, Wi-Fi–based FPV and telemetry link for robotics, UAVs, and remote sensing.*

---

## Overview

**SkyLink-A** is a lightweight, modular communications system designed to transport **real-time video**, **head-tracking data**, and **general-purpose telemetry** over a high-bandwidth **5 GHz Wi-Fi link**. By combining a RunCam WiFi 2 camera (running OpenIPC), a Radxa Zero 3W ground station, and an ESP32-C5 microcontroller on the device side, SkyLink-A provides:

- Low-latency digital FPV video  
- Network-based servo control (UDP → PWM)  
- IMU-based head tracking input  
- Extremely flexible data transport via UDP  
- Off-the-shelf, hobby-grade hardware  
- Modular, easily extensible architecture  

SkyLink-A transforms a standard Wi-Fi FPV connection into a **general-purpose, low-latency data bus** suitable for robotics, remote pan/tilt camera systems, experimental sensors, and inspection platforms.

---

## System Architecture

```
 ┌────────────────────────┐      5 GHz Wi-Fi AP      ┌────────────────────────┐
 │ RunCam WiFi 2 Camera   │ <──────────────────────> │ Radxa Zero 3W Ground   │
 │ (OpenIPC Firmware)      │                         │ Station (Linux SBC)    │
 └────────────┬───────────┘                         └─────────────┬──────────┘
              │ (UDP Video Stream)                                   │
              │                                                       │
              ▼                                                       ▼
      ┌─────────────────┐                                ┌─────────────────────┐
      │ ESP32-C5 Module │ <────────────UDP────────────── │ ht_relay.py         │
      │ (Servo Control) │                                │ (Head-tracking →    │
      └─────────────────┘                                │  UDP bridge)        │
                                                         └─────────────────────┘
```

### Key Components

| Component | Role |
|----------|------|
| **RunCam WiFi 2 (OpenIPC)** | 5 GHz Wi-Fi AP + video source |
| **Radxa Zero 3W** | Ground station, displays video, relays IMU data |
| **Arduino Nano 33 IoT** | IMU head-tracking input |
| **ESP32-C5** | Receives UDP packets and generates PWM servo signals |
| **UDP Transport Layer** | Fast, flexible command and telemetry channel |

---

## Features

### ✔ Real-Time Digital FPV
- Video provided by RunCam WiFi 2 running OpenIPC  
- HDMI output on the Radxa  
- Same Wi-Fi link carries control data  

### ✔ Pan/Tilt Servo Control via UDP
A robust, low-latency control pipeline:

```
Nano 33 IMU → Serial → Radxa → UDP → ESP32-C5 → PWM → Servos
```

### ✔ Modular and Extensible
Because SkyLink-A is pure network transport:

- Any MCU or SBC can join the system  
- Any sensor can be added  
- Any ground-station software can generate packets  

If it fits in a UDP packet, SkyLink-A can carry it.

---

## Hardware Requirements (Bare-Bones Version)

### Ground Station
- Radxa Zero 3W  
- HDMI display  
- Python 3 environment  
- USB connection to Arduino Nano 33 IoT  

### Device / “Air” Side
- RunCam WiFi 2 (OpenIPC firmware)  
- ESP32-C5 microcontroller  
- Pan & tilt servos (5V)  
- External 5V BEC for servo power  

---

## Network Configuration

### RunCam WiFi 2
- Operates in **5 GHz Access Point mode**  
- Radxa connects to the OpenIPC AP  
- Video stream handled by OpenIPC `stream.sh`

### UDP Protocol
Default port: **5555**

Packet format:

```
yaw_value, pitch_value
```

Where each value is an integer representing servo microseconds (center at 1500, typical range 1000–2000).

---

## Head-Tracking Pipeline

### 1. Arduino Nano 33 IoT
- Reads IMU  
- Outputs yaw/pitch over USB serial  

### 2. Radxa Zero 3W
- Runs `ht_relay.py`  
- Converts serial → UDP  

### 3. ESP32-C5
- Receives UDP  
- Generates PWM using LEDC hardware  
- Drives pan/tilt servos  

---

## Current Status

The following components are fully operational:

- ✔ IMU head-tracking on Nano 33 IoT  
- ✔ UDP relay from Radxa → ESP32-C5  
- ✔ Stable LEDC PWM for servos  
- ✔ 5 GHz Wi-Fi video link via OpenIPC  
- ✔ Bench model functioning end-to-end  

### Upcoming Work
- Long-range directional antennas  
- Optional bidirectional UDP  
- Modular sensor packet protocol  
- Expanded documentation  

---

## Licensing & Ethical Use

SkyLink-A is intended for:

- civilian robotics  
- experimental research  
- FPV telemetry  
- search-and-rescue systems  
- educational and hobby applications  

It is *not* designed for offensive or weaponized use.  
A responsible, non-military open-source license (e.g., Hippocratic License or Anti-Warfare License) may be included to reflect these values.

---

## Contributing

Contributions and documentation improvements are welcome.  
For substantial changes, please open an issue to discuss your idea first.

---

## Contact

(Insert your preferred contact method here.)

---

### *SkyLink-A: Turning a Wi-Fi FPV link into a general-purpose, low-latency data bus.*
