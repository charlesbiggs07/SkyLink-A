# SkyLink-A Setup Guide

This document explains how to assemble and run the **bare-bones SkyLink-A system**.

---

# 1. Hardware Required

## Ground Station
- Radxa Zero 3W  
- HDMI display  
- USB connection to Arduino Nano 33 IoT  
- Python 3 environment  

## Device Side
- RunCam WiFi 2 (OpenIPC firmware)  
- ESP32-C5  
- Pan/tilt servos  
- 5V BEC for servo power  

---

# 2. Network Setup

## RunCam WiFi 2 (OpenIPC)
1. Flash OpenIPC firmware  
2. Enable **5 GHz AP mode**  
3. Confirm SSID (e.g., `OpenIPC`)  
4. Verify video stream via browser or VLC  

Radxa should connect automatically if stored in `wpa_supplicant.conf`.

---

# 3. Radxa Setup

1. Connect Nano 33 IoT via USB  
2. Install Python dependencies:

```
sudo apt update
sudo apt install python3-serial python3-pip
pip3 install pyserial
```

3. Copy `ht_relay.py` to Radxa  
4. Run:

```
python3 ht_relay.py
```

This script converts IMU serial output → UDP packets.

---

# 4. Arduino Nano 33 IoT Setup

1. Flash the IMU head-tracking sketch  
2. Confirm serial output looks like:

```
yaw,pitch
-42,18
-41,17
...
```

---

# 5. ESP32-C5 Setup

1. Flash ESP-IDF environment  
2. Configure Wi-Fi client mode  
3. Compile and flash UDP→servo LEDC firmware  
4. After connecting to AP, ESP32 listens on **UDP port 5555**  
5. Servos should move according to incoming yaw/pitch values

---

# 6. Basic Bench Test

1. Power the RunCam  
2. Power the Radxa  
3. Power the ESP32-C5  
4. Run `ht_relay.py`  
5. Move your head — servos should track motion

For manual test:

```
echo "45,-20" | nc -u <ESP32 IP> 5555
```

---

# 7. Troubleshooting

### No video?
Check OpenIPC AP mode and ensure HDMI output is enabled on Radxa.

### No servo movement?
Check:
- correct UDP port  
- ESP32 IP  
- LEDC timer config  
- servo power (MUST use external BEC)  

### Nano not detected?
Check `ls /dev/ttyACM*` for device path.

---

# 8. Next Steps

- Long-range directional antennas  
- Modular sensor protocol  
- Optional bidirectional UDP  
- Documentation expansion  

---

SkyLink-A is evolving — contributions and testing feedback welcome!
