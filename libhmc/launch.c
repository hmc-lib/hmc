#include "launch.h"
#include "event.h"
#include "internal.h"
#include "launch/protocol.h"
#include "util.h"

#include <sys/uio.h>
#include <fcntl.h>
#include <unistd.h>
#include <wayland-server.h>

static struct {
	int socket;
	struct wl_event_source *source;
	uint32_t next_serial;
} launch;

static bool
handle_event(struct hmc_launch_event *event)
{
	switch (event->type) {
	case HMC_LAUNCH_EVENT_ACTIVATE:
		hmc_activate();
		break;
	case HMC_LAUNCH_EVENT_DEACTIVATE:
		hmc_deactivate();
		break;
	default:
		return false;
	}

	return true;
}

static int
handle_data(int fd, uint32_t mask, void *data)
{
	struct hmc_launch_event event;
	struct iovec iov[1] = {
		{.iov_base = &event, .iov_len = sizeof(event)},
	};

	if (receive_fd(fd, NULL, iov, 1) != -1)
		handle_event(&event);
	return 1;
}

bool
launch_initialize(void)
{
	char *socket_string, *end;

	if (!(socket_string = getenv(HMC_LAUNCH_SOCKET_ENV)))
		return false;

	launch.socket = strtol(socket_string, &end, 10);
	if (*end != '\0')
		return false;

	unsetenv(HMC_LAUNCH_SOCKET_ENV);
	if (fcntl(launch.socket, F_SETFD, FD_CLOEXEC) < 0)
		return false;

	launch.source = wl_event_loop_add_fd(hmc.event_loop, launch.socket, WL_EVENT_READABLE, &handle_data, NULL);
	if (!launch.source)
		return false;

	return true;
}

void
launch_finalize(void)
{
	wl_event_source_remove(launch.source);
	close(launch.socket);
}

static bool
send_request(struct hmc_launch_request *request, const void *data, size_t size, struct hmc_launch_event *event, int out_fd, int *in_fd)
{
	struct iovec request_iov[2] = {
		{.iov_base = request, .iov_len = sizeof(*request)},
		{.iov_base = (void *)data, .iov_len = size},
	};
	struct iovec response_iov[1] = {
		{.iov_base = event, .iov_len = sizeof(*event)},
	};

	request->serial = ++launch.next_serial;

	if (send_fd(launch.socket, out_fd, request_iov, 1 + (size > 0)) == -1)
		return false;

	while (receive_fd(launch.socket, in_fd, response_iov, 1) != -1) {
		if (event->type == HMC_LAUNCH_EVENT_RESPONSE && event->serial == request->serial)
			return true;
		handle_event(event);
	}

	return false;
}

int
launch_open_device(const char *path, int flags)
{
	struct hmc_launch_request request;
	struct hmc_launch_event response;
	int fd;

	request.type = HMC_LAUNCH_REQUEST_OPEN_DEVICE;
	request.flags = flags;

	if (!send_request(&request, path, strlen(path) + 1, &response, -1, &fd))
		return -1;

	return fd;
}

bool
launch_activate_vt(unsigned vt)
{
	struct hmc_launch_request request;
	struct hmc_launch_event response;

	request.type = HMC_LAUNCH_REQUEST_ACTIVATE_VT;
	request.vt = vt;

	if (!send_request(&request, NULL, 0, &response, -1, NULL))
		return false;

	return response.success;
}
