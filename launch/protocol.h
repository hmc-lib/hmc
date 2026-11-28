#ifndef HMC_LAUNCH_PROTOCOL_H
#define HMC_LAUNCH_PROTOCOL_H

#include <stdbool.h>
#include <stdint.h>
#include <sys/types.h>

#define HMC_LAUNCH_SOCKET_ENV "HMC_LAUNCH_SOCKET"

struct iovec;

struct hmc_launch_request {
	enum {
		HMC_LAUNCH_REQUEST_OPEN_DEVICE,
		HMC_LAUNCH_REQUEST_ACTIVATE_VT,
	} type;

	uint32_t serial;

	union {
		struct /* OPEN_DEVICE */ {
			int flags;
		};
		struct /* ACTIVATE_VT */ {
			unsigned vt;
		};
	};
};

struct hmc_launch_event {
	enum {
		HMC_LAUNCH_EVENT_RESPONSE,
		HMC_LAUNCH_EVENT_ACTIVATE,
		HMC_LAUNCH_EVENT_DEACTIVATE,
	} type;

	union {
		struct /* RESPONSE */ {
			uint32_t serial;
			bool success;
		};
	};
};

ssize_t send_fd(int socket, int fd, struct iovec *iov, int iovlen);
ssize_t receive_fd(int socket, int *fd, struct iovec *iov, int iovlen);

#endif
