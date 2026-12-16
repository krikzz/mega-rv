#pragma once
#include <stdint.h>
// M68K mailbox shared by the console, controller and frame counter.
#define IO (*(volatile uint32_t *)0x10000000u)
