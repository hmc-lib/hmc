#ifndef HMC_DATA_DEVICE_MANAGER_H
#define HMC_DATA_DEVICE_MANAGER_H

struct wl_display;

struct wl_global *data_device_manager_create(struct wl_display *display);

#endif
