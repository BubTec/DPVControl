#ifndef vescFault_h
#define vescFault_h

#include <stdint.h>

/**
 * Names of the VESC fault codes: mc_fault_code in datatypes.h of the VESC firmware
 * (https://github.com/vedderb/bldc) without the prefix FAULT_CODE_.
 */
namespace vescfault {

constexpr uint8_t kNone = 0;

inline const char* name(uint8_t code) {
  static const char* const kNames[] = {
      "NONE",
      "OVER_VOLTAGE",
      "UNDER_VOLTAGE",
      "DRV",
      "ABS_OVER_CURRENT",
      "OVER_TEMP_FET",
      "OVER_TEMP_MOTOR",
      "GATE_DRIVER_OVER_VOLTAGE",
      "GATE_DRIVER_UNDER_VOLTAGE",
      "MCU_UNDER_VOLTAGE",
      "BOOTING_FROM_WATCHDOG_RESET",
      "ENCODER_SPI",
      "ENCODER_SINCOS_BELOW_MIN_AMPLITUDE",
      "ENCODER_SINCOS_ABOVE_MAX_AMPLITUDE",
      "FLASH_CORRUPTION",
      "HIGH_OFFSET_CURRENT_SENSOR_1",
      "HIGH_OFFSET_CURRENT_SENSOR_2",
      "HIGH_OFFSET_CURRENT_SENSOR_3",
      "UNBALANCED_CURRENTS",
      "BRK",
      "RESOLVER_LOT",
      "RESOLVER_DOS",
      "RESOLVER_LOS",
      "FLASH_CORRUPTION_APP_CFG",
      "FLASH_CORRUPTION_MC_CFG",
      "ENCODER_NO_MAGNET",
      "ENCODER_MAGNET_TOO_STRONG",
      "PHASE_FILTER",
      "ENCODER_FAULT",
      "LV_OUTPUT_FAULT",
      "ENCODER_SLIP",
      "OVERSPEED",
      "UNDERSPEED",
      "ABS_OVERSPEED",
      "THROTTLE_RANGE",
  };
  return code < sizeof(kNames) / sizeof(kNames[0]) ? kNames[code] : "UNKNOWN";
}

}  // namespace vescfault

#endif
