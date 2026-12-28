#ifndef vesc_bridge_h
#define vesc_bridge_h

/**
 * VESC bridge mode: after vescBridgeRequestStart() and a restart the device runs only WiFi and a
 * transparent TCP bridge (port 65102) between the VESC Tool and the VESC UART. Motor logic,
 * buttons, sensors, datalogger and webserver are not started. Power-off returns to normal mode.
 */

// Marks the next software restart to boot into the bridge mode. The caller restarts.
void vescBridgeRequestStart();

// Called once early in setup(): true if this boot runs the bridge mode. Clears the request.
bool vescBridgeRequested();

void vescBridgeSetup();
void vescBridgeLoop();  // Main loop (core 1); also drives the LED bar and the beeper

#endif
