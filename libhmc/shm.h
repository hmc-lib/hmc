#ifndef HMC_SHM_H
#define HMC_SHM_H

struct wl_display;

struct hmc_shm {
	struct wl_global *global;
	struct wld_context *context;
	struct wld_renderer *renderer;
};

struct hmc_shm *shm_create(struct wl_display *display);
void shm_destroy(struct hmc_shm *shm);

#endif
