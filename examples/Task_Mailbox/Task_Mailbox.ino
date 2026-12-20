// Task_Mailbox: one task sends orders, another task carries them out.
//
// mailbox<int> keeps values in order (up to 8). send() never waits.
// receive() waits until something arrives - and while it waits, the
// other tasks keep running.
#include <vitas32.h>

#define GO_FORWARD 1
#define GO_BACK    2
#define TURN       3
#define STOP       4

mailbox<int> orders;
shared<int>  doing = STOP;

// the "brain": every press of SW A sends the next order
void brain() {
  static int next = GO_FORWARD;
  wait_sw_a(false);
  orders.send(next);
  next++;
  if (next > STOP) next = GO_FORWARD;
}

// the "body": waits for orders and does them one after another
void body() {
  int order = orders.receive();
  doing = order;
  if (order == GO_FORWARD) { fd(60); sleep(1000); }
  if (order == GO_BACK)    { bk(60); sleep(1000); }
  if (order == TURN)       { sr(60); sleep(500); }
  ao();
}

const char *name_of(int order) {
  switch (order) {
    case GO_FORWARD: return "FORWARD";
    case GO_BACK:    return "BACK";
    case TURN:       return "TURN";
    default:         return "STOP";
  }
}

void setup() {
  task(brain);
  task(body);
}

void loop() {
  oled.clear();
  oled.text(0, 0,  "press SW A");
  oled.text(0, 16, "doing  : %s", name_of(doing));
  oled.text(0, 30, "waiting: %d", orders.count());
  oled.show();
  sleep(100);
}
