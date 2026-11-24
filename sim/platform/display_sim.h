#pragma once
#include <vantage/base.h>

/* The touch-driver demo overlay is optional and must not cover terminal text. */
void sim_set_coordinate_overlay(uint32_t enabled);
uint32_t sim_load_display_mode(void);
void sim_enable_hd(void);
