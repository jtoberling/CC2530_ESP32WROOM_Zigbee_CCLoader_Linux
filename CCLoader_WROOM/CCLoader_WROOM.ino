#include <Arduino.h>

/******************************************************************************
 * LICENSE
 *
 * Based on RedBearLab CCLoader.
 *
 * Copyright (c) 2012-2014 RedBearLab
 * Copyright (c) 2025 jtoberling (ESP32 Port & Stability Fixes)
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 ******************************************************************************/

/******************************************************************************
 * DEFINES & CONFIG
 ******************************************************************************/
#define ADDR_BUF0 0x0000
#define ADDR_DMA_DESC_0 0x0200
#define ADDR_DMA_DESC_1 (ADDR_DMA_DESC_0 + 8)
#define CH_DBG_TO_BUF0 0x01
#define CH_BUF0_TO_FLASH 0x02

#define CMD_CHIP_ERASE 0x10
#define CMD_WR_CONFIG 0x19
#define CMD_RD_CONFIG 0x24
#define CMD_READ_STATUS 0x30
#define CMD_RESUME 0x4C
#define CMD_DEBUG_INSTR_1B (0x54 | 1)
#define CMD_DEBUG_INSTR_2B (0x54 | 2)
#define CMD_DEBUG_INSTR_3B (0x54 | 3)
#define CMD_BURST_WRITE 0x80
#define CMD_GET_CHIP_ID 0x68

#define STATUS_CHIP_ERASE_BUSY_BM 0x80
#define DUP_DBGDATA 0x6260
#define DUP_FCTL 0x6270
#define DUP_FADDRL 0x6271
#define DUP_FADDRH 0x6272
#define DUP_FWDATA 0x6273
#define DUP_CLKCONSTA 0x709E
#define DUP_CLKCONCMD 0x70C6
#define DUP_MEMCTR 0x70C7
#define DUP_DMA1CFGL 0x70D2
#define DUP_DMA1CFGH 0x70D3
#define DUP_DMA0CFGL 0x70D4
#define DUP_DMA0CFGH 0x70D5
#define DUP_DMAARM 0x70D6

#define LOBYTE(w) ((unsigned char)(w))
#define HIBYTE(w) ((unsigned char)(((unsigned short)(w) >> 8) & 0xFF))

#define SBEGIN 0x01
#define SDATA 0x02
#define SRSP 0x03
#define SEND 0x04
#define ERRO 0x05
#define WAITING 0x00
#define RECEIVING 0x01

// LÁBAK ÉS SOROS PORT ÁTIRÁNYÍTÁSA
int DD = 27;
int DC = 13;
int RESET = 14;
#define PC_SERIAL Serial2 // A CP2102-höz (G16/G17)
#define CC_SERIAL Serial1 // A CC2530 UART-hoz (G33/G32)
int CC_RX = 33;
int CC_TX = 32;

const unsigned char dma_desc_0[8] = {HIBYTE(DUP_DBGDATA), LOBYTE(DUP_DBGDATA), HIBYTE(ADDR_BUF0), LOBYTE(ADDR_BUF0), 0, 0, 31, 0x11};
const unsigned char dma_desc_1[8] = {HIBYTE(ADDR_BUF0), LOBYTE(ADDR_BUF0), HIBYTE(DUP_FWDATA), LOBYTE(DUP_FWDATA), 0, 0, 18, 0x42};

/******************************************************************************
 * DEBUG FUNCTIONS (BIT-BANG)
 ******************************************************************************/

void write_debug_byte(unsigned char data)
{
    for (unsigned char i = 0; i < 8; i++)
    {
        digitalWrite(DC, HIGH);
        digitalWrite(DD, (data & 0x80) ? HIGH : LOW);
        data <<= 1;
        digitalWrite(DC, LOW);
    }
}

unsigned char read_debug_byte(void)
{
    unsigned char data = 0x00;
    for (unsigned char i = 0; i < 8; i++)
    {
        digitalWrite(DC, HIGH);
        data <<= 1;
        if (digitalRead(DD) == HIGH)
            data |= 0x01;
        digitalWrite(DC, LOW);
    }
    return data;
}

unsigned char wait_dup_ready(void)
{
    unsigned int count = 0;
    while ((digitalRead(DD) == HIGH) && count < 16)
    {
        read_debug_byte();
        count++;
    }
    return (count == 16) ? 0 : 1;
}

unsigned char debug_command(unsigned char cmd, unsigned char *cmd_bytes, unsigned short num_cmd_bytes)
{
    pinMode(DD, OUTPUT);
    write_debug_byte(cmd);
    for (unsigned short i = 0; i < num_cmd_bytes; i++)
        write_debug_byte(cmd_bytes[i]);
    pinMode(DD, INPUT);
    digitalWrite(DD, HIGH);
    wait_dup_ready();
    unsigned char output = read_debug_byte();
    pinMode(DD, OUTPUT);
    return output;
}

void debug_init(void)
{
    digitalWrite(DD, LOW);
    digitalWrite(DC, LOW);
    digitalWrite(RESET, LOW);
    delay(10);
    for (int i = 0; i < 2; i++)
    {
        digitalWrite(DC, HIGH);
        delay(10);
        digitalWrite(DC, LOW);
        delay(10);
    }
    digitalWrite(RESET, HIGH);
    delay(10);
}

unsigned char read_chip_id(void)
{
    pinMode(DD, OUTPUT);
    write_debug_byte(CMD_GET_CHIP_ID);
    pinMode(DD, INPUT);
    digitalWrite(DD, HIGH);
    unsigned char id = 0;
    if (wait_dup_ready() == 1)
    {
        id = read_debug_byte();
        read_debug_byte(); // rev discard
    }
    pinMode(DD, OUTPUT);
    return id;
}

void burst_write_block(unsigned char *src, unsigned short num_bytes)
{
    pinMode(DD, OUTPUT);
    write_debug_byte(CMD_BURST_WRITE | HIBYTE(num_bytes));
    write_debug_byte(LOBYTE(num_bytes));
    for (unsigned short i = 0; i < num_bytes; i++)
        write_debug_byte(src[i]);
    pinMode(DD, INPUT);
    digitalWrite(DD, HIGH);
    wait_dup_ready();
    read_debug_byte();
    pinMode(DD, OUTPUT);
}

void chip_erase(void)
{
    unsigned char status;
    debug_command(CMD_CHIP_ERASE, 0, 0);
    do
    {
        status = debug_command(CMD_READ_STATUS, 0, 0);
    } while ((status & STATUS_CHIP_ERASE_BUSY_BM));
}

void write_xdata_memory_block(unsigned short address, const unsigned char *values, unsigned short num_bytes)
{
    unsigned char instr[3];
    instr[0] = 0x90;
    instr[1] = HIBYTE(address);
    instr[2] = LOBYTE(address);
    debug_command(CMD_DEBUG_INSTR_3B, instr, 3);
    for (unsigned short i = 0; i < num_bytes; i++)
    {
        instr[0] = 0x74;
        instr[1] = values[i];
        debug_command(CMD_DEBUG_INSTR_2B, instr, 2);
        instr[0] = 0xF0;
        debug_command(CMD_DEBUG_INSTR_1B, instr, 1);
        instr[0] = 0xA3;
        debug_command(CMD_DEBUG_INSTR_1B, instr, 1);
    }
}

void write_xdata_memory(unsigned short address, unsigned char value)
{
    unsigned char instr[3];
    instr[0] = 0x90;
    instr[1] = HIBYTE(address);
    instr[2] = LOBYTE(address);
    debug_command(CMD_DEBUG_INSTR_3B, instr, 3);
    instr[0] = 0x74;
    instr[1] = value;
    debug_command(CMD_DEBUG_INSTR_2B, instr, 2);
    instr[0] = 0xF0;
    debug_command(CMD_DEBUG_INSTR_1B, instr, 1);
}

unsigned char read_xdata_memory(unsigned short address)
{
    unsigned char instr[3];
    instr[0] = 0x90;
    instr[1] = HIBYTE(address);
    instr[2] = LOBYTE(address);
    debug_command(CMD_DEBUG_INSTR_3B, instr, 3);
    instr[0] = 0xE0;
    return debug_command(CMD_DEBUG_INSTR_1B, instr, 1);
}

void read_flash_memory_block(unsigned char bank, unsigned short flash_addr, unsigned short num_bytes, unsigned char *values)
{
    unsigned char instr[3];
    unsigned short xdata_addr = (0x8000 + flash_addr);
    write_xdata_memory(DUP_MEMCTR, bank);
    instr[0] = 0x90;
    instr[1] = HIBYTE(xdata_addr);
    instr[2] = LOBYTE(xdata_addr);
    debug_command(CMD_DEBUG_INSTR_3B, instr, 3);
    for (unsigned short i = 0; i < num_bytes; i++)
    {
        instr[0] = 0xE0;
        values[i] = debug_command(CMD_DEBUG_INSTR_1B, instr, 1);
        instr[0] = 0xA3;
        debug_command(CMD_DEBUG_INSTR_1B, instr, 1);
    }
}

void write_flash_memory_block(unsigned char *src, unsigned long start_addr, unsigned short num_bytes)
{
    write_xdata_memory_block(ADDR_DMA_DESC_0, dma_desc_0, 8);
    write_xdata_memory_block(ADDR_DMA_DESC_1, dma_desc_1, 8);
    unsigned char len[2] = {HIBYTE(num_bytes), LOBYTE(num_bytes)};
    write_xdata_memory_block((ADDR_DMA_DESC_0 + 4), len, 2);
    write_xdata_memory_block((ADDR_DMA_DESC_1 + 4), len, 2);
    write_xdata_memory(DUP_DMA0CFGH, HIBYTE(ADDR_DMA_DESC_0));
    write_xdata_memory(DUP_DMA0CFGL, LOBYTE(ADDR_DMA_DESC_0));
    write_xdata_memory(DUP_DMA1CFGH, HIBYTE(ADDR_DMA_DESC_1));
    write_xdata_memory(DUP_DMA1CFGL, LOBYTE(ADDR_DMA_DESC_1));
    write_xdata_memory(DUP_FADDRH, HIBYTE(start_addr));
    write_xdata_memory(DUP_FADDRL, LOBYTE(start_addr));
    write_xdata_memory(DUP_DMAARM, CH_DBG_TO_BUF0);
    burst_write_block(src, num_bytes);
    write_xdata_memory(DUP_DMAARM, CH_BUF0_TO_FLASH);
    write_xdata_memory(DUP_FCTL, 0x0A);
    while (read_xdata_memory(DUP_FCTL) & 0x80)
        ;
}

void RunDUP(void)
{
    digitalWrite(DD, LOW);
    digitalWrite(DC, LOW);
    digitalWrite(RESET, LOW);
    delay(10);
    digitalWrite(RESET, HIGH);
    delay(10);
}

/******************************************************************************
 * MAIN ARDUINO SETUP & LOOP
 ******************************************************************************/

void setup()
{
    pinMode(DD, OUTPUT);
    pinMode(DC, OUTPUT);
    pinMode(RESET, OUTPUT);
    digitalWrite(RESET, HIGH);

    // CP2102 PORT (USB1)
    PC_SERIAL.begin(115200, SERIAL_8N1, 16, 17);
    // CC2530 UART BRIDGE
    CC_SERIAL.begin(115200, SERIAL_8N1, CC_RX, CC_TX);
    // DIAGNOSZTIKA (USB0)
    Serial.begin(115200);
    delay(2000);
    Serial.print("ESP32 CC2530 Ready\r\n");
}

void loop()
{
    unsigned char chip_id = 0, debug_config = 0, Continue = 0, Verify = 0;

    Serial.print("Waiting for command...\r\n");

    bool bridge_activity = false;
    long baud_rates[] = {115200, 38400, 9600};
    int baud_idx = 0;
    Serial.print("Commands: [p] ZNP Ping, [b] Cycle Baud, [i] Get ID, [h] Help\r\n");

    while (!Continue)
    {
        // 1. Handle Serial Menu (USB0)
        if (Serial.available())
        {
            char cmd = Serial.read();
            if (cmd == 'p')
            {
                Serial.print("Action: Sending ZNP Ping at ");
                Serial.print(baud_rates[baud_idx]);
                Serial.print("...\r\n");
                unsigned char ping[] = {0xFE, 0x00, 0x21, 0x01, 0x20};
                CC_SERIAL.write(ping, 5);
            }
            else if (cmd == 'b')
            {
                baud_idx = (baud_idx + 1) % 3;
                CC_SERIAL.begin(baud_rates[baud_idx], SERIAL_8N1, CC_RX, CC_TX);
                Serial.print("Action: CC_SERIAL Baud changed to ");
                Serial.print(baud_rates[baud_idx]);
                Serial.print("\r\n");
            }
            else if (cmd == 'i')
            {
                debug_init();
                unsigned char id = read_chip_id();
                Serial.print("Action: Chip ID: 0x");
                Serial.print(id, HEX);
                Serial.print("\r\n");
                RunDUP(); // Return to normal state
            }
            else if (cmd == 'h')
            {
                Serial.print("--- Help ---\r\n");
                Serial.print("p: Send ZNP Ping (FE 00 21 01 20)\r\n");
                Serial.print("b: Cycle Baud Rate (115200 -> 38400 -> 9600)\r\n");
                Serial.print("i: Read Chip ID\r\n");
                Serial.print("h: This menu\r\n");
            }
        }

        // 2. CC2530 -> PC (Transparent Bridge)
        if (CC_SERIAL.available())
        {
            int count = 0;
            Serial.print("CC > PC: ");
            while (CC_SERIAL.available())
            {
                unsigned char b = CC_SERIAL.read();
                PC_SERIAL.write(b);
                if (b < 0x10)
                    Serial.print("0");
                Serial.print(b, HEX);
                Serial.print(" ");
                count++;
            }
            Serial.print("\r\n");
        }

        // 3. PC -> CC2530 (Bridge or Command)
        if (PC_SERIAL.available())
        {
            // Only consider switching modes if the buffer contains EXACTLY 2 bytes
            // AND the first byte is SBEGIN. This is the hallmark of the CCLoader client.
            if (PC_SERIAL.available() == 2 && PC_SERIAL.peek() == SBEGIN)
            {
                PC_SERIAL.read(); // SBEGIN
                Verify = PC_SERIAL.read();
                Continue = 1;
                Serial.print("\r\nMode: Programming\r\n");
                break;
            }
            else
            {
                Serial.print("PC > CC: ");
                while (PC_SERIAL.available())
                {
                    unsigned char b = PC_SERIAL.read();
                    CC_SERIAL.write(b);
                    if (b < 0x10)
                        Serial.print("0");
                    Serial.print(b, HEX);
                    Serial.print(" ");
                }
                Serial.print("\r\n");
            }
        }
    }

    debug_init();
    chip_id = read_chip_id();
    if (chip_id == 0 || (chip_id != 0x24 && chip_id != 0x81 && chip_id != 0x25 && chip_id != 0xA5))
    {
        Serial.print("\r\nERR: ID 0x");
        Serial.print(chip_id, HEX);
        Serial.print(" invalid!\r\n");
        PC_SERIAL.write(ERRO);
        return;
    }
    Serial.print("ID: 0x");
    Serial.print(chip_id, HEX);
    Serial.print("\r\n");

    Serial.print("Erasing... ");
    RunDUP();
    debug_init();
    chip_erase();
    Serial.print("OK\r\n");
    RunDUP();
    debug_init();

    write_xdata_memory(DUP_CLKCONCMD, 0x80);
    unsigned long start = millis();
    while (read_xdata_memory(DUP_CLKCONSTA) != 0x80)
    {
        if (millis() - start > 500)
        {
            Serial.print("ERR: Clock timeout!\r\n");
            PC_SERIAL.write(ERRO);
            return;
        }
    }

    debug_config = 0x22;
    debug_command(CMD_WR_CONFIG, &debug_config, 1);

    PC_SERIAL.write(SRSP);

    unsigned char Done = 0, State = WAITING, rxBuf[514];
    unsigned int BufIndex = 0, addr = 0x0000;

    while (!Done)
    {
        while (PC_SERIAL.available())
        {
            unsigned char ch = PC_SERIAL.read();
            switch (State)
            {
            case WAITING:
                if (SDATA == ch)
                    State = RECEIVING;
                else if (SEND == ch)
                    Done = 1;
                break;
            case RECEIVING:
                rxBuf[BufIndex++] = ch;
                if (BufIndex == 514)
                {
                    BufIndex = 0;
                    uint16_t CheckSum = 0, CheckSum_t = rxBuf[512] << 8 | rxBuf[513];
                    for (int i = 0; i < 512; i++)
                        CheckSum += rxBuf[i];

                    if (CheckSum_t != CheckSum)
                    {
                        PC_SERIAL.write(ERRO);
                        chip_erase();
                        return;
                    }

                    write_flash_memory_block(rxBuf, addr, 512);
                    Serial.print(".");
                    if ((addr / 128 + 1) % 32 == 0)
                        Serial.print("\r\n"); // Newline every 32 blocks

                    if (Verify)
                    {
                        unsigned char bank = addr / (512 * 16), read_data[512];
                        unsigned int offset = (addr % (512 * 16)) * 4;
                        read_flash_memory_block(bank, offset, 512, read_data);
                        for (int i = 0; i < 512; i++)
                        {
                            if (read_data[i] != rxBuf[i])
                            {
                                Serial.print("\r\nERR: Verify!\r\n");
                                PC_SERIAL.write(ERRO);
                                chip_erase();
                                return;
                            }
                        }
                    }
                    addr += 128;
                    State = WAITING;
                    PC_SERIAL.write(SRSP);
                }
                break;
            }
        }
    }
    Serial.print("\r\nDone.\r\n");
    RunDUP();
}
