# Smart Flood Monitoring and Alert System

An STM32-based flood monitoring and early-warning system built on FreeRTOS. The system continuously tracks water level and rainfall intensity, drives a pump automatically when levels rise, and reports status through LEDs, a buzzer, and an I2C LCD.

## How It Works

- An ultrasonic sensor (`TRIG_PIN` / `ECHO_PIN`) measures the distance from the sensor to the water surface, which is converted into a water level reading against a configurable tank height.
- An analog rain sensor (`RAIN_PIN`) reports rainfall intensity.
- Based on the water level, the system classifies the situation into three states: **Safe**, **Warning**, or **Danger**.
- A relay-controlled pump (`RELAY_PIN`) is switched on automatically in the Danger state, and also in the Warning state if rain is detected.
- Status LEDs (green/yellow/red), a buzzer with different beep patterns per alert level, and a 16x2 I2C LCD provide real-time feedback. Status is also printed over Serial.

## Architecture

The firmware uses STM32FreeRTOS to split work into five concurrent tasks synchronized with a mutex over shared sensor state:

| Task | Responsibility |
| :--- | :--- |
| `TaskWaterLevel` | Reads the ultrasonic sensor and updates the water distance |
| `TaskRainSensor` | Reads the analog rain sensor |
| `TaskControl` | Applies threshold logic, sets alert level, and drives the pump relay and LEDs |
| `TaskBuzzer` | Sounds the buzzer with a pattern that matches the current alert level |
| `TaskDisplay` | Prints status to Serial and updates the LCD |

## Hardware

- STM32 microcontroller (Arduino core + STM32FreeRTOS)
- Ultrasonic distance sensor (e.g. HC-SR04)
- Analog rain sensor module
- Relay module driving a water pump
- Buzzer
- 3 status LEDs (green / yellow / red)
- 16x2 I2C LCD (LiquidCrystal_I2C, address `0x27`)

### Pin Mapping

| Signal | Pin |
| :--- | :--- |
| Ultrasonic Trigger | PA8 |
| Ultrasonic Echo | PB10 |
| Rain Sensor | PA0 |
| Pump Relay | PA9 |
| Buzzer | PB4 |
| LED Green | PB5 |
| LED Yellow | PB3 |
| LED Red | PA10 |

## Thresholds

Distances are measured from the sensor down to the water surface, so a smaller distance means a higher water level. All values are defined at the top of `embfinal_fataf.ino` and should be tuned to the physical tank:

- `TANK_HEIGHT_CM` — total depth from sensor to tank bottom
- `SAFE_LEVEL_CM` / `WARNING_LEVEL_CM` / `DANGER_LEVEL_CM` — distance thresholds for each alert state
- `RAIN_THRESHOLD` — analog reading below which rain is considered detected

## Setup

1. Install the Arduino STM32 core and the **STM32FreeRTOS** and **LiquidCrystal_I2C** libraries via the Arduino Library Manager.
2. Wire the components according to the pin mapping above.
3. Open `embfinal_fataf.ino` in the Arduino IDE, select the correct STM32 board, and upload.
4. Monitor status over Serial at 115200 baud, or read the LCD directly.

## License

MIT
