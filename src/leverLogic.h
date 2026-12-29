#pragma once

// Lever input helpers without hardware access (testable natively).
namespace lever {

// ClickButton sets `clicks` in the Update() that detects the click pattern, but clears it
// only in a later Update() in which the lever is released and stable for multiclickTime.
// When the lever is pressed again right after the report, the old count stays for up to
// longClickTime and the action (speed up, lamp, ...) would run in every loop iteration.
// Clearing it before each Update() makes `clicks` valid for exactly one loop iteration.
template <typename Button>
void update(Button& button) {
  button.clicks = 0;
  button.Update();
}

}  // namespace lever
