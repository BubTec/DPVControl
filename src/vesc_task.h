#ifndef VESC_TASK_H
#define VESC_TASK_H

#include <Arduino.h>
#include "vescLinkLogic.h"
#include "vescProtocol.h"

typedef vescproto::Values VescData;

// Start the VESC communication task
void startVescTask();

// Thread-safe access to VESC data
VescData getVescData();

// Motor loop only. False means the previous target expired; return to standby.
bool setVescTargetRpm(float rpm);

// Link state, updated by the VESC task every cycle (see vescLinkLogic.h)
vesclink::Status getVescLinkStatus();

// Largest gap between two speed commands since the last call (jitter monitor)
uint32_t takeMaxVescCommandGapMs();

#endif
