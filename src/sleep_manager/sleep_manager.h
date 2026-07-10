#pragma once

// Reads sleep interval from NVS, applies battery-low multiplier if needed,
// then enters deep sleep. Does not return.
void sleep_manager_enter(void);
