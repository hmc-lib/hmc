#ifndef HMC_BINDINGS_H
#define HMC_BINDINGS_H

#include <stdbool.h>

struct hmc_bindings {
	struct keyboard_handler *keyboard_handler;
	struct pointer_handler *pointer_handler;
};

bool bindings_initialize(void);
void bindings_finalize(void);

#endif
