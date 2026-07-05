#pragma once
#include "esp_err.h"

// Posts a single InfluxDB line-protocol string to InfluxDB 3 Core.
// Example line: "temperature,device=outdoor value=23.5,battery_pct=85"
// URL, token and bucket are read from NVS (NVS_NS_CFG).
esp_err_t influx_client_post_line(const char *line);
