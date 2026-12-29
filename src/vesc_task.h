#ifndef VESC_TASK_H
#define VESC_TASK_H

#include <Arduino.h>
#include "vescLinkLogic.h"
#include "vescProtocol.h"

using VescData = vescproto::Values;

// Start the VESC communication task
void startVescTask();

// The optional sample ID belongs to the same snapshot. Zero means no valid snapshot.
VescData getVescData(uint32_t* sampleId = nullptr);

// Motor loop only. False means the previous target expired; return to standby.
bool setVescTargetRpm(float rpm);

// Link state, updated by the VESC task every cycle (see vescLinkLogic.h)
vesclink::Status getVescLinkStatus();

// VESC fault codes, names in vescFault.h; 0 = none
uint8_t getVescFault();             // Currently reported
uint8_t getVescLastFault();         // Latest fault since boot
uint8_t takeVescFaultForDatalog();  // Latest fault since the previous call (datalogger only)
void retryVescFaultForDatalog(uint8_t fault);

// Largest gap between two speed commands since the last call (jitter monitor)
uint32_t takeMaxVescCommandGapMs();

#endif
