#ifndef motorCommand_h
#define motorCommand_h

#include <ArduinoJson.h>
#include <string.h>

/**
 * Parsing of the POST /api/motor request body. Pure logic without hardware access, so it can be
 * unit tested natively. The webserver executes the resulting command.
 *
 * Rules:
 *  - "enabled" (bool) is required, otherwise the request is invalid.
 *  - "action" (optional): stop / emergency_stop stop the motor, speed_up / speed_down change the
 *    speed by one step, keepalive only confirms that the remote control is still connected.
 *    With "enabled": false every request stops the motor.
 *  - Without "action": "enabled": true and "speed" > 0 sets the speed in percent (clamped to
 *    1..100), anything else stops the motor.
 *  - Invalid requests must not change the motor state.
 */
namespace motorcmd {

enum Kind { kInvalid, kStop, kSetSpeed, kStepUp, kStepDown, kKeepAlive };

struct Command {
  Kind kind = kInvalid;
  bool enabled = false;
  int speedPercent = 0;  // Only for kSetSpeed, 1..100
};

inline Command parse(const char* body) {
  Command cmd;
  JsonDocument doc;
  if (body == nullptr || deserializeJson(doc, body) || !doc.is<JsonObject>()) {
    return cmd;
  }
  if (!doc["enabled"].is<bool>()) {
    return cmd;
  }
  cmd.enabled = doc["enabled"].as<bool>();

  if (doc["action"].is<const char*>()) {
    const char* action = doc["action"].as<const char*>();
    if (strcmp(action, "stop") == 0 || strcmp(action, "emergency_stop") == 0) {
      cmd.kind = kStop;
    } else if (strcmp(action, "speed_up") == 0) {
      cmd.kind = cmd.enabled ? kStepUp : kStop;
    } else if (strcmp(action, "speed_down") == 0) {
      cmd.kind = cmd.enabled ? kStepDown : kStop;
    } else if (strcmp(action, "keepalive") == 0) {
      cmd.kind = cmd.enabled ? kKeepAlive : kStop;
    }
    return cmd;  // Unknown action stays kInvalid
  }
  if (!doc["action"].isNull()) {
    return cmd;  // action present but not a string
  }

  // ArduinoJson: '|' returns the default value if the key is missing or not a number
  // cppcheck-suppress badBitmaskCheck
  int speed = doc["speed"] | 0;
  if (cmd.enabled && speed > 0) {
    cmd.kind = kSetSpeed;
    cmd.speedPercent = speed > 100 ? 100 : speed;
  } else {
    cmd.kind = kStop;
  }
  return cmd;
}

// Percentage (1..100) to motor step (1..maxSteps).
inline int percentToStep(int percent, int maxSteps) {
  int step = (percent * maxSteps) / 100;
  if (step > maxSteps)
    step = maxSteps;
  if (step < 1)
    step = 1;
  return step;
}

}  // namespace motorcmd

#endif
