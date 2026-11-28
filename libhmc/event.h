#ifndef HMC_EVENT_H
#define HMC_EVENT_H

#include <stdint.h>
#include <wayland-server.h>

struct event {
	uint32_t type;

	void *data;
};

static inline void
send_event(struct wl_signal *signal, uint32_t type, void *event_data)
{
	struct event event = { .type = type, .data = event_data };
	wl_signal_emit(signal, &event);
}

#endif
