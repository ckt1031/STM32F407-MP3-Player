#pragma once

#include <cstdint>

// One stable value per test executable, which models one ESP32 boot.
inline uint32_t esp_random() { return 0x0000ABCDu; }
