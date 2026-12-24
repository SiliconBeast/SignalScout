// Device implementations of the HAL interfaces (ESP32-S3 base board).
#pragma once
#include "hal.h"
namespace dev {
// Brings up buses and every peripheral, fills `hal`. Returns a bit mask of
// parts that did not answer (ss::Fault) so main can report them.
uint32_t hal_begin(ss::Hal& hal);
}
