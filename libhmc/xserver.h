#ifndef HMC_XSERVER_H
#define HMC_XSERVER_H

#include <stdbool.h>

struct hmc_xserver {
	struct wl_client *client;
};

bool xserver_initialize(void);
void xserver_finalize(void);

#endif
