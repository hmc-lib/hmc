#include <sys/sysmacros.h>
#include <linux/major.h>
#include "devmajor.h"

#ifndef DRM_MAJOR
#define DRM_MAJOR 226
#endif

bool
device_is_input(dev_t rdev)
{
	return major(rdev) == INPUT_MAJOR;
}

bool
device_is_tty(dev_t rdev)
{
	return major(rdev) == TTY_MAJOR;
}

bool
device_is_drm(dev_t rdev)
{
	return major(rdev) == DRM_MAJOR;
}
