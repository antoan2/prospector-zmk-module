#pragma once

#include <stdint.h>

// One colour per split peripheral, by slot: left half, right half, left
// pedals, right pedals. Shared by the fireworks and the battery bars, so a
// burst and its battery bar match.
static const uint32_t psptr_source_colors[] = {0x00ffe5, 0xff4fd8, 0xffd21f, 0x7dff4f};
