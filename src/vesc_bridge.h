#ifndef vesc_bridge_h
#define vesc_bridge_h

/**
 * VESC maintenance mode: after vescBridgeRequestStart() and a restart, the VESC UART is bridged
 * to TCP (port 65102) or USB. The normal control tasks are not started. The maintenance page
 * and connection timeout can restart the device into normal mode.
 */

// The webserver task queues the transition; the main loop checks the motor again and restarts.
void vescBridgeRequestStart();
void vescBridgeHandleStart(bool motorIdle);

// Called once early in setup(): true if this boot runs the bridge mode. Clears the request.
bool vescBridgeRequested();

void vescBridgeSetup();
void vescBridgeLoop();  // Main loop (core 1); also drives the LED bar and the beeper

#endif
