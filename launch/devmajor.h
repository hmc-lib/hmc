#ifndef DEVMAJOR_H
#define DEVMAJOR_H

#include <sys/stat.h>
#include <stdbool.h>

bool device_is_input(dev_t);

bool device_is_tty(dev_t);

bool device_is_drm(dev_t);

#endif
