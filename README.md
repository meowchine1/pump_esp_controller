# Industrial Hydraulic System Controller

Embedded control and HMI subsystem for a high-pressure hydraulic equipment platform.

The project is a part of an industrial electro-hydraulic system designed for controlling a high-performance hydraulic unit with an electric drive.

The system combines an ESP32-based operator interface with an STM32-based motor control subsystem, providing real-time monitoring, configuration, and control of the equipment.

## System Overview

The control architecture is divided into two layers:

### High-level controller (ESP32)

Responsible for:

- Operator interface
- Equipment configuration
- Status visualization
- User interaction
- Communication with external services
- Firmware updates and device management

### Real-time motor controller (STM32)

Responsible for:

- PMSM motor control
- Real-time control algorithms
- Current and speed regulation
- Protection mechanisms
- Low-level actuator control

             Touchscreen HMI
                   |
                   |
                ESP32
                   |
      Motor Control Communication
                   |
                   |
                STM32
                   |
                   |
          PMSM Motor Drive
                   |
                   |
         Hydraulic Power Unit

  
## ESP32 HMI Features

The ESP32 firmware provides a graphical operator interface based on LVGL.

Implemented functionality:

- Touchscreen control panel
- Pump and motor status monitoring
- Calibration procedures
- Configuration screens
- Wi-Fi connectivity
- BLE communication
- OTA firmware update mechanism
- Remote device management

## User Interface

The graphical interface includes:

- Main operation screen
- Pump control screen
- Calibration interface
- Network configuration
- Access settings
- System information pages

The UI is designed for interaction with industrial equipment and provides real-time feedback from the control system.

## Communication

The ESP32 communicates with the motor controller using a dedicated motor control protocol.

Implemented communication features:

- Command exchange between controllers
- Status monitoring
- Parameter configuration
- Device synchronization

## Remote Management

The system supports remote maintenance capabilities:

- Firmware distribution
- Device configuration
- Remote status monitoring
- Cloud integration

Implemented using:

- HTTP communication
- OTA updates
- ThingsBoard platform integration


## Technologies

### Embedded Software

- ESP32
- STM32
- C
- ESP-IDF
- FreeRTOS
- LVGL

### Interfaces and Protocols

- Custom motor control protocol
- Wi-Fi
- BLE
- HTTP API

### Development Tools

- CMake
- Git
- Embedded debugging tools


## Project Role

This repository contains the embedded software part responsible for the operator interface and communication layer of the industrial hydraulic control system.
