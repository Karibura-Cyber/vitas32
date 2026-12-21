# vitas32
Robot helper library for ESP32-S3 (N8R8): motors, servos, analog/digital inputs, switch A, an SSD1306 I2C OLED,
and easy multitasking on both CPU cores.

## Install
Easiest: install "NHK Board by NightHawk Robotics" in Boards Manager and pick
Tools > Board > NHK Board > Vitas32. This library and its examples come with it
(File > Examples > vitas32), and Flash 8MB, PSRAM OPI and USB CDC On Boot are already set.

Without the board package: Sketch > Include Library > Add .ZIP Library... > select vitas32.zip, then use
ESP32S3 Dev Module, Flash 8MB, PSRAM OPI, USB CDC On Boot: Enabled (for Serial over USB).

## Pins (edit in src/vitas32.h)
- Motors 1-4: GPIO 11/12, 13/14, 15/16, 17/18
- Servos 1-5: GPIO 38, 39, 40, 47, 48
- Analog 1-8: GPIO 1-8
- SW A: GPIO 0 (BOOT)
- OLED I2C: SDA = GPIO 10, SCL = GPIO 21, address 0x3C

You can also override OLED settings in your sketch before the include:
    #define VITAS_OLED_H 32      // 128x32 display
    #define VITAS_OLED_ADDR 0x3D
    #include <vitas32.h>

## Functions
motor(ch, speed) servo(ch, angle) sw_a() wait_sw_a() analog(ch) digital(ch)
fd bk sl sr tl tr fd2 bk2 ao   (channels 1-2)
FD BK SL SR TL TR FD2 BK2 AO   (channels 1-4)

wait_sw_a()        shows "VITAS32 / Press SW A" on the OLED, waits for the button, then clears the screen
wait_sw_a(false)   only waits; use it when another task is drawing on the screen

## OLED
oled.text(x, y, "format %d", value)   printf-style, '\n' = new line
oled.textCenter(y, "format", ...)
oled.textSize(1..8)    oled.color(1|0|2)
oled.clear()  oled.show()
oled.pixel(x,y)  line(x0,y0,x1,y1)  rect(x,y,w,h)  fillRect(x,y,w,h)
oled.circle(cx,cy,r)  fillCircle(cx,cy,r)  bar(x,y,w,h,value,max)
oled.invert(bool)  contrast(0-255)  flip(bool)  power(bool)

## Multitasking (do many things at once, on both cores)
A task is just a function. `task(name)` starts it and it repeats forever by
itself, exactly like `loop()`. Every task has its own `sleep()`, so a long
sleep in one task never slows down the others.

    void wave()  { servo(1, 30); sleep(400); servo(1, 150); sleep(400); }
    void drive() { fd(60); sleep(1500); bk(60); sleep(1500); }

    void setup() {
      task(wave);        // runs on any free core
      task(drive, 1);    // runs on core 1
    }
    void loop() { }      // loop() is a task too - use it or leave it empty

### Starting and controlling tasks
    task(fn)                 start fn on any core
    task(fn, core)           core 0 or 1
    task(fn, core, prio)     priority 1 (normal) .. 5 (more important)
    task_stop(fn)            end it                  task(fn) starts it again
    task_pause(fn)           freeze it               task_resume(fn) carries on
    task_running(fn)         true while it runs
    task_list()              print all tasks to Serial (call Serial.begin first)
    core_id()                0 or 1: which core runs this code

`task_stop()` and `task_pause()` finish the task's current round straight away
(its sleeps are skipped) and only return once the task has really stopped.
So in `task_stop(drive); ao();` the `ao()` always wins - the motors stay off.
A task may also stop itself: `task_stop(drive);` inside `drive()`.

### Steady timing
    void control() {
      ...read sensors, set motors...
      every(10);             // put at the end: runs exactly every 10 ms
    }

### Sharing variables between tasks
    shared<int>  speed = 0;      // use like a normal variable:
    shared<bool> running = false;
    speed = 50;  speed += 5;  speed++;  if (running) fd(speed);
    oled.text(0, 0, "%d", speed);           // oled.text understands shared values
    Serial.printf("%d\n", speed.get());     // other printf functions need .get()

### Sending messages between tasks
    mailbox<int> orders;          // keeps up to 8 values in order (mailbox<int> orders(20) for 20)
    orders.send(3);               // never waits; if full, the oldest value is dropped
    int o = orders.receive();     // waits until a value arrives
    if (orders.receive(o, 500))   // waits at most 500 ms
    if (orders.check(o))          // only if one is waiting right now
    orders.count()   orders.clear()

### Protecting a group of steps
    lock();
    ...only one task at a time runs this part...
    unlock();

### Rules of thumb
- Don't write `while (true)` inside a task: the function already repeats.
- Use `sleep()` (not `delay()`) inside tasks so stop/pause react at once.
- A task that never sleeps still works: the library lets other tasks
  (and the watchdog) breathe for 1 ms every 50 ms.
- Let one task draw the screen. `oled.show()` is safe from any task, but if
  two tasks draw at the same time their pictures get mixed.
- Only plain functions or lambdas without captures: `task([]{ ... });`
- Each task gets 8 KB of stack; avoid big local arrays (make them global),
  or `#define VITAS_TASK_STACK 16384` before `#include <vitas32.h>`.
- Up to 16 tasks (`#define VITAS_MAX_TASKS 24` for more).

Examples: Task_Basic, Task_Shared, Task_Mailbox, Task_Pause_Resume, Task_Dual_Core.

## Upload without a cable (no shared WiFi needed)
Both ways make the board show up by itself when you scan - no router, no home WiFi.

Bluetooth (`#include <vitas_ota.h>`, `ble_ota()`): example BLE_OTA.

WiFi hotspot: built in - `#include <vitas32.h>` is enough, nothing to call. On every boot the board
makes its own WiFi network "VITAS32-xxxx". Join it, then pick Tools > Port > Network ports in
Arduino IDE and press Upload (or open http://192.168.4.1 and upload the .bin). Faster than
Bluetooth. Every program with vitas32.h has it, so the next upload is wireless too.
Example WiFi_OTA.

    #define VITAS_WIFI_NAME     "Robot1"     // optional, before #include <vitas32.h>
    #define VITAS_WIFI_PASSWORD "12345678"   // optional, 8+ characters
    #define VITAS_WIFI_OTA_AUTO 0            // turn WiFi upload off
    wifi_ota_busy()  wifi_ota_clients()  wifi_ota_percent()  wifi_ota_name()

Both need a partition scheme with OTA (e.g. "8M with spiffs (3MB APP/1.5MB SPIFFS)").
