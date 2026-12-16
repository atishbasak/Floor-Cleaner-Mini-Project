<div align="center">

<img src="assets/car-and-controller.jpg" alt="LoRa Robot Car and custom transmitter" width="92%"/>

# 🚗 LoRa Remote-Controlled Robot Car

### A home-built ESP32 robot with a custom long-range LoRa transmitter, obstacle avoidance, cliff detection and a live OLED dashboard.

![ESP32](https://img.shields.io/badge/MCU-ESP32-E7352C?style=for-the-badge&logo=espressif&logoColor=white)
![Arduino](https://img.shields.io/badge/Framework-Arduino-00979D?style=for-the-badge&logo=arduino&logoColor=white)
![C++](https://img.shields.io/badge/Language-C++-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)
![LoRa](https://img.shields.io/badge/Radio-LoRa%20433%20MHz-0A66C2?style=for-the-badge&logo=wifi&logoColor=white)
![Safety](https://img.shields.io/badge/Safety-Ultrasonic%20%2B%20IR%20Cliff-success?style=for-the-badge)
![Status](https://img.shields.io/badge/Status-Working%20prototype-brightgreen?style=for-the-badge)

[Overview](#-overview) •
[Architecture](#-system-architecture) •
[Hardware](#-hardware--tech-stack) •
[Pinouts](#-pin-mapping) •
[Firmware](#-firmware-deep-dive) •
[Setup](#-getting-started) •
[Roadmap](#-known-limitations--roadmap)

</div>

---

## 📖 Overview

This project is a **complete DIY robot-car ecosystem** built on low-cost **ESP32** boards. Rather than using a Bluetooth app or an off-the-shelf RC set, every layer is custom: a handheld LoRa transmitter, a LoRa receiver that regenerates a standard **PPM** stream, and a car controller that drives the motors with built-in safety logic.

| Layer | What it does |
|---|---|
| 🎮 **Transmitter** | Reads two joysticks + two switches, shows channels on a TFT, sends them over **LoRa 433 MHz** |
| 📡 **Receiver** | Receives packets on the car, applies a **failsafe**, and outputs a **6-channel PPM** signal |
| 🧠 **Car Controller** | Decodes PPM, reads obstacle / cliff sensors, drives two DC motors via an H-bridge, shows live data on an OLED |

### ✨ Highlights

- 📶 **Long-range LoRa link** (433 MHz, SF7, 250 kHz BW, CR 4/5) using a tiny **12-byte** packet
- 🔁 **Hardware-timer PPM generator** with a standard 22.5 ms frame
- 🛑 **Obstacle avoidance**: front and rear ultrasonic sensors stop the car under **25 cm**
- 🕳️ **Cliff / edge detection**: four IR sensors (front-left, front-right, back-left, back-right) stop the car at a drop-off
- 🔔 **Buzzer alert** whenever a safety stop blocks your command
- 🔐 **Arm switch** (CH5) and **signal-loss failsafe** (500 ms) on both the receiver and the car controller
- ⚡ **20 kHz PWM** motor control (silent, smooth), speed set by the throttle stick
- 🖥️ **Two live displays**: TFT on the transmitter, OLED on the car (arm state, signal, sticks, speed, distances)
- 🔋 Wi-Fi and Bluetooth **disabled** on all boards to reduce noise and power draw

---

## 📸 Gallery

<div align="center">

### The car with its custom transmitter
<img src="assets/car-and-controller.jpg" alt="Robot car and controller" width="85%"/>

<br/><br/>

| 🔝 Electronics, top view | 🔌 Wiring close-up |
|:---:|:---:|
| <img src="assets/car-electronics-topview.jpg" alt="Electronics top view" width="100%"/> | <img src="assets/car-wiring-closeup.jpg" alt="Wiring close-up" width="100%"/> |
| Receiver ESP32 + LoRa, car-controller board, 18650 battery pack, drive motors | Motor driver, regulators, sensor boards and the yellow gear motors |

</div>

---

## 🏗️ System Architecture

### 1️⃣ End-to-end signal chain

```mermaid
flowchart LR
    subgraph TX["🎮 TRANSMITTER (ESP32)"]
        J1["Joystick L<br/>CH1/CH2"] --> ADC
        J2["Joystick R<br/>CH3/CH4"] --> ADC
        SW["Switches<br/>CH5 Arm / CH6 Aux"] --> PKT
        ADC["12-bit ADC<br/>map → 1000-2000 µs"] --> PKT
        PKT["RCData packet<br/>6 × uint16 = 12 B"] --> LTX["LoRa SX127x<br/>433 MHz"]
        PKT --> TFT["ST7735 TFT"]
    end

    LTX -. "📡 LoRa SF7 / 250 kHz / CR4-5" .-> LRX

    subgraph RX["📡 RECEIVER (ESP32)"]
        LRX["LoRa SX127x"] --> PARSE["Validate<br/>size == 12 B"]
        PARSE --> FS{"Packet within<br/>500 ms?"}
        FS -- Yes --> BUF["ppmOut buffer"]
        FS -- No --> SAFE["FAILSAFE<br/>Thr low · Disarm"]
        SAFE --> BUF
        BUF --> TMR["HW timer ISR<br/>PPM generator"]
        PARSE --> OLEDR["OLED"]
    end

    TMR == "PPM 6-ch / 22.5 ms" ==> PPMIN

    subgraph CAR["🧠 CAR CONTROLLER (ESP32)"]
        PPMIN["PPM decoder<br/>GPIO34 ISR"] --> LOGIC
        US["2× Ultrasonic<br/>front / back"] --> LOGIC
        IR["4× IR cliff<br/>FL FR BL BR"] --> LOGIC
        LOGIC["Drive logic<br/>+ safety interlocks"] --> DRV
        LOGIC --> BUZ["Buzzer"]
        LOGIC --> OLEDC["OLED dashboard"]
        DRV["Dual H-bridge driver<br/>20 kHz PWM"]
    end

    DRV --> ML(("Left<br/>motor"))
    DRV --> MR(("Right<br/>motor"))
```

### 2️⃣ Car-controller decision flow

```mermaid
flowchart TD
    A([loop start]) --> B["Atomic copy of PPM → ppm[]"]
    B --> C["Read IR sensors · ultrasonic every 80 ms"]
    C --> D["speed = map(throttle 1000-2000 → 0-255)"]
    D --> E{"armed (CH5 &gt; 1500)<br/>AND signal &lt; 500 ms?"}
    E -- No --> STOP["Stop motors"]
    E -- Yes --> F{"Stick command?"}
    F -- "pitch &gt; 1600" --> G{"front &lt; 25 cm<br/>or front IR cliff?"}
    G -- Yes --> BZ["Stop + buzzer"]
    G -- No --> FWD["Forward"]
    F -- "pitch &lt; 1400" --> H{"back &lt; 25 cm<br/>or back IR cliff?"}
    H -- Yes --> BZ
    H -- No --> BWD["Backward"]
    F -- "roll &lt; 1400" --> L["Spin left"]
    F -- "roll &gt; 1600" --> R["Spin right"]
    F -- "centred" --> STOP
    STOP --> OLED["Update OLED · delay 10 ms"]
    BZ --> OLED
    FWD --> OLED
    BWD --> OLED
    L --> OLED
    R --> OLED
    OLED --> A
```

### 3️⃣ Safety layers

```mermaid
stateDiagram-v2
    [*] --> Disarmed
    Disarmed --> Armed: CH5 > 1500 and link OK
    Armed --> Disarmed: CH5 ≤ 1500
    Armed --> LinkLost: no LoRa packet > 500 ms (receiver)
    Armed --> LinkLost: no PPM frame > 500 ms (car controller)
    LinkLost --> Disarmed: motors stop
    Armed --> Blocked: obstacle < 25 cm or cliff detected
    Blocked --> Armed: path clear / reverse command
```

### 4️⃣ Drive mapping

| Stick input | Condition | Action | Safety check |
|---|---|---|---|
| Pitch up | CH2 > 1600 | **Forward** | Front ultrasonic ≥ 25 cm, front IR sensors clear |
| Pitch down | CH2 < 1400 | **Backward** | Rear ultrasonic ≥ 25 cm, rear IR sensors clear |
| Roll left | CH1 < 1400 | **Spin left** (tank turn) | none |
| Roll right | CH1 > 1600 | **Spin right** (tank turn) | none |
| Centre | otherwise | **Stop** | – |
| Throttle | CH3: 1000 → 2000 | Speed **0 → 255** (8-bit PWM) | – |
| Arm | CH5 > 1500 | Enables motors | Also needs a valid signal |

---

## 🧰 Hardware & Tech Stack

### 🛠️ Software stack

<div align="center">

![C++](https://img.shields.io/badge/C++-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)
![Arduino](https://img.shields.io/badge/Arduino%20Core%20for%20ESP32-00979D?style=for-the-badge&logo=arduino&logoColor=white)
![Espressif](https://img.shields.io/badge/ESP32%20Drivers-E7352C?style=for-the-badge&logo=espressif&logoColor=white)
![PlatformIO](https://img.shields.io/badge/PlatformIO-F5822A?style=for-the-badge&logo=platformio&logoColor=white)
![Git](https://img.shields.io/badge/Git-F05032?style=for-the-badge&logo=git&logoColor=white)
![GitHub](https://img.shields.io/badge/GitHub-181717?style=for-the-badge&logo=github&logoColor=white)

</div>

### 🔌 Hardware stack

<div align="center">

![ESP32](https://img.shields.io/badge/ESP32%20DevKit-E7352C?style=for-the-badge&logo=espressif&logoColor=white)
![LoRa](https://img.shields.io/badge/LoRa%20SX127x%20433MHz-0A66C2?style=for-the-badge)
![Motor Driver](https://img.shields.io/badge/Dual%20H--Bridge%20Driver-2E7D32?style=for-the-badge)
![Ultrasonic](https://img.shields.io/badge/HC--SR04%20Ultrasonic-6A1B9A?style=for-the-badge)
![IR](https://img.shields.io/badge/IR%20Cliff%20Sensors-AD1457?style=for-the-badge)
![HMC5883L](https://img.shields.io/badge/HMC5883L%20Compass-1565C0?style=for-the-badge)
![OLED](https://img.shields.io/badge/SSD1306%20OLED-000000?style=for-the-badge)
![TFT](https://img.shields.io/badge/ST7735%20TFT-37474F?style=for-the-badge)
![Li-ion](https://img.shields.io/badge/18650%20Li--ion-F9A825?style=for-the-badge)

</div>

### 📋 Bill of materials

| Subsystem | Component | Qty | Notes |
|---|---|:---:|---|
| **Chassis** | Plastic tub / bowl body | 1 | Houses all electronics |
| **Drive** | Yellow TT gear motors + wheels | 2 | Differential (tank-style) steering |
| **Motor driver** | Dual H-bridge module (PWMA/AIN1/AIN2, PWMB/BIN1/BIN2, STBY) | 1 | TB6612-style pinout |
| **Car controller** | ESP32 DevKit | 1 | Drive logic + safety |
| **Receiver** | ESP32 DevKit + LoRa SX127x 433 MHz + antenna | 1 | LoRa → PPM bridge |
| **Obstacle sensing** | HC-SR04 ultrasonic sensors | 2 | Front and back |
| **Cliff sensing** | IR reflective sensor modules | 4 | FL, FR, BL, BR |
| **Display** | SSD1306 128×64 OLED (I²C 0x3C) | 1 (car) + 1 (RX) | |
| **Compass** | HMC5883L | 1 | Initialised, reserved for heading features |
| **Alert** | Buzzer | 1 | Safety-stop tone |
| **Power** | 2 × 18650 Li-ion in a holder + regulator modules | – | Separate logic and motor rails |
| **Transmitter** | ESP32 + LoRa SX127x + ST7735 TFT + 2 joysticks + 2 switches | 1 | Li-ion powered, boost/buck + charger board |

---

## 📍 Pin Mapping

### 🎮 Transmitter

| Function | GPIO | Function | GPIO |
|---|:---:|---|:---:|
| Joystick CH1–CH4 (ADC) | 33 / 32 / 35 / 34 | LoRa CS / RST / DIO0 | 5 / 14 / 27 |
| Switch CH5 (Arm) | 25 (pull-up) | SPI SCK / MISO / MOSI | 18 / 19 / 23 |
| Switch CH6 (Aux) | 26 (pull-up) | TFT CS / DC / RST | 15 / 2 / 4 |

### 📡 Receiver

| Function | GPIO |
|---|:---:|
| LoRa CS / RST / DIO0 | 5 / 14 / 27 |
| SPI SCK / MISO / MOSI | 18 / 19 / 23 |
| OLED SDA / SCL (I²C 0x3C) | 21 / 22 |
| **PPM output → car controller** | **13** |

### 🧠 Car controller

| Function | GPIO | Function | GPIO |
|---|:---:|---|:---:|
| **PPM input** | 34 | Motor A: PWMA / AIN1 / AIN2 | 25 / 4 / 13 |
| OLED / compass SDA, SCL | 21, 22 | Motor B: PWMB / BIN1 / BIN2 | 14 / 26 / 27 |
| Buzzer | 33 | Driver standby (STBY) | 32 |
| IR front-left / front-right | 18 / 19 | Ultrasonic front TRIG / ECHO | 15 / 2 |
| IR back-left / back-right | 23 / 5 | Ultrasonic back TRIG / ECHO | 16 / 17 |

### 🔗 Inter-board wiring

```
RECEIVER ESP32  GPIO13 (PPM out) ──────────►  CAR ESP32  GPIO34 (PPM in)
RECEIVER ESP32  GND ───────────────────────────  CAR ESP32  GND   (common ground!)
```

---

## 🧩 Firmware Deep Dive

### 📁 Repository structure

```
.
├── Transmitter/
│   └── Transmitter_1.cpp     # Joysticks → LoRa packets + TFT
├── Receiver/
│   └── Receiver_1.cpp        # LoRa → PPM generator + failsafe
├── Car-Controller/
│   └── Car-COntroller.cpp    # PPM → safety checks → motors
├── assets/                   # Photos used in this README
└── README.md
```

### 🎮 `Transmitter_1.cpp`

- Reads 4 analog axes (12-bit ADC, 11 dB attenuation) with a dummy-read + 30 µs settle to avoid multiplexer cross-talk.
- Maps `0…4095 → 1000…2000 µs`; switches map to `1000 / 2000`.
- Sends a packed struct every **10 ms** target; TFT refreshes at 5 Hz.

```cpp
struct RCData {
  uint16_t ch[6];   // CH1 Roll · CH2 Pitch · CH3 Throttle · CH4 Yaw · CH5 Arm · CH6 Aux
};                  // 12 bytes on air
```

### 📡 `Receiver_1.cpp`

- Accepts only packets of **exactly `sizeof(RCData)`**; shows `LORA FAIL` on the OLED and halts if the radio doesn't start.
- Link is healthy if a packet arrived within **500 ms**, otherwise the failsafe latches:

| Channel | Failsafe |
|---|:---:|
| Roll / Pitch / Yaw | 1500 |
| Throttle | 1000 |
| CH5 Arm / CH6 Aux | 1000 (**disarmed**) |

- **PPM generator:** an ESP32 hardware timer (1 µs tick) toggles GPIO13 in an `IRAM_ATTR` ISR with 300 µs pulses and a 22.5 ms frame. The ISR only reads `ppmOut[]`, which the main loop updates in a critical section.

### 🧠 `Car-COntroller.cpp`

| Stage | What happens |
|---|---|
| **PPM decode** | Falling-edge ISR; gap > 3000 µs = frame sync; only pulses of 900–2100 µs are accepted; atomic copy to `ppm[]` |
| **Arming** | `armed = CH5 > 1500` and `signalOK = last PPM < 500 ms ago` |
| **Sensors** | Ultrasonic polled every 80 ms (5 ms echo timeout, no-echo reads as 400 cm); IR sensors read every loop |
| **Speed** | `map(throttle, 1000, 2000, 0, 255)` → 8-bit PWM at 20 kHz (LEDC channels 0 and 1) |
| **Safety** | Forward blocked by front < 25 cm or front IR; backward blocked by rear < 25 cm or rear IR; buzzer tone on block |
| **Steering** | Differential: left spin = left wheel back, right wheel forward (and vice versa) |
| **OLED** | `ARM`, `SIG`, `ROLL`, `PITCH`, `SPD`, front/back distance |

### 📊 Radio link parameters

| Parameter | Value |
|---|---|
| Frequency | 433 MHz |
| Spreading factor / Bandwidth / Coding rate | SF7 / 250 kHz / 4-5 |
| Payload | 12 bytes (6 × uint16) |
| Approx. airtime | ~20 ms per packet → roughly 40–50 updates/s |
| Failsafe timeout | 500 ms (receiver and car) |

> 💡 SF7 / 250 kHz favours **low latency**. Raise SF or lower BW for more range, changing it on **both** TX and RX.

---

## 🚀 Getting Started

### 1. Clone

```bash
git clone https://github.com/<your-username>/<your-repo>.git
cd <your-repo>
```

### 2. Install libraries

| Library | Used by |
|---|---|
| `LoRa` by Sandeep Mistry | Transmitter, Receiver |
| `Adafruit GFX Library` | all |
| `Adafruit ST7735 and ST7789 Library` | Transmitter |
| `Adafruit SSD1306` | Receiver, Car |
| `Adafruit HMC5883 Unified` + `Adafruit Unified Sensor` | Car |

**Board support:** *esp32 by Espressif* **v2.x**. The code uses the 2.x APIs `timerBegin(0, 80, true)` (receiver) and `ledcSetup` / `ledcAttachPin` (car). Core 3.x changed both. Also note that `tone()` / `noTone()` (buzzer) may need an extra library such as *ESP32Tone* on core 2.x, depending on your version.

### 3. Flash the three boards

| File | Board |
|---|---|
| `Transmitter_1.cpp` | Transmitter ESP32 |
| `Receiver_1.cpp` | Receiver ESP32 (on the car) |
| `Car-COntroller.cpp` | Car-controller ESP32 (on the car) |

(Rename to `.ino` for Arduino IDE, or place in `src/` for PlatformIO.)

```ini
[env:esp32dev]
platform  = espressif32@^6
board     = esp32dev
framework = arduino
monitor_speed = 115200
```

### 4. Bring-up checklist ✅

1. 🛞 **Lift the car** so the wheels are off the ground for the first test.
2. 🔌 Power the transmitter: the TFT should show `TX ACTIVE` and live `CH1…CH6`.
3. 📡 Power the car: the receiver OLED should show `SIG: OK`, the car OLED `SIG: OK`.
4. 🔐 Flip the CH5 switch high to arm (`ARM: YES`).
5. 🕹️ Push the stick forward/back/left/right and check wheel directions; swap a motor's two wires if one runs backwards.
6. 🖐️ Put your hand in front of each ultrasonic sensor: motors must stop and the buzzer sound at < 25 cm.
7. 🕳️ Test each IR sensor over a table edge and confirm the stop logic.
8. ❌ Switch the transmitter off: the car must stop within ~0.5 s.

---

## 🔭 Known Limitations & Roadmap

**Things worth checking / fixing**

- [ ] **IR polarity:** the code treats `HIGH` as "cliff". Most IR modules output `LOW` when they *see* a surface, so `HIGH` = no surface, but verify on your modules and invert if needed.
- [ ] **Turning has no safety checks:** left/right spins ignore obstacles and cliffs.
- [ ] **Ultrasonic range:** the 5 ms `pulseIn` timeout limits detection to roughly 85 cm; a timeout is treated as "400 cm / clear".
- [ ] **Blocking reads:** `pulseIn` can stall the loop for up to ~10 ms per cycle; consider non-blocking (interrupt-based) ultrasonic reads.
- [ ] **Throttle doubles as speed:** with a spring-centred joystick, throttle sits near mid-scale, so top speed is ~50 %; add a dedicated speed control or scaling.
- [ ] **Joystick calibration:** add centre trim and deadband (idle values sit near 1468, not 1500).
- [ ] **Strapping pins:** GPIO 2 and 15 (ultrasonic) are ESP32 strapping pins; avoid them if boot problems appear.

**Feature ideas**

- [ ] 🧭 Use the already-initialised **HMC5883L compass** for heading hold and straight-line driving
- [ ] 📲 Two-way LoRa telemetry (battery, distances) back to the transmitter TFT
- [ ] 🔋 Battery-voltage monitor and low-battery failsafe
- [ ] 🤖 Autonomous mode (wall-following / obstacle avoidance) toggled by CH6
- [ ] 🧱 Custom PCB to replace the hand-wired perfboards

---

## 🧪 Debugging tips

| Symptom | Likely cause |
|---|---|
| Receiver shows `LORA FAIL` | Wrong CS/RST/DIO0 pin, loose SPI wire or no 3.3 V on the module |
| Receiver `SIG: LOST` | Missing antenna or TX/RX radio settings differ |
| Car shows `SIG: LOST` | PPM wire not on GPIO34, or **no common ground** between boards |
| Motors never move | Not armed (CH5), `STBY` not high, or motor power rail off |
| Car stops with buzzer | Obstacle < 25 cm or IR sensor reading "cliff", check sensor polarity |
| Car pulls to one side | Motor mismatch; add per-motor speed trim |
| Random resets when motors start | Voltage dip: separate the motor and logic supplies, add bulk capacitance |

---

## 🤝 Contributing

Issues and pull requests are welcome, especially for autonomous modes, telemetry and sensor handling.

1. Fork the repo
2. `git checkout -b feature/amazing-idea`
3. `git commit -m "Add amazing idea"`
4. Push and open a Pull Request

---

## 📜 License

Distributed under the **MIT License**. See `LICENSE` for details.

---

<div align="center">

### 👨‍💻 Author

**Your Name**
[GitHub](https://github.com/<your-username>) · [LinkedIn](https://linkedin.com/in/<your-handle>)

*If this project helped you, please ⭐ the repo!*

<img src="assets/car-electronics-topview.jpg" alt="Robot car electronics" width="45%"/>

**Built with ❤️, solder, and a lot of jumper wires.**

</div>
