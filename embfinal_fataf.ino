#include <Arduino.h>
#include <STM32FreeRTOS.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// ---------- Pin Definitions ----------
#define TRIG_PIN     PA8
#define ECHO_PIN     PB10
#define RAIN_PIN     PA0
#define RELAY_PIN    PA9
#define BUZZER_PIN   PB4
#define LED_GREEN    PB5
#define LED_YELLOW   PB3
#define LED_RED      PA10

// ---------- Thresholds (tune to your tank) ----------
#define TANK_HEIGHT_CM     30    // total depth from sensor to bottom
#define SAFE_LEVEL_CM      20    // water far from sensor = low level
#define WARNING_LEVEL_CM   10    // water getting high
#define DANGER_LEVEL_CM    5     // water very close to sensor = flood
#define RAIN_THRESHOLD     600   // lower analog value = more rain (module dependent)

// ---------- Shared variables ----------
volatile float  waterDistance = 0;   // cm from sensor to water
volatile int    rainValue     = 1023;
volatile bool   pumpState     = false;
volatile int    alertLevel    = 0;   // 0=safe,1=warn,2=danger

SemaphoreHandle_t dataMutex;

LiquidCrystal_I2C lcd(0x27, 16, 2);

// ---------- Helper: read ultrasonic ----------
float readDistanceCM() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  long duration = pulseIn(ECHO_PIN, HIGH, 30000); // 30ms timeout
  if (duration == 0) return TANK_HEIGHT_CM;       // no echo -> assume empty
  float dist = duration * 0.0343 / 2.0;
  if (dist > TANK_HEIGHT_CM) dist = TANK_HEIGHT_CM;
  return dist;
}

// ================== TASK 1: Water level sensing ==================
void TaskWaterLevel(void *pvParameters) {
  (void) pvParameters;
  for (;;) {
    float d = readDistanceCM();
    if (xSemaphoreTake(dataMutex, portMAX_DELAY) == pdTRUE) {
      waterDistance = d;
      xSemaphoreGive(dataMutex);
    }
    vTaskDelay(pdMS_TO_TICKS(500));
  }
}

// ================== TASK 2: Rain sensing ==================
void TaskRainSensor(void *pvParameters) {
  (void) pvParameters;
  for (;;) {
    int r = analogRead(RAIN_PIN);
    if (xSemaphoreTake(dataMutex, portMAX_DELAY) == pdTRUE) {
      rainValue = r;
      xSemaphoreGive(dataMutex);
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}

// ================== TASK 3: Decision & pump control ==================
void TaskControl(void *pvParameters) {
  (void) pvParameters;
  float d; int r;
  for (;;) {
    if (xSemaphoreTake(dataMutex, portMAX_DELAY) == pdTRUE) {
      d = waterDistance;
      r = rainValue;
      xSemaphoreGive(dataMutex);
    }

    bool raining = (r < RAIN_THRESHOLD);

    // Smaller distance = higher water level
    if (d <= DANGER_LEVEL_CM) {
      alertLevel = 2;
      pumpState = true;                           // FLOOD -> pump ON
    } else if (d <= WARNING_LEVEL_CM) {
      alertLevel = 1;
      pumpState = raining ? true : false;         // pump on if also raining
    } else {
      alertLevel = 0;
      pumpState = false;
    }

    // Drive relay (active LOW on most modules; flip if yours is active HIGH)
    digitalWrite(RELAY_PIN, pumpState ? LOW : HIGH);

    // Status LEDs
    digitalWrite(LED_GREEN,  alertLevel == 0);
    digitalWrite(LED_YELLOW, alertLevel == 1);
    digitalWrite(LED_RED,    alertLevel == 2);

    vTaskDelay(pdMS_TO_TICKS(300));
  }
}

// ================== TASK 4: Buzzer alert ==================
void TaskBuzzer(void *pvParameters) {
  (void) pvParameters;
  for (;;) {
    if (alertLevel == 2) {                 // fast beep
      digitalWrite(BUZZER_PIN, HIGH);
      vTaskDelay(pdMS_TO_TICKS(200));
      digitalWrite(BUZZER_PIN, LOW);
      vTaskDelay(pdMS_TO_TICKS(200));
    } else if (alertLevel == 1) {          // slow beep
      digitalWrite(BUZZER_PIN, HIGH);
      vTaskDelay(pdMS_TO_TICKS(150));
      digitalWrite(BUZZER_PIN, LOW);
      vTaskDelay(pdMS_TO_TICKS(850));
    } else {
      digitalWrite(BUZZER_PIN, LOW);
      vTaskDelay(pdMS_TO_TICKS(500));
    }
  }
}

// ================== TASK 5: Display / Serial ==================
void TaskDisplay(void *pvParameters) {
  (void) pvParameters;
  float d; int r; bool p; int a;
  for (;;) {
    if (xSemaphoreTake(dataMutex, portMAX_DELAY) == pdTRUE) {
      d = waterDistance; r = rainValue;
      p = pumpState;     a = alertLevel;
      xSemaphoreGive(dataMutex);
    }

    float levelCM = TANK_HEIGHT_CM - d;
    if (levelCM < 0) levelCM = 0;

    Serial.print("Level:"); Serial.print(levelCM,1);
    Serial.print("cm  Rain:"); Serial.print(r);
    Serial.print("  Pump:"); Serial.print(p ? "ON" : "OFF");
    Serial.print("  Status:");
    Serial.println(a == 2 ? "DANGER" : a == 1 ? "WARNING" : "SAFE");

    lcd.clear();
    lcd.setCursor(0,0);
    lcd.print("Lvl:"); lcd.print(levelCM,1); lcd.print("cm");
    lcd.setCursor(11,0);
    lcd.print(p ? "P:ON " : "P:OFF");
    lcd.setCursor(0,1);
    lcd.print(a == 2 ? "DANGER! FLOOD  " :
              a == 1 ? "WARNING Rising " :
                       "SAFE  No Flood ");

    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}

// ================== setup ==================
void setup() {
  Serial.begin(115200);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(RAIN_PIN, INPUT_ANALOG);
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(LED_GREEN, OUTPUT);
  pinMode(LED_YELLOW, OUTPUT);
  pinMode(LED_RED, OUTPUT);

  digitalWrite(RELAY_PIN, HIGH);   // pump OFF at boot (active-LOW relay)

  Wire.begin();
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0,0);
  lcd.print("Flood Monitor");
  lcd.setCursor(0,1);
  lcd.print("Starting...");
  delay(1500);

  dataMutex = xSemaphoreCreateMutex();

  xTaskCreate(TaskWaterLevel, "WaterLvl", 256, NULL, 2, NULL);
  xTaskCreate(TaskRainSensor, "Rain",     128, NULL, 1, NULL);
  xTaskCreate(TaskControl,    "Control",  256, NULL, 3, NULL);
  xTaskCreate(TaskBuzzer,     "Buzz",     128, NULL, 1, NULL);
  xTaskCreate(TaskDisplay,    "Disp",     256, NULL, 1, NULL);

  vTaskStartScheduler();
}

void loop() {
  // nothing - FreeRTOS scheduler runs everything
}
