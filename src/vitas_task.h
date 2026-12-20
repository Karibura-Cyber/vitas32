// vitas_task.h - easy multitasking on both ESP32 cores (built on FreeRTOS)
//
//   void blink() {              // a task is just a function...
//     motor(1, 50); sleep(500);
//     motor(1, 0);  sleep(500);
//   }                           // ...that repeats forever, like loop()
//
//   void setup() {
//     task(blink);              // start it (any free core)
//     task(screen, 0);          // start another one on core 0
//   }
//
// Functions
//   task(fn)  task(fn, core)  task(fn, core, priority)   start fn as a task
//   task_stop(fn)  task_pause(fn)  task_resume(fn)        control it by name
//   task_running(fn)                                      true if it is running
//   every(ms)          run a task at a steady rate (put at the end of the task)
//   sleep(ms)          wait without blocking other tasks
//   shared<int> x;     a variable that many tasks can use safely
//   mailbox<int> box;  send values from one task to another
//   lock(); unlock();  protect a group of statements
//   task_list();       print all tasks to Serial
//   core_id();         which core is running this code (0 or 1)
#ifndef VITAS_TASK_H
#define VITAS_TASK_H

#include <Arduino.h>
#include <stdarg.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"

// ---------------- settings (define before #include <vitas32.h> to change) ----------------
#ifndef VITAS_MAX_TASKS
#define VITAS_MAX_TASKS   16      // how many task() functions can run at once
#endif
#ifndef VITAS_TASK_STACK
#define VITAS_TASK_STACK  8192    // stack bytes per task (printf/oled.text need ~2 KB)
#endif
#ifndef VITAS_TASK_REST_MS
#define VITAS_TASK_REST_MS 50     // a busy task rests 1 ms this often, so the watchdog stays happy
#endif
#ifndef VITAS_STOP_WAIT_MS
#define VITAS_STOP_WAIT_MS 2000   // task_stop()/task_pause() wait at most this long for the task
#endif

#define ANY_CORE -1

// ======================================================================
//  internal state  (inline functions with static locals = one copy for
//  the whole program, even if vitas32.h is included in several files)
// ======================================================================
struct _VitasTask {
  void (*fn)();
  TaskHandle_t volatile handle;
  char name[16];
  int8_t core;
  uint8_t prio;
  volatile bool stopReq, pauseReq, paused, ending;
  TickType_t lastRest;      // last time the task let others run
  TickType_t everyLast;     // timing for every()
  bool everyOn;
  uint32_t rounds;          // how many times fn() has run
};

inline _VitasTask *_vt_table() {
  static _VitasTask t[VITAS_MAX_TASKS];
  return t;
}
inline portMUX_TYPE *_vt_mux() {
  static portMUX_TYPE m = portMUX_INITIALIZER_UNLOCKED;
  return &m;
}

// the task entry for the code that is running right now (nullptr in loop()/setup())
inline _VitasTask *_vt_self() {
  TaskHandle_t me = xTaskGetCurrentTaskHandle();
  _VitasTask *t = _vt_table();
  for (int i = 0; i < VITAS_MAX_TASKS; i++)
    if (t[i].fn && t[i].handle == me) return &t[i];
  return nullptr;
}
inline _VitasTask *_vt_find(void (*fn)()) {
  _VitasTask *t = _vt_table();
  for (int i = 0; i < VITAS_MAX_TASKS; i++)
    if (t[i].fn == fn && !t[i].ending) return &t[i];
  return nullptr;
}
// true when the current task has been asked to stop or pause (sleeps end early)
inline bool _vt_should_leave(_VitasTask *t) {
  return t && (t->stopReq || t->pauseReq);
}

// Wait 'ticks', but wake up early if this task is asked to stop/pause.
inline void _vt_wait_ticks(_VitasTask *t, TickType_t ticks) {
  if (!t) { vTaskDelay(ticks); return; }
  TickType_t start = xTaskGetTickCount();
  while (!_vt_should_leave(t)) {
    TickType_t gone = xTaskGetTickCount() - start;
    if (gone >= ticks) break;
    ulTaskNotifyTake(pdTRUE, ticks - gone);
  }
  t->lastRest = xTaskGetTickCount();
}

// every task() runs inside this loop
inline void _vt_runner(void *arg) {
  _VitasTask *t = (_VitasTask *)arg;
  portENTER_CRITICAL(_vt_mux());
  t->handle = xTaskGetCurrentTaskHandle();
  portEXIT_CRITICAL(_vt_mux());
  t->lastRest = xTaskGetTickCount();
  for (;;) {
    portENTER_CRITICAL(_vt_mux());
    bool quit = t->stopReq;
    if (quit) t->ending = true;
    portEXIT_CRITICAL(_vt_mux());
    if (quit) break;

    if (t->pauseReq) {                       // parked until task_resume()/task_stop()
      t->paused = true;
      while (t->pauseReq && !t->stopReq) ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100));
      t->paused = false;
      t->everyOn = false;                    // restart every() timing after a pause
      t->lastRest = xTaskGetTickCount();
      continue;
    }

    t->fn();                                 // one round of the user's function
    t->rounds++;

    // Busy tasks that never sleep would starve the idle task and trigger the
    // watchdog reset. Give the CPU away for 1 ms now and then.
    if (xTaskGetTickCount() - t->lastRest >= pdMS_TO_TICKS(VITAS_TASK_REST_MS)) {
      vTaskDelay(1);
      t->lastRest = xTaskGetTickCount();
    }
  }
  portENTER_CRITICAL(_vt_mux());
  t->fn = nullptr;
  t->handle = nullptr;
  portEXIT_CRITICAL(_vt_mux());
  vTaskDelete(NULL);
}

// "blink, 0, 2" -> "blink";  lambdas -> "task3"
inline void _vt_make_name(char *out, const char *text, int index) {
  while (*text == ' ') text++;
  if (*text == '[') { snprintf(out, 16, "task%d", index + 1); return; }
  int n = 0;
  while (text[n] && text[n] != ',' && text[n] != ' ' && text[n] != ')' && n < 15) { out[n] = text[n]; n++; }
  out[n] = 0;
  if (n == 0) snprintf(out, 16, "task%d", index + 1);
}

inline bool _vitas_task(const char *text, void (*fn)(), int core = ANY_CORE, int priority = 1) {
  if (!fn) return false;
#if portNUM_PROCESSORS < 2
  core = ANY_CORE;
#endif
  if (core != 0 && core != 1) core = ANY_CORE;
  priority = constrain(priority, 1, configMAX_PRIORITIES - 2);

  _VitasTask *t = nullptr;
  portENTER_CRITICAL(_vt_mux());
  _VitasTask *old = _vt_find(fn);
  if (old) {                                 // already started: make sure it runs
    old->stopReq = false;
    old->pauseReq = false;
  } else {
    _VitasTask *tab = _vt_table();
    for (int i = 0; i < VITAS_MAX_TASKS; i++)
      if (!tab[i].fn) { t = &tab[i]; break; }
    if (t) {                                 // reserve the slot
      memset(t, 0, sizeof(*t));
      t->fn = fn;
      t->core = core;
      t->prio = priority;
      _vt_make_name(t->name, text, (int)(t - tab));
    }
  }
  portEXIT_CRITICAL(_vt_mux());

  if (old) { if (old->handle) xTaskNotifyGive(old->handle); return true; }
  if (!t) {
    Serial.printf("[vitas32] too many tasks (max %d), '%s' not started\n", VITAS_MAX_TASKS, text);
    return false;
  }
  TaskHandle_t h = nullptr;
  BaseType_t ok = xTaskCreatePinnedToCore(_vt_runner, t->name, VITAS_TASK_STACK, t,
                                          priority, &h,
                                          core == ANY_CORE ? tskNO_AFFINITY : core);
  if (ok != pdPASS) {
    Serial.printf("[vitas32] not enough memory to start task '%s'\n", t->name);
    portENTER_CRITICAL(_vt_mux());
    t->fn = nullptr;
    portEXIT_CRITICAL(_vt_mux());
    return false;
  }
  portENTER_CRITICAL(_vt_mux());
  if (t->fn == fn && !t->handle) t->handle = h;   // (the task may already have set it)
  portEXIT_CRITICAL(_vt_mux());
  return true;
}
// task(fn) / task(fn, core) / task(fn, core, priority)
// (a macro so the task gets its function's name for task_list() and error messages)
#define task(...) _vitas_task(#__VA_ARGS__, __VA_ARGS__)

// Wait until task 't' (handle h) ends or parks itself. Not used on yourself.
inline bool _vt_wait_for(_VitasTask *t, TaskHandle_t h, bool forPause) {
  uint32_t start = millis();
  while (millis() - start < VITAS_STOP_WAIT_MS) {
    if (t->handle != h) return true;                 // ended
    if (forPause && t->paused) return true;          // parked
    xTaskNotifyGive(h);                              // wake it if it sleeps
    vTaskDelay(1);
  }
  return false;
}

// Stop a task. Its current round finishes right away (sleeps inside it are
// skipped), then it ends.  Returns when it has really ended, so code after
// task_stop() is guaranteed to run after the task's last line.
inline bool task_stop(void (*fn)()) {
  portENTER_CRITICAL(_vt_mux());
  _VitasTask *t = _vt_find(fn);
  TaskHandle_t h = t ? t->handle : nullptr;
  if (t) t->stopReq = true;
  portEXIT_CRITICAL(_vt_mux());
  if (!t || !h) return false;
  xTaskNotifyGive(h);
  if (h == xTaskGetCurrentTaskHandle()) return true;  // stopping myself: ends after this round
  return _vt_wait_for(t, h, false);
}

// Pause a task (same "finish the round now" rule as task_stop). task_resume() starts it again.
inline bool task_pause(void (*fn)()) {
  portENTER_CRITICAL(_vt_mux());
  _VitasTask *t = _vt_find(fn);
  TaskHandle_t h = t ? t->handle : nullptr;
  if (t) t->pauseReq = true;
  portEXIT_CRITICAL(_vt_mux());
  if (!t || !h) return false;
  xTaskNotifyGive(h);
  if (h == xTaskGetCurrentTaskHandle()) return true;
  return _vt_wait_for(t, h, true);
}

inline bool task_resume(void (*fn)()) {
  portENTER_CRITICAL(_vt_mux());
  _VitasTask *t = _vt_find(fn);
  TaskHandle_t h = t ? t->handle : nullptr;
  if (t) t->pauseReq = false;
  portEXIT_CRITICAL(_vt_mux());
  if (!t || !h) return false;
  xTaskNotifyGive(h);
  return true;
}

// true while the task exists and is not paused or stopping
inline bool task_running(void (*fn)()) {
  portENTER_CRITICAL(_vt_mux());
  _VitasTask *t = _vt_find(fn);
  bool r = t && !t->stopReq && !t->pauseReq && !t->paused;
  portEXIT_CRITICAL(_vt_mux());
  return r;
}

// which core is running this code (0 or 1)
inline int core_id() { return (int)xPortGetCoreID(); }

// sleep(ms): inside a task it ends early when task_stop()/task_pause() is called
inline void _vitas_sleep(uint32_t ms) {
  _VitasTask *t = _vt_self();
  if (!t) { delay(ms); return; }
  if (ms == 0) { taskYIELD(); return; }
  _vt_wait_ticks(t, pdMS_TO_TICKS(ms));
}

// every(ms): put it at the END of a task (or loop) to run it exactly every 'ms',
// no matter how long the code itself took.  If the code is too slow, it just
// carries on without waiting.
inline void every(uint32_t ms) {
  static TickType_t loopLast = 0;          // used when called from loop()
  static bool loopOn = false;
  _VitasTask *t = _vt_self();
  TickType_t *last = t ? &t->everyLast : &loopLast;
  bool *on = t ? &t->everyOn : &loopOn;
  TickType_t period = pdMS_TO_TICKS(ms);
  TickType_t now = xTaskGetTickCount();
  if (!*on || now - *last >= period) {     // first time, or running late: no waiting
    *on = true;
    *last = now;
    return;
  }
  TickType_t wake = *last + period;
  *last = wake;
  _vt_wait_ticks(t, wake - now);
}

// ======================================================================
//  lock() / unlock()  -  only one task at a time runs the code between them
//    lock();
//    oled.clear(); oled.text(0, 0, "hi"); oled.show();
//    unlock();
// ======================================================================
inline SemaphoreHandle_t _vt_lock_handle() {
  static SemaphoreHandle_t h = nullptr;
  if (!h) {
    SemaphoreHandle_t n = xSemaphoreCreateRecursiveMutex();
    portENTER_CRITICAL(_vt_mux());
    if (!h) { h = n; n = nullptr; }
    portEXIT_CRITICAL(_vt_mux());
    if (n) vSemaphoreDelete(n);
  }
  return h;
}
inline void lock()   { xSemaphoreTakeRecursive(_vt_lock_handle(), portMAX_DELAY); }
inline void unlock() { xSemaphoreGiveRecursive(_vt_lock_handle()); }

// ======================================================================
//  shared<T>  -  a variable that several tasks (on both cores) can use safely
//    shared<int> speed = 0;
//    speed = 50;   speed += 10;   speed++;   int s = speed;
//    oled.text(0, 0, "%d", speed);         // oled.text understands shared values
//    Serial.printf("%d\n", speed.get());   // other printf functions need .get()
// ======================================================================
template <typename T>
class shared {
public:
  shared() : _v() { init(); }
  shared(const T &v) : _v(v) { init(); }
  shared(const shared &o) : _v(o.get()) { init(); }

  T get() const { portENTER_CRITICAL(&_m); T c = _v; portEXIT_CRITICAL(&_m); return c; }
  void set(const T &v) { portENTER_CRITICAL(&_m); _v = v; portEXIT_CRITICAL(&_m); }
  operator T() const { return get(); }

  shared &operator=(const T &v) { set(v); return *this; }
  shared &operator=(const shared &o) { set(o.get()); return *this; }
  T operator+=(const T &v) { portENTER_CRITICAL(&_m); T r = (_v = _v + v); portEXIT_CRITICAL(&_m); return r; }
  T operator-=(const T &v) { portENTER_CRITICAL(&_m); T r = (_v = _v - v); portEXIT_CRITICAL(&_m); return r; }
  T operator*=(const T &v) { portENTER_CRITICAL(&_m); T r = (_v = _v * v); portEXIT_CRITICAL(&_m); return r; }
  T operator/=(const T &v) { portENTER_CRITICAL(&_m); T r = (_v = _v / v); portEXIT_CRITICAL(&_m); return r; }
  T operator++()    { return *this += T(1); }
  T operator--()    { return *this -= T(1); }
  T operator++(int) { portENTER_CRITICAL(&_m); T r = _v; _v = _v + T(1); portEXIT_CRITICAL(&_m); return r; }
  T operator--(int) { portENTER_CRITICAL(&_m); T r = _v; _v = _v - T(1); portEXIT_CRITICAL(&_m); return r; }

private:
  mutable portMUX_TYPE _m;
  T _v;
  void init() { portMUX_TYPE u = portMUX_INITIALIZER_UNLOCKED; _m = u; }
};

// helpers so oled.text(0, 0, "%d", speed) works when speed is a shared<int>
template <typename T> inline T _vt_arg(const shared<T> &s) { return s.get(); }
template <typename T> inline const T &_vt_arg(const T &x) { return x; }
inline void _vt_fmt(char *buf, size_t n, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, n, fmt, ap);
  va_end(ap);
}

// ======================================================================
//  mailbox<T>  -  pass values from one task to another, in order
//    mailbox<int> cmd;          // holds up to 8 values  (mailbox<int> cmd(20); for 20)
//    cmd.send(3);               // never waits; if full, the oldest value is dropped
//    int c = cmd.receive();     // waits until a value arrives
//    if (cmd.receive(c, 500))   // waits up to 500 ms
//    if (cmd.check(c))          // takes a value only if one is there (no waiting)
// ======================================================================
template <typename T>
class mailbox {
public:
  explicit mailbox(int size = 8) : _size(size < 1 ? 1 : size), _q(nullptr) {}

  // returns false if an old value had to be dropped to make room
  bool send(const T &v) {
    QueueHandle_t q = queue();
    if (!q) return false;
    if (xQueueSend(q, &v, 0) == pdTRUE) return true;
    T junk;
    xQueueReceive(q, &junk, 0);              // full: drop the oldest
    xQueueSend(q, &v, 0);
    return false;
  }
  // wait until a value arrives (inside a task, task_stop/task_pause end the wait and T() is returned)
  T receive() {
    T v = T();
    receive(v, 0xFFFFFFFF);
    return v;
  }
  // wait up to 'ms' milliseconds; true if a value was received
  bool receive(T &out, uint32_t ms) {
    QueueHandle_t q = queue();
    if (!q) return false;
    _VitasTask *t = _vt_self();
    uint32_t start = millis();
    for (;;) {
      uint32_t gone = millis() - start;
      if (ms != 0xFFFFFFFF && gone >= ms) return xQueueReceive(q, &out, 0) == pdTRUE;
      uint32_t step = 50;
      if (ms != 0xFFFFFFFF && ms - gone < step) step = ms - gone;
      TickType_t ticks = pdMS_TO_TICKS(step);
      if (xQueueReceive(q, &out, ticks ? ticks : 1) == pdTRUE) {
        if (t) t->lastRest = xTaskGetTickCount();
        return true;
      }
      if (t) t->lastRest = xTaskGetTickCount();
      if (_vt_should_leave(t)) return false;
    }
  }
  bool check(T &out) { QueueHandle_t q = queue(); return q && xQueueReceive(q, &out, 0) == pdTRUE; }
  int  count()       { QueueHandle_t q = queue(); return q ? (int)uxQueueMessagesWaiting(q) : 0; }
  void clear()       { QueueHandle_t q = queue(); if (q) xQueueReset(q); }

private:
  int _size;
  QueueHandle_t volatile _q;
  mailbox(const mailbox &);                  // a mailbox cannot be copied
  mailbox &operator=(const mailbox &);
  QueueHandle_t queue() {                    // created on first use
    if (!_q) {
      QueueHandle_t n = xQueueCreate(_size, sizeof(T));
      portENTER_CRITICAL(_vt_mux());
      if (!_q) { _q = n; n = nullptr; }
      portEXIT_CRITICAL(_vt_mux());
      if (n) vQueueDelete(n);
    }
    return _q;
  }
};

// ======================================================================
//  task_list()  -  print every task to Serial (remember Serial.begin(115200))
// ======================================================================
inline void task_list() {
  _VitasTask *t = _vt_table();
  Serial.printf("--- tasks (this code runs on core %d) ---\n", core_id());
  Serial.printf("%-15s %-5s %-4s %-7s %10s %10s\n", "name", "core", "prio", "state", "rounds", "stack free");
  int n = 0;
  for (int i = 0; i < VITAS_MAX_TASKS; i++) {
    if (!t[i].fn || !t[i].handle) continue;
    const char *st = t[i].stopReq ? "stop" : (t[i].paused ? "paused" : (t[i].pauseReq ? "pausing" : "run"));
    char c[6];
    if (t[i].core < 0) strcpy(c, "any"); else snprintf(c, sizeof(c), "%d", t[i].core);
    Serial.printf("%-15s %-5s %-4d %-7s %10lu %10u\n", t[i].name, c, t[i].prio, st,
                  (unsigned long)t[i].rounds, (unsigned)uxTaskGetStackHighWaterMark(t[i].handle));
    n++;
  }
  if (!n) Serial.println("(no tasks)");
  Serial.printf("free memory: %u bytes\n", (unsigned)ESP.getFreeHeap());
}

#endif // VITAS_TASK_H
