import serial
import time

def test_cc2530(port):
    # Standard Z-Stack Baud rates
    rates = [115200, 38400, 19200, 9600]
    # Z-Stack SYS_PING command
    ping = b'\xfe\x00\x21\x01\x20'
    
    print(f"Starting diagnostics on {port}...")
    
    for baud in rates:
        print(f"\n--- Testing at {baud} baud ---")
        try:
            # Important: Hardware flow control MUST be False
            ser = serial.Serial(port, baud, timeout=2, rtscts=False, dsrdtr=False)
            
            # Flush buffers
            ser.reset_input_buffer()
            ser.reset_output_buffer()
            
            print(f"Sending Z-Stack Ping (FE 00 21 01 20)...")
            ser.write(ping)
            
            # Wait a bit for the slow CC2530 processing
            time.sleep(0.1)
            
            response = ser.read(10)
            
            if response:
                print(f"DATA RECEIVED! Raw Hex: {response.hex().upper()}")
                if response.startswith(b'\xfe'):
                    print(f"SUCCESS: CC2530 is alive and communicating at {baud} baud!")
                    ser.close()
                    return
                else:
                    print("Received data, but it does not look like a Z-Stack frame (no FE start).")
            else:
                print("No response (Timeout).")
            
            ser.close()
        except Exception as e:
            print(f"Serial Error: {e}")
            
    print("\nFINAL CONCLUSION: No valid Z-Stack response at any baud rate.")
    print("Suggestions:")
    print("1. Verify you flashed a .BIN file (not .HEX).")
    print("2. Ground P0.4 (CTS) to bypass potential Hardware Flow Control in firmware.")
    print("3. Verify P0.2/P0.3 wiring (not P2.1/P2.2).")

# Change this to your actual serial port
test_cc2530('/dev/ttyUSB1')