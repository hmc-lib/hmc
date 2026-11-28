#ifndef HMC_MODE_H
#define HMC_MODE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <xf86drmMode.h>

struct mode {
	uint16_t width, height;
	uint32_t refresh;

	bool preferred;

	drmModeModeInfo info;
};

bool mode_initialize(struct mode *mode, drmModeModeInfo *mode_info);
bool mode_equal(const struct mode *mode1, const struct mode *mode2);

#endif
