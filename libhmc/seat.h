#ifndef HMC_SEAT_H
#define HMC_SEAT_H

struct wl_display;

struct hmc_seat {
	struct pointer *pointer;
	struct keyboard *keyboard;
	struct data_device *data_device;
};

struct hmc_seat *seat_create(struct wl_display *display, const char *name);
void seat_destroy(struct hmc_seat *seat);

#endif
