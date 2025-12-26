# **CC2530 Zigbee Flash Tool (ESP32 Bridge Implementation)**

This project provides a high-performance bridge for programming **CC2530 Zigbee modules** using an **ESP32** microcontroller.
By implementing the **CCLoader** protocol via bit-banging, this tool eliminates the need for expensive proprietary debuggers
(like the CC-Debugger) by using standard off-the-shelf components.

Based on RedBearLab [https://github.com/RedBearLab/CCLoader/tree/master](https://github.com/RedBearLab/CCLoader/tree/master) CCLoader Protocol.\*

## **⚖️ License**

This project is licensed under the **MIT License**.

### **RedBearLab CCLoader License Notice**

Copyright (c) 2012-2014 RedBearLab
Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

## **🚀 TL;DR**

1. **Hardware:** CC2530 [DC:G13, DD:G27, RST:G14, TX:G33, RX:G32, CTS:GND] ↔ ESP32 ↔ CP2102 [TX:G16, RX:G17].
2. **Setup:** Flash the bridge code to ESP32.
3. **Execution (Program):** Open Serial Monitor, wait for "Ready", then run:  
   sudo ./CCLoader /dev/ttyUSB1 firmware/Z-Stack\ 3.0.2/Projects/zstack/ZNP/CC253x/dev/CC2530ZNP-without-SBL.bin 0

   > **Firmware Checksum (SHA256):** `a7b59027170ff5759bd27d5883499e1d02e60d86c65bbcd133f4e9c791824c08`

4. **Execution (Test):** In the ESP32 Serial Monitor (USB0), use the interactive menu:
   - **p**: Send ZNP Ping
   - **b**: Cycle Baud Rate (115200/38400/9600)
   - **i**: Check Chip ID

## **🛠 Hardware Architecture**

### **Components Used**

- **Target:** ChdTech Zigbee CC2530 (TI CC2530 Based).
- **Bridge:** ESP32-WROOM-32 (Chip Revision: D0WD-V3).
- **Interface:** Silicon Labs CP2102 USB-to-UART Bridge.
- **Host:** Linux-based PC (Ubuntu/Debian).

### **Wiring Diagram**

![Wiring Diagram](wiring_diagram.png)

_(See [wiring_diagram.mmd](wiring_diagram.mmd) for the source and [wiring_diagram.svg](wiring_diagram.svg) for the vector version)_

### **Critical Pinout & Wiring**

#### **1\. ESP32 to CC2530 (The Programming Interface)**

| CC2530 Pin     | ESP32 Pin   | Logic Function | Description                                                                                              |
| :------------- | :---------- | :------------- | :------------------------------------------------------------------------------------------------------- |
| **P2.2 (DC)**  | **GPIO 13** | Debug Clock    | Synchronizes data transfer.                                                                              |
| **P2.1 (DD)**  | **GPIO 27** | Debug Data     | Bi-directional data line.                                                                                |
| **RESET**      | **GPIO 14** | Chip Reset     | Used to trigger Debug Mode.                                                                              |
| **3.3V**       | **3.3V**    | VCC            | Must be stable (High current during flash).                                                              |
| **GND**        | **GND**     | Ground         | Common reference.                                                                                        |
| **P0.4 (CTS)** | **GND**     | Flow Control   | **CRITICAL:** Pull LOW to disable ZNP Hardware Flow Control. This is essential for proper communication. |

### **Stability Note**

- **GPIO 27 Choice:** Originally GPIO 12 was used, but it caused boot-loops because it is a "strapping pin" that affects flash voltage. Moving to GPIO 27 resolved all stability issues.
- **Power Isolation:** Connecting the **CC2530 VCC to the CP2102's 3.3V output** instead of the ESP32's 3.3V pin further improved stability. This prevents the CC2530 from drawing peak current from the ESP32's regulator during its own sensitive boot phase.

#### **2\. ESP32 to CC2530 (The Testing/Bridge Interface)**

This secondary serial link allows you to test the CC2530 firmware in real-time.

| CC2530 Pin    | ESP32 Pin   | Function    | Description                  |
| :------------ | :---------- | :---------- | :--------------------------- |
| **P1.6 (TX)** | **GPIO 33** | ZNP UART RX | Data from CC2530 to PC (ZNP) |
| **P1.7 (RX)** | **GPIO 32** | ZNP UART TX | Data from PC to CC2530 (ZNP) |

### **4. Debugging (concise)**

- The ESP32 prints concise bridge messages on USB0 when data is flowing:
- "Bridge: CC2530 -> PC" when data moves CC2530 -> PC
- "Bridge: PC -> CC2530" when data moves PC -> CC2530
- "Mode: Programming" when switching to programming mode
- If you don't see bridge messages, verify wiring (P0.2/P0.3), CTS grounding (P0.4), and correct Python port in test.py.

#### **3\. ESP32 to CP2102 (The Communication Channel)**

This secondary serial port (Serial2) handles the high-speed data transfer from the PC.  
| CP2102 Pin | ESP32 Pin | Function |  
| :--- | :--- | :--- |  
| TX | GPIO 16 | RX2 (Data from PC) |  
| RX | GPIO 17 | TX2 (Response to PC) |  
| GND | GND | Common Ground |

## **🧠 Technical Deep Dive**

### **1\. The "2-Second Secret"**

The ESP32 firmware includes a mandatory delay(2000); immediately after Serial.begin(115200).

- **Why?** When the ESP32 is connected via USB, the host OS (Linux) takes time to initialize the TTY driver.
  Without this delay, the "Ready" handshake signal is sent before the PC is listening, causing the CCLoader client to time out instantly.

### **2\. Debug Mode Entry Sequence**

The CC2530 enters a special debug state through a timed sequence:

1. **RESET** is pulled **LOW**.
2. **DC (Clock)** is pulsed **HIGH** then **LOW** twice.
3. **RESET** is released (**HIGH**).
4. The CC2530 CPU is now halted, and the Flash memory is mapped for external access.

### **3\. CCLoader Protocol & DMA**

The programming flow follows a strict sequence to ensure data integrity:

- **Automatic Chip Erase:** Every programming session starts with a full chip erase to clear previous firmware and lock bits.
- **Block Transfer:** Receives 512-byte blocks from the PC via Serial2 (115200 baud).
- **XDATA Mapping:** Writes the block into the CC2530's **XDATA RAM**.
- **DMA Acceleration:** Commands the CC2530's **DMA Controller** to move the data from RAM to Flash memory.
- **Address Alignment:** Increments addresses in 128-word steps (512 bytes) to match the CC2530 flash word alignment.
- **Verification:** Performs a CRC/Checksum verification and optional flash read-back for every block.

### **4\. Diagnostics (USB0)**

The ESP32 outputs detailed progress to its native USB port (Serial 0):

- Chip detection status and ID.
- Erase confirmation.
- Block-by-block write and verification status.

## **💻 Software Installation & Usage**

### **1\. Compile the Host Client (Linux)**

The original RedBearLab C client must be compiled on your Linux machine:  
gcc CCLoader.c \-o CCLoader  
chmod \+x CCLoader

### **2\. Flash the Bridge**

Upload the Arduino/C++ firmware to the ESP32. Open the Serial Monitor on the ESP32's native port (**USB0**) to
verify the system reaches the "Ready" state.

### **3\. Program the Zigbee Module**

Identify your CP2102 port (usually /dev/ttyUSB1) and run the programmer:  
sudo ./CCLoader /dev/ttyUSB1 your_firmware.bin 0

- 0: Represents the device type (Standard CC2530).

### **4\. Test Functionality**

The ESP32 acts as a **Transparent Serial Bridge** with an interactive console on its native USB port (**USB0**).

#### **Interactive Commands (USB0)**

- **`p`**: Sends a Z-Stack Ping (`FE 00 21 01 20`).
- **`b`**: Cycles through baud rates (115200, 38400, 9600).
- **`i`**: Reads the CC2530 Chip ID (`0xA5` is standard).
- **`h`**: Displays the help menu.

#### **Traffic Monitoring**

The console will dump all bidirectional traffic in Hex:

- `PC > CC: ...` (Data from PC/USB-Serial to CC2530)
- `CC > PC: ...` (Data from CC2530 to PC/USB-Serial)

#### **Python Diagnostics**

You can also run the automated test:

```bash
python3 test.py
```

_(Ensure the port in `test.py` is `/dev/ttyUSB1`)_

## **⚠️ Troubleshooting Console**

- **"Waiting for respond...":** Usually a TX/RX crossover issue between the CP2102 and ESP32. Swap Pins 16 and 17\.
- **"ERRO" Message:** The ESP32 is alive, but it cannot see the CC2530. Check the Reset/DC/DD wiring and ensure the CC2530 has a solid 3.3V power source.

\*Created by jtoberling \- December 2025\.
