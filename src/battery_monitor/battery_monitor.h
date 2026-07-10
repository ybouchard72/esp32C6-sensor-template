#pragma once
#include "esp_err.h"
#include <stdbool.h>

// Must be called once per boot before get_voltage / get_percent.
esp_err_t battery_monitor_init(void);

// Returns battery voltage in Volts (e.g. 3.85).
float battery_monitor_get_voltage(void);

// Returns 0–100 percent based on LiPo curve (3.0V = 0%, 4.2V = 100%).
int battery_monitor_get_percent(void);

// Returns true if percent is below "batt_low_threshold" from config JSON (default 20%).
bool battery_monitor_is_low(void);
