#include "BlinkSequence.h"

BlinkSequence::BlinkSequence(Blinker& blinker, long (*durationFunction)(char), long pauseDuration)
    : blinker(blinker),
      sequence(""),
      startNextBeepAt(0),
      pauseDuration(pauseDuration),
      sequenceIndex(0),
      durationFunction(durationFunction) {}

void BlinkSequence::loop() {
  if (millis() >= startNextBeepAt && sequenceIndex < sequence.length()) {
    char action = sequence.charAt(sequenceIndex++);
    long duration = durationFunction(action);
    if (duration > 0) {
      blinker.blink(duration);
    }
    startNextBeepAt = millis() + duration + this->pauseDuration;
  }
}

void BlinkSequence::blink(String newSequence) {
  sequence = newSequence;
  sequenceIndex = 0;
  startNextBeepAt = millis();
}

bool BlinkSequence::isBlinking() {
  return sequenceIndex < sequence.length() || blinker.isBlinking();
}
