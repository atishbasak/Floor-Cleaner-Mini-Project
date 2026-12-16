#include <Wire.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_bt.h>
#include <esp_bt_main.h>

#include <Adafruit_HMC5883_U.h>
#include <Adafruit_SSD1306.h>


/*  WIFI + BT OFF  */

void disableWiFiAndBT() {

  WiFi.disconnect(true);

  WiFi.mode(WIFI_OFF);

  esp_wifi_stop();

  esp_wifi_deinit();

  btStop();

  esp_bt_controller_disable();

  esp_bt_controller_deinit();
}


/*  PINS  */

/* ---------- PPM ---------- */

#define PPM_PIN 34

/* ---------- MOTOR DRIVER ---------- */

#define PWMA 25
#define AIN1 4
#define AIN2 13

#define PWMB 14
#define BIN1 26
#define BIN2 27

#define STBY 32

/* ---------- BUZZER ---------- */

#define BUZZER_PIN 33

/* ---------- IR SENSORS ---------- */

#define IR_FRONT_LEFT   18
#define IR_FRONT_RIGHT  19

#define IR_BACK_LEFT    23
#define IR_BACK_RIGHT   5

/* ---------- ULTRASONIC ---------- */

#define TRIG_FRONT 15
#define ECHO_FRONT 2

#define TRIG_BACK 16
#define ECHO_BACK 17


/*  OLED  */

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64

Adafruit_SSD1306 display(
  SCREEN_WIDTH,
  SCREEN_HEIGHT,
  &Wire,
  -1
);


/*  COMPASS  */

Adafruit_HMC5883_Unified mag =
  Adafruit_HMC5883_Unified(12345);


/*  PPM  */

#define PPM_CHANNELS 6
#define PPM_SYNC_GAP 3000

#define CH_ROLL      0
#define CH_PITCH     1
#define CH_THROTTLE  2
#define CH_YAW       3
#define CH_ARM       4

volatile uint16_t ppmISR[PPM_CHANNELS] = {
  1500,
  1500,
  1000,
  1500,
  1000,
  1000
};

volatile uint8_t ppmIndex = 0;

volatile uint32_t lastEdge = 0;

volatile uint32_t lastPPMTime = 0;

uint16_t ppm[PPM_CHANNELS];

/*  STATE  */

bool armed = false;


/*  PWM  */

#define PWM_FREQ 20000
#define PWM_RES  8


/*  ULTRASONIC  */

long frontDist = 100;
long backDist  = 100;

uint32_t lastUltra = 0;


/*  PPM ISR  */

void IRAM_ATTR ppmISRHandler() {

  uint32_t now = micros();

  uint32_t pulse = now - lastEdge;

  lastEdge = now;

  if (pulse > PPM_SYNC_GAP) {

    ppmIndex = 0;

    lastPPMTime = millis();
  }

  else {

    if (
      pulse >= 900 &&
      pulse <= 2100 &&
      ppmIndex < PPM_CHANNELS
    ) {

      ppmISR[ppmIndex++] = pulse;
    }
  }
}


/*  MOTOR  */

void setMotorSpeed(int leftSpd, int rightSpd) {

  ledcWrite(0, leftSpd);

  ledcWrite(1, rightSpd);
}

void stopMotors() {

  setMotorSpeed(0, 0);
}

void moveForward(int spd) {

  digitalWrite(AIN1, HIGH);
  digitalWrite(AIN2, LOW);

  digitalWrite(BIN1, HIGH);
  digitalWrite(BIN2, LOW);

  setMotorSpeed(spd, spd);
}

void moveBackward(int spd) {

  digitalWrite(AIN1, LOW);
  digitalWrite(AIN2, HIGH);

  digitalWrite(BIN1, LOW);
  digitalWrite(BIN2, HIGH);

  setMotorSpeed(spd, spd);
}

void turnLeft(int spd) {

  digitalWrite(AIN1, LOW);
  digitalWrite(AIN2, HIGH);

  digitalWrite(BIN1, HIGH);
  digitalWrite(BIN2, LOW);

  setMotorSpeed(spd, spd);
}

void turnRight(int spd) {

  digitalWrite(AIN1, HIGH);
  digitalWrite(AIN2, LOW);

  digitalWrite(BIN1, LOW);
  digitalWrite(BIN2, HIGH);

  setMotorSpeed(spd, spd);
}

/*  ULTRASONIC  */
long readUltrasonic(
  int trigPin,
  int echoPin
) {

  digitalWrite(trigPin, LOW);

  delayMicroseconds(2);

  digitalWrite(trigPin, HIGH);

  delayMicroseconds(10);

  digitalWrite(trigPin, LOW);

  long duration =
    pulseIn(
      echoPin,
      HIGH,
      5000
    );

  long distance =
    duration * 0.034 / 2;

  if (distance <= 0)
    distance = 400;

  return distance;
}

/*  SETUP  */

void setup() {

  Serial.begin(115200);

  disableWiFiAndBT();

  setCpuFrequencyMhz(240);

  /* ---------- I2C ---------- */

  Wire.begin(21, 22);

  Wire.setClock(100000);

  /* ---------- OLED ---------- */

  if (!display.begin(
        SSD1306_SWITCHCAPVCC,
        0x3C
      )) {

    while (1);
  }

  display.clearDisplay();

  display.setTextSize(1);

  display.setTextColor(SSD1306_WHITE);

  display.setCursor(0,0);

  display.println("CAR READY");

  display.display();

  delay(1000);

  /* ---------- COMPASS ---------- */

  mag.begin();

  /* ---------- PPM ---------- */

  pinMode(PPM_PIN, INPUT);

  attachInterrupt(
    digitalPinToInterrupt(PPM_PIN),
    ppmISRHandler,
    FALLING
  );

  /* ---------- MOTOR ---------- */

  pinMode(AIN1, OUTPUT);
  pinMode(AIN2, OUTPUT);

  pinMode(BIN1, OUTPUT);
  pinMode(BIN2, OUTPUT);

  pinMode(STBY, OUTPUT);

  digitalWrite(STBY, HIGH);

  ledcSetup(0, PWM_FREQ, PWM_RES);
  ledcAttachPin(PWMA, 0);

  ledcSetup(1, PWM_FREQ, PWM_RES);
  ledcAttachPin(PWMB, 1);

  /* ---------- BUZZER ---------- */

  pinMode(BUZZER_PIN, OUTPUT);

  /* ---------- IR ---------- */

  pinMode(IR_FRONT_LEFT, INPUT);
  pinMode(IR_FRONT_RIGHT, INPUT);

  pinMode(IR_BACK_LEFT, INPUT);
  pinMode(IR_BACK_RIGHT, INPUT);

  /* ---------- ULTRASONIC ---------- */

  pinMode(TRIG_FRONT, OUTPUT);
  pinMode(ECHO_FRONT, INPUT);

  pinMode(TRIG_BACK, OUTPUT);
  pinMode(ECHO_BACK, INPUT);

  stopMotors();
}

/* LOOP */

void loop() {

  /* ---------- SAFE PPM COPY ---------- */

  noInterrupts();

  for (int i = 0; i < PPM_CHANNELS; i++) {

    ppm[i] = ppmISR[i];
  }

  interrupts();

  /* ---------- CHANNELS ---------- */

  uint16_t roll     = ppm[CH_ROLL];

  uint16_t pitch    = ppm[CH_PITCH];

  uint16_t throttle = ppm[CH_THROTTLE];

  armed = ppm[CH_ARM] > 1500;

  bool signalOK =
    (millis() - lastPPMTime) < 500;

  /* ---------- IR ---------- */

  bool cliffFrontLeft =
    digitalRead(IR_FRONT_LEFT);

  bool cliffFrontRight =
    digitalRead(IR_FRONT_RIGHT);

  bool cliffBackLeft =
    digitalRead(IR_BACK_LEFT);

  bool cliffBackRight =
    digitalRead(IR_BACK_RIGHT);

  /* ---------- ULTRASONIC ---------- */

  if (millis() - lastUltra > 80) {

    lastUltra = millis();

    frontDist =
      readUltrasonic(
        TRIG_FRONT,
        ECHO_FRONT
      );

    backDist =
      readUltrasonic(
        TRIG_BACK,
        ECHO_BACK
      );
  }

  /* ---------- SPEED ---------- */

  int speedVal =
    map(
      throttle,
      1000,
      2000,
      0,
      255
    );

  /* ---------- SAFETY ---------- */

  if (!armed || !signalOK) {

    stopMotors();
  }

  else {

    /*  FORWARD  */

    if (pitch > 1600) {

      if (
        frontDist < 25 ||
        cliffFrontLeft ||
        cliffFrontRight
      ) {

        stopMotors();

        tone(BUZZER_PIN, 1000);
      }

      else {

        noTone(BUZZER_PIN);

        moveForward(speedVal);
      }
    }

    /*  BACKWARD */

    else if (pitch < 1400) {

      if (
        backDist < 25 ||
        cliffBackLeft ||
        cliffBackRight
      ) {

        stopMotors();

        tone(BUZZER_PIN, 1000);
      }

      else {

        noTone(BUZZER_PIN);

        moveBackward(speedVal);
      }
    }

    /*  LEFT  */

    else if (roll < 1400) {

      turnLeft(speedVal);

      noTone(BUZZER_PIN);
    }

    /*  RIGHT  */

    else if (roll > 1600) {

      turnRight(speedVal);

      noTone(BUZZER_PIN);
    }

    else {

      stopMotors();

      noTone(BUZZER_PIN);
    }
  }

  /* OLED */

  display.clearDisplay();

  display.setTextSize(1);

  display.setTextColor(SSD1306_WHITE);

  display.setCursor(0,0);

  display.print("ARM: ");

  display.println(
    armed ? "YES" : "NO"
  );

  display.setCursor(0,10);

  display.print("SIG: ");

  display.println(
    signalOK ? "OK" : "LOST"
  );

  display.setCursor(0,20);

  display.print("ROLL: ");

  display.println(roll);

  display.setCursor(0,30);

  display.print("PITCH:");

  display.println(pitch);

  display.setCursor(0,40);

  display.print("SPD: ");

  display.println(speedVal);

  display.setCursor(0,50);

  display.print("F:");

  display.print(frontDist);

  display.print(" B:");

  display.println(backDist);

  display.display();

  delay(10);
}