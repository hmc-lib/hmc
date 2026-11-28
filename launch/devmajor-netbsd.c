#include <sys/stat.h>
#include <stdlib.h>
#include "devmajor.h"

bool
device_is_input(dev_t rdev)
{
	if (major(rdev) == getdevmajor("wskbd", S_IFCHR))
		return true;
	if (major(rdev) == getdevmajor("wsmouse", S_IFCHR))
		return true;
	if (major(rdev) == getdevmajor("wsmux", S_IFCHR))
		return true;
	return false;
}

bool
device_is_tty(dev_t rdev)
{
	return major(rdev) == getdevmajor("wsdisplay", S_IFCHR);
}

bool
device_is_drm(dev_t rdev)
{
	return major(rdev) == getdevmajor("drm", S_IFCHR);
}

