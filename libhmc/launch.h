#ifndef HMC_LAUNCH_H
#define HMC_LAUNCH_H

#include <stdbool.h>

bool launch_initialize(void);
void launch_finalize(void);
int launch_open_device(const char *path, int flags);
bool launch_activate_vt(unsigned vt);

#endif
