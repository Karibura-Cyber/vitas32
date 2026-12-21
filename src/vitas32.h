// vitas32.h  -  robot helper library for ESP32-S3 (N8R8)
// Arduino-ESP32 core 2.x and 3.x
// Multitasking on both cores: see vitas_task.h  (task(), shared<>, mailbox<>, every())
#ifndef VITAS32_H
#define VITAS32_H

#include <Arduino.h>
#include <Wire.h>
#include "driver/gpio.h"
#include "esp_timer.h"
#include "vitas_task.h"

// ======================= PIN CONFIG (EDIT THESE) =======================
// Safe on N8R8: 1-18, 21, 38-42, 47, 48.  Avoid: 19/20 (USB), 26-37 (flash/PSRAM)
// Motor channels 1-4: {pinA, pinB}  (H-bridge, 2 pins per motor)
static const uint8_t VITAS_MOTOR_PINS[4][2] = {
  {11, 12},   // motor 1
  {13, 14},   // motor 2
  {15, 16},   // motor 3
  {17, 18}    // motor 4
};

static const uint8_t VITAS_SERVO_PINS[5] = {38, 39, 40, 47, 48};  // servo 1-5
static const uint8_t VITAS_ADC_PINS[8]   = {1, 2, 3, 4, 5, 6, 7, 8}; // ADC1 ch 1-8
static const uint8_t VITAS_SW_A_PIN      = 41;      // BOOT button, active LOW
static const int     VITAS_DIGITAL_THRESHOLD = 2048; // 0-4095
static const int     VITAS_POT_PIN       = 9;

// OLED SSD1306 (I2C).  GPIO 8/9 are not used for I2C here because 8 is ADC channel 8.
#ifndef VITAS_OLED_SDA
#define VITAS_OLED_SDA  10
#endif
#ifndef VITAS_OLED_SCL
#define VITAS_OLED_SCL  21
#endif
#ifndef VITAS_OLED_ADDR
#define VITAS_OLED_ADDR 0x3C    // some modules use 0x3D
#endif
#ifndef VITAS_OLED_H
#define VITAS_OLED_H    64      // 64 for 128x64, 32 for 128x32
#endif
// ======================================================================

#include "vitas_oled.h"

#define VITAS_MOTOR_FREQ 1000
#define VITAS_MOTOR_RES  8          // duty 0-255
#define VITAS_SERVO_SLOT_US 4000    // 5 slots x 4 ms = 20 ms frame

// ---- LEDC wrappers for Arduino-ESP32 core 2.x and 3.x ----
static inline void _vitas_pwmAttach(uint8_t pin, uint8_t ch) {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  (void)ch; ledcAttach(pin, VITAS_MOTOR_FREQ, VITAS_MOTOR_RES);
#else
  ledcSetup(ch, VITAS_MOTOR_FREQ, VITAS_MOTOR_RES); ledcAttachPin(pin, ch);
#endif
}
static inline void _vitas_pwmWrite(uint8_t pin, uint8_t ch, uint32_t duty) {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  (void)ch; ledcWrite(pin, duty);
#else
  (void)pin; ledcWrite(ch, duty);
#endif
}

// ---- Software-multiplexed servos (one timer drives all 5) ----
static volatile uint16_t _vs_us[5] = {0, 0, 0, 0, 0};   // 0 = no pulse
static esp_timer_handle_t _vs_timer = nullptr;
static uint8_t _vs_slot = 0;
static bool _vs_high = false;

static void _vs_cb(void *arg) {
  (void)arg;
  uint16_t us = _vs_us[_vs_slot];
  if (!_vs_high) {
    if (us > 0) {
      gpio_set_level((gpio_num_t)VITAS_SERVO_PINS[_vs_slot], 1);
      _vs_high = true;
      esp_timer_start_once(_vs_timer, us);
      return;
    }
    _vs_slot = (_vs_slot + 1) % 5;
    esp_timer_start_once(_vs_timer, VITAS_SERVO_SLOT_US);
  } else {
    gpio_set_level((gpio_num_t)VITAS_SERVO_PINS[_vs_slot], 0);
    _vs_high = false;
    _vs_slot = (_vs_slot + 1) % 5;
    esp_timer_start_once(_vs_timer, VITAS_SERVO_SLOT_US - us);
  }
}

// ---- lazy init: runs automatically on first use ----
static inline void _vitas_init() {
  // safe when several tasks (on both cores) use the hardware at the same moment
  static volatile uint8_t state = 0;          // 0 = not started, 1 = starting, 2 = ready
  if (state == 2) return;
  static portMUX_TYPE m = portMUX_INITIALIZER_UNLOCKED;
  bool mine = false;
  portENTER_CRITICAL(&m);
  if (state == 0) { state = 1; mine = true; }
  portEXIT_CRITICAL(&m);
  if (!mine) { while (state != 2) delay(1); return; }

  for (int i = 0; i < 4; i++) {
    _vitas_pwmAttach(VITAS_MOTOR_PINS[i][0], i * 2);
    _vitas_pwmAttach(VITAS_MOTOR_PINS[i][1], i * 2 + 1);
    _vitas_pwmWrite(VITAS_MOTOR_PINS[i][0], i * 2, 0);
    _vitas_pwmWrite(VITAS_MOTOR_PINS[i][1], i * 2 + 1, 0);
  }

  for (int i = 0; i < 5; i++) {
    pinMode(VITAS_SERVO_PINS[i], OUTPUT);
    digitalWrite(VITAS_SERVO_PINS[i], LOW);
  }
  esp_timer_create_args_t args = {};
  args.callback = _vs_cb;
  args.name = "vitas_servo";
  esp_timer_create(&args, &_vs_timer);
  esp_timer_start_once(_vs_timer, 100);

  pinMode(VITAS_SW_A_PIN, INPUT);
  pinMode(VITAS_POT_PIN, INPUT);
  analogReadResolution(12);
  state = 2;
}

// ============================ BASIC ============================
// true while an OTA upload runs: every motor() call is forced to 0
inline volatile bool &_vitas_motor_hold() { static volatile bool h = false; return h; }

static inline void motor(int channel, int speed) {
  _vitas_init();
  if (channel < 1 || channel > 4) return;
  if (_vitas_motor_hold()) speed = 0;
  speed = constrain(speed, -100, 100);
  int i = channel - 1;
  uint32_t duty = map(abs(speed), 0, 100, 0, 255);
  uint8_t pa = VITAS_MOTOR_PINS[i][0], pb = VITAS_MOTOR_PINS[i][1];
  if (speed > 0) {
    _vitas_pwmWrite(pa, i * 2, duty);
    _vitas_pwmWrite(pb, i * 2 + 1, 0);
  } else if (speed < 0) {
    _vitas_pwmWrite(pa, i * 2, 0);
    _vitas_pwmWrite(pb, i * 2 + 1, duty);
  } else {
    _vitas_pwmWrite(pa, i * 2, 0);
    _vitas_pwmWrite(pb, i * 2 + 1, 0);
  }
}

static inline void servo(int channel, int angle) {
  _vitas_init();
  if (channel < 1 || channel > 5) return;
  angle = constrain(angle, 0, 180);
  _vs_us[channel - 1] = map(angle, 0, 180, 500, 2500);
}

static inline bool sw_a() {
  _vitas_init();
  return digitalRead(VITAS_SW_A_PIN) == LOW;
}

// Raw analog value: 0 to 4095
static inline int pot() {
  _vitas_init();
  return analogRead(VITAS_POT_PIN);
}

// Analog value mapped to outMin..outMax
static inline int pot(int outMin, int outMax) {
  return map(pot(), 0, 4095, outMin, outMax);
}

// Shows "VITAS32 / Press SW A", waits for press + release, then clears the screen.
// wait_sw_a(false) waits without touching the screen (use it when another task draws).
static inline void wait_sw_a(bool screen = true) {
  if (screen) {
    lock();
    oled.clear();
    oled.textSize(2);
    oled.textCenter(14, "VITAS32");
    oled.textSize(1);
    oled.textCenter(40, "Press SW A");
    oled.show();
    unlock();
  }
  while (!sw_a()) delay(5);   // wait for press
  delay(30);                  // debounce
  while (sw_a()) delay(5);    // wait for release
  delay(30);
  if (screen) {
    lock();
    oled.clear();
    oled.show();              // show() is needed, clear() alone only clears the buffer
    unlock();
  }
}

static inline int analog(int channel) {
  _vitas_init();
  if (channel < 1 || channel > 8) return 0;
  return analogRead(VITAS_ADC_PINS[channel - 1]);
}

static inline int digital(int channel) {
  return analog(channel) > VITAS_DIGITAL_THRESHOLD ? 1 : 0;
}

// ===================== 2-CHANNEL MOTOR (ch1, ch2) =====================
static inline void fd2(int s1, int s2) { motor(1, s1);  motor(2, s2); }
static inline void bk2(int s1, int s2) { motor(1, -s1); motor(2, -s2); }
static inline void fd(int s)  { fd2(s, s); }
static inline void bk(int s)  { bk2(s, s); }
static inline void sl(int s)  { motor(1, -s); motor(2,  s); }
static inline void sr(int s)  { motor(1,  s); motor(2, -s); }
static inline void tr(int s)  { motor(1,  0); motor(2,  s); }
static inline void tl(int s)  { motor(1,  s); motor(2,  0); }
static inline void ao()       { motor(1, 0);  motor(2, 0); }

// ===================== 4-CHANNEL MOTOR (ch1-ch4) =====================
static inline void FD2(int s1, int s2) { motor(1, s1);  motor(2, s1);  motor(3, s2);  motor(4, s2); }
static inline void BK2(int s1, int s2) { motor(1, -s1); motor(2, -s1); motor(3, -s2); motor(4, -s2); }
static inline void FD(int s)  { FD2(s, s); }
static inline void BK(int s)  { BK2(s, s); }
static inline void SL(int s)  { motor(1, -s); motor(2, -s); motor(3,  s); motor(4,  s); }
static inline void SR(int s)  { motor(1,  s); motor(2,  s); motor(3, -s); motor(4, -s); }
static inline void TL(int s)  { motor(1,  0); motor(2,  0); motor(3,  s); motor(4,  s); }
static inline void TR(int s)  { motor(1,  s); motor(2,  s); motor(3,  0); motor(4,  0); }
static inline void AO()       { for (int i = 1; i <= 4; i++) motor(i, 0); }

// ============================ sleep() ============================
#ifdef sleep
#undef sleep
#endif
// sleep(ms) = delay(ms), and inside a task() it also ends early when the task is stopped/paused
#define sleep(ms) _vitas_sleep(ms)

// ===================== wireless upload (WiFi OTA) =====================
// On by default: every program that includes vitas32.h makes the hotspot VITAS32-xxxx and the
// Arduino IDE network port, so the next upload can be wireless.  See vitas_wifi_ota.h.
// Before #include <vitas32.h>:
//   #define VITAS_WIFI_NAME     "Robot1"     // own name
//   #define VITAS_WIFI_PASSWORD "12345678"   // password, 8+ characters
//   #define VITAS_WIFI_OTA_AUTO 0            // turn it off (no WiFi, smaller program)
#ifndef VITAS_WIFI_OTA_AUTO
#define VITAS_WIFI_OTA_AUTO 1
#endif
#if VITAS_WIFI_OTA_AUTO
#include "vitas_wifi_ota.h"
#endif

#endif // VITAS32_H
