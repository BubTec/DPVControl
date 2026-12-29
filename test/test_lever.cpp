#include <unity.h>
#include "../src/leverLogic.h"

// Same algorithm as ClickButton::Update() of marcobrianza/ClickButton 1.1.0 (active-low lever),
// with time and lever level passed in instead of millis() and digitalRead().
struct ClickButtonModel {
  int clicks = 0;
  bool depressed = false;
  long debounceTime = 20;
  long multiclickTime = 600;  // As set in buttonSetup()
  long longClickTime = 1000;

  bool pressed = false;
  long now = 0;

  void Update() {
    bool btnState = pressed;
    if (btnState != lastState_) {
      lastBounceTime_ = now;
    }
    if (now - lastBounceTime_ > debounceTime && btnState != depressed) {
      depressed = btnState;
      if (depressed) {
        clickCount_++;
      }
    }
    lastState_ = btnState;
    if (!depressed && (now - lastBounceTime_) > multiclickTime) {
      clicks = clickCount_;
      clickCount_ = 0;
    }
    if (depressed && (now - lastBounceTime_ > longClickTime)) {
      clicks = 0 - clickCount_;
      clickCount_ = 0;
    }
  }

 private:
  bool lastState_ = false;
  long lastBounceTime_ = 0;
  int clickCount_ = 0;
};

// Runs the loop in 1 ms steps; returns how many iterations saw `clicks == wanted`.
template <typename Step>
static int loopFor(ClickButtonModel& b, long ms, int wanted, Step step) {
  int seen = 0;
  for (long i = 0; i < ms; i++) {
    b.now++;
    step(b);
    if (b.clicks == wanted) {
      seen++;
    }
  }
  return seen;
}

// Two clicks, then the lever is pressed again right after the double click was reported.
template <typename Step>
static int doubleClickThenHold(Step step) {
  ClickButtonModel b;
  for (int click = 0; click < 2; click++) {
    b.pressed = true;
    loopFor(b, 100, 2, step);
    b.pressed = false;
    loopFor(b, 150, 2, step);
  }
  int reports = 0;
  while (reports == 0 && b.now < 5000) {  // Released until the double click is reported
    reports += loopFor(b, 1, 2, step);
  }
  b.pressed = true;  // Next loop iteration: the rider holds the lever to drive
  return reports + loopFor(b, 800, 2, step);
}

void test_lever_library_keeps_stale_clicks_while_pressed_again() {
  // Documents the library behaviour that caused repeated actions (speed up in every loop)
  int seen = doubleClickThenHold([](ClickButtonModel& b) { b.Update(); });
  TEST_ASSERT_GREATER_THAN(1, seen);
}

void test_lever_update_reports_double_click_once() {
  int seen = doubleClickThenHold([](ClickButtonModel& b) { lever::update(b); });
  TEST_ASSERT_EQUAL(1, seen);
}

void test_lever_update_keeps_single_report_when_released() {
  ClickButtonModel b;
  auto step = [](ClickButtonModel& m) { lever::update(m); };
  for (int click = 0; click < 3; click++) {
    b.pressed = true;
    loopFor(b, 100, 3, step);
    b.pressed = false;
    loopFor(b, 150, 3, step);
  }
  TEST_ASSERT_EQUAL(1, loopFor(b, 2000, 3, step));
}

void test_lever_update_reports_long_click_once() {
  // Double click and hold (turbo) is reported as -3 once
  ClickButtonModel b;
  auto step = [](ClickButtonModel& m) { lever::update(m); };
  for (int click = 0; click < 2; click++) {
    b.pressed = true;
    loopFor(b, 100, -3, step);
    b.pressed = false;
    loopFor(b, 150, -3, step);
  }
  b.pressed = true;
  TEST_ASSERT_EQUAL(1, loopFor(b, 2000, -3, step));
}

void runLeverTests() {
  RUN_TEST(test_lever_library_keeps_stale_clicks_while_pressed_again);
  RUN_TEST(test_lever_update_reports_double_click_once);
  RUN_TEST(test_lever_update_keeps_single_report_when_released);
  RUN_TEST(test_lever_update_reports_long_click_once);
}
