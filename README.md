# **CC2530 Zigbee Flash Tool (ESP32 Bridge Implementation)**

This project provides a high-performance bridge for programming **CC2530 Zigbee modules** using an **ESP32** microcontroller. 
By implementing the **CCLoader** protocol via bit-banging, this tool eliminates the need for expensive proprietary debuggers 
(like the CC-Debugger) by using standard off-the-shelf components.

Based on RedBearLab [https://github.com/RedBearLab/CCLoader/tree/master](https://github.com/RedBearLab/CCLoader/tree/master) CCLoader Protocol.*


## **🚀 TL;DR**

1. **Hardware:** CC2530 \[DC:G13, DD:G12, RST:G14\] ↔ ESP32 ↔ CP2102 \[TX:G16, RX:G17\].  
2. **Setup:** Flash the bridge code to ESP32.  
3. Execution: Open Serial Monitor, wait for "Ready", then run:  
   sudo ./CCLoader /dev/ttyUSB1 CC2530ZNP-Prod.bin 0

## **🛠 Hardware Architecture**

### **Components Used**

* **Target:** ChdTech Zigbee CC2530 (TI CC2530 Based).  
* **Bridge:** ESP32-WROOM-32 (Chip Revision: D0WD-V3).  
* **Interface:** Silicon Labs CP2102 USB-to-UART Bridge.  
* **Host:** Linux-based PC (Ubuntu/Debian).

### **Critical Pinout & Wiring**

#### **1\. ESP32 to CC2530 (The Programming Interface)**

| CC2530 Pin | ESP32 Pin | Logic Function | Description |
| :---- | :---- | :---- | :---- |
| **P2.2 (DC)** | **GPIO 13** | Debug Clock | Synchronizes data transfer. |
| **P2.1 (DD)** | **GPIO 12** | Debug Data | Bi-directional data line. |
| **RESET** | **GPIO 14** | Chip Reset | Used to trigger Debug Mode. |
| **3.3V** | **3.3V** | VCC | Must be stable (High current during flash). |
| **GND** | **GND** | Ground | Common reference. |

\[\!CAUTION\]  
GPIO 12 (MTDI) Hazard: GPIO 12 is an ESP32 strapping pin. If it is held HIGH during the ESP32 boot cycle, it forces the 
internal flash voltage (VDD\_SDIO) to 1.8V instead of 3.3V. This will cause the ESP32 to crash or enter a boot loop.

* **Fix:** If the ESP32 fails to start, disconnect the CC2530 DD line temporarily until the ESP32 has booted.

#### **2\. ESP32 to CP2102 (The Communication Channel)**

This secondary serial port (Serial2) handles the high-speed data transfer from the PC.  
| CP2102 Pin | ESP32 Pin | Function |  
| :--- | :--- | :--- |  
| TX | GPIO 16 | RX2 (Data from PC) |  
| RX | GPIO 17 | TX2 (Response to PC) |  
| GND | GND | Common Ground |

## **🧠 Technical Deep Dive**

### **1\. The "2-Second Secret"**

The ESP32 firmware includes a mandatory delay(2000); immediately after Serial.begin(115200).

* **Why?** When the ESP32 is connected via USB, the host OS (Linux) takes time to initialize the TTY driver. 
Without this delay, the "Ready" handshake signal is sent before the PC is listening, causing the CCLoader client to time out instantly.

### **2\. Debug Mode Entry Sequence**

The CC2530 enters a special debug state through a timed sequence:

1. **RESET** is pulled **LOW**.  
2. **DC (Clock)** is pulsed **HIGH** then **LOW** twice.  
3. **RESET** is released (**HIGH**).  
4. The CC2530 CPU is now halted, and the Flash memory is mapped for external access.

### **3\. CCLoader Protocol & DMA**

Writing to flash byte-by-byte is too slow. This implementation:

* Receives 512-byte blocks from the PC via Serial2.  
* Writes the block into the CC2530's **XDATA RAM**.  
* Commands the CC2530's **DMA Controller** to move the data from RAM to Flash memory.  
* Performs a CRC/Checksum verification for every block before requesting the next one.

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
sudo ./CCLoader /dev/ttyUSB1 your\_firmware.bin 0

* 0: Represents the device type (Standard CC2530).

## **⚠️ Troubleshooting Console**

* **"Waiting for respond...":** Usually a TX/RX crossover issue between the CP2102 and ESP32. Swap Pins 16 and 17\.  
* **"ERRO" Message:** The ESP32 is alive, but it cannot see the CC2530. Check the Reset/DC/DD wiring and ensure the CC2530 has a solid 3.3V power source.  
* **ESP32 Boot Loop:** Disconnect GPIO 12 (DD line) before powering on. Reconnect it once the "Ready" message appears in the monitor.

*Created by jtoberling \- December 2025\. 
