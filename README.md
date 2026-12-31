# SmartESC

**SmartESC (aka SESC) is an alternative firmware for Xiaomi M365 and Ninebot G30 controller.**

![image](https://user-images.githubusercontent.com/11454444/148704200-e28ee13e-c91b-4aac-8dbf-6021095749a5.png)

# Overview

Avantage over other Xiaomi custom firmwares :
- you can put any motor since it can detect all motor parameters and optimize them
- you can use any battery, even 20s (with hardware modifications), change the voltage divider and set the new value in the controller
- you can change the shunts values and set the new value in the controller
- you can setup the controller very easily with VESCTool and make a lot of performance/stability tests
- you can use the controller with any other device, event without any display
- soon, we hope to support multiple linked controller

Cons :
- you loose the ability to monitor M365 BMS for now (work in progress), but don't worry, you still have the voltage ;)
- the stock M365/G30 display, throttle and brake are not supported (the Xiaomi/Ninebot protocol was removed). Send throttle and brake as VESC packets over UART, for example from an ESP32, or wire them to the analog inputs (M365 only, see below)
- you loose the ability to update firmwares through bluetooth
- for now, it needs hall sensors (no sensorless mode). [work in progress]

It can interface :
- VESCTool through VESC interface on the BMS UART (full duplex UART).

Nota : this firmware is in beta. 

You'll be able to setup and control the controller/motor from VESCTool interface with a simple USB/Serial adapter.
With any small arduino, use analog acceleration/brake throttles to control any electic moving device like escooter, gokart, electric skateboard without using the stock display.


# Download 

Download the latest build for M365 : [![Package Control total downloads](https://img.shields.io/github/downloads/Koxx3/SmartESC_STM32_v2/total.svg)](https://github.com/Koxx3/SmartESC_STM32_v2/releases/latest/download/m365.bin)


# Build

Last automatic build status : [![Build on commit](https://github.com/Koxx3/SmartESC_STM32_v2/actions/workflows/build_on_commit.yml/badge.svg)](https://github.com/Koxx3/SmartESC_STM32_v2/actions/workflows/build_on_commit.yml)

If you want to build it manually, for an easier build, you need `git` and `docker`.

## Clone the project
`git clone https://github.com/Koxx3/SmartESC_STM32_v2.git`

## Build on Linux
Launch from terminal:

`chmod +x docker_build*; ./docker_build_m365.sh`

`chmod +x docker_build*; ./docker_build_g30.sh`

## Build on Windows
Double click :

`docker_build_m365.sh`

`docker_build_g30.sh`


# Programming

You need a ST-Link device to reprogram the M365/G3O controller.
It costs 3/4€ on Aliexpress.

Plug the st-link following this schematic :
![image](https://user-images.githubusercontent.com/11454444/146688635-b5a1ed07-3482-420f-b324-9e58b0a19dc9.png)

With [STM32 ST-Link Utility](https://www.st.com/en/development-tools/stsw-link004.html), disable Re&d out protection.

Menu "Target" => "Option bytes"
![image](https://user-images.githubusercontent.com/11454444/146688019-3e5122c7-f3fb-4964-a44f-684af023746e.png)


# VescTool

Use [VescTool](https://vesc-project.com/vesc_tool) to setup the motor and input properties.

Use a serial USB adapter to connect the Xiaomi controller as an USB VESC :
![image](https://user-images.githubusercontent.com/11454444/146688647-e3e4d833-7c93-4b4b-a297-cc61ba52071e.png)

Launch VESCTool and connect with COM port.
![image](https://user-images.githubusercontent.com/11454444/146687240-e393ea2e-dfd9-4fac-870e-4cf526a61187.png)

Launcher Motor setup wizzard.
![image](https://user-images.githubusercontent.com/11454444/146688494-b4a6c183-a89f-4517-af1f-61b5358aad40.png)

Enter all your settings in the different windows.

Enable the keyboard control :

![image](https://user-images.githubusercontent.com/11454444/146688470-adf8a8f7-e3b4-43f4-9038-479d3d5585c5.png)

You're ready to test your M365 controller with your keyboard !


# Bluetooth

VESC Tool on a phone only finds BLE modules with the Nordic UART service (UUID `6e400001-b5a3-f393-e0a9-e50e24dcca9e`): an nRF51/nRF52 module with VESC firmware, or an ESP32 running a BLE to UART bridge with that service, see [ble-bridge-esp32-c3](/ble-bridge-esp32-c3) for the ESP32-C3 Super Mini. **HM-10, AT-09, BT05 and similar (service FFE0) and HC-05/HC-06 do not work with it.**

- Module UART: 115200 baud, 8N1, 3.3V level (same as "UART baudrate" in the app settings, General page).
- M365: use the BMS connector. Module TX to R (PB11), module RX to T (PB10), and GND. Do not use the single wire UART of the dash connector.
- Supply the module from a permanent 5V or 3.3V, matching the module. The rear light wire of the BMS connector is switched off by this firmware.
- Only one device can use this UART. Disconnect the BMS and the USB serial adapter.

# Analog throttle and brake (M365)

Hall throttle on PA6 (MCU pin 16), hall brake lever on PA7 (MCU pin 17). These are the phase A and B voltage inputs of the board, which this firmware does not use.

1. **Remove R19 and R21 (22k).** They connect the motor phases to these inputs. If they stay, the motor voltage is read as throttle and the motor can run away. Check with a multimeter that there is no 22k path left from PA6 and PA7 to the phase wires. The names come from the V2.1 schematic in `docs`, other board versions can differ.
2. Leave R34 and R35 (6k to ground) in place. Connect each signal through a 3.3k resistor. This turns 0.8-4.2V into about 0.5-2.7V. Never connect a 5V signal directly.
3. Supply the throttle and the brake lever from 5V and GND.
4. In VESC Tool set the app to "ADC" or "ADC and UART", control type "Current No Reverse Brake ADC", and calibrate start and end voltage for both inputs (about 0.7V and 2.6V).

Both inputs must be connected. Below 0.25V or above 3.0V on either one the motor is released. Without a brake lever, use the control type "Current": then only the throttle is checked, and there is no motor brake. After power on or a fault, the throttle works only after throttle and brake were released once.

# Protection of the power stage

- Over voltage: the PWM is switched off within 1 ms. The bus capacitors of the M365 are rated for 63V, so set `Maximum Input Voltage` a little above the full battery (48V for a 36V battery). The default is 56V. A bench supply cannot take back the energy of a braking motor, so do not brake hard with one.
- Over current: the PWM is switched off after 0.2 ms above `Absolute Maximum Current`, or at once above 90A (M365). This is done in software, the board has no hardware protection. After three over currents, one minute or less apart, the motor stays off until the controller is restarted.
- After a fault the motor starts again when the fault is gone, `Fault Stop Time` has passed and the wheel turns slower than 1000 ERPM. The throttle at the analog input must be released first.
- Writing a configuration switches the motor off. It starts again when the wheel is slow.
- A watchdog resets the controller when the program hangs.

# ESP32 test module

M365 connections :
![image](https://user-images.githubusercontent.com/11454444/146688619-c3bc8e6d-6884-4b1c-81d6-9ec456d1e41b.png)

Use ESP32 prototype board with and ESP32-devkit-c module :
![image](https://user-images.githubusercontent.com/11454444/146688428-d8978339-fab1-4a7b-a88f-305298b6b64f.png)

Use the code provided in the [serial-trottle-brake-esp32](/serial-trottle-brake-esp32) folder with Platform.io

# Error Code SESC (Smart ESC) in VESC Tool

Can read it in "VESC Terminal" (or others Serial Terminal)

- 0 = MC_NO_ERROR     (No error)
- 0= MC_NO_FAULTS     (No error)
- 1 = MC_FOC_DURATION (FOC rate to high)
- 2 = MC_OVER_VOLT    (Software over voltage)
- 4 = MC_UNDER_VOLT   (Software under voltage)
- 8 = MC_OVER_TEMP    (Software over temperature)
- 16 = MC_START_UP    (Startup failed)
- 32 = MC_SPEED_FDBK  (Speed feedback)
- 64 = MC_BREAK_IN    (Emergency input (Over current))
- 128 = MC_SW_ERROR

# Command available in VESCTool terminal

- help (see all available commands)
- adc  (M365: shows the throttle and brake voltage and why the throttle does nothing)
- hall  (M365: hall sensor counters since the last call, and the last motor fault)
- foc_openloop [current] [erpm]  (Exemple : foc_openloop 10 500)
- ... (lot of other commands)
