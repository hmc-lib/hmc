# hmc: libhmc/local.mk

dir := libhmc

LIBHMC_LINK := libhmc.so
LIBHMC_SO   := $(LIBHMC_LINK).$(VERSION_MAJOR)
LIBHMC_LIB  := $(LIBHMC_SO).$(VERSION_MINOR)

ifneq ($(ENABLE_STATIC), 0)
$(dir)_TARGETS += $(dir)/libhmc.a
endif

ifneq ($(ENABLE_SHARED), 0)
$(dir)_TARGETS +=                   \
    $(dir)/$(LIBHMC_LIB)            \
    $(dir)/$(LIBHMC_SO)             \
    $(dir)/$(LIBHMC_LINK)
endif

$(dir)_PACKAGES := libdrm pixman-1 wayland-server wld xkbcommon
$(dir)_CFLAGS += -Iprotocol

HMC_SOURCES =                       \
    launch/protocol.c               \
    libhmc/bindings.c               \
    libhmc/compositor.c             \
    libhmc/data.c                   \
    libhmc/data_device.c            \
    libhmc/data_device_manager.c    \
    libhmc/dmabuf.c                 \
    libhmc/drm.c                    \
    libhmc/input.c                  \
    libhmc/kde_decoration.c         \
    libhmc/keyboard.c               \
    libhmc/layer_shell.c            \
    libhmc/launch.c                 \
    libhmc/mode.c                   \
    libhmc/output.c                 \
    libhmc/panel.c                  \
    libhmc/panel_manager.c          \
    libhmc/plane.c                  \
    libhmc/pointer.c                \
    libhmc/primary_plane.c          \
    libhmc/region.c                 \
    libhmc/screen.c                 \
    libhmc/shell.c                  \
    libhmc/shell_surface.c          \
    libhmc/shm.c                    \
    libhmc/subcompositor.c          \
    libhmc/subsurface.c             \
    libhmc/surface.c                \
    libhmc/hmc.c                    \
    libhmc/util.c                   \
    libhmc/view.c                   \
    libhmc/wayland_buffer.c         \
    libhmc/window.c                 \
    libhmc/xdg_decoration.c         \
    libhmc/xdg_output.c             \
    libhmc/xdg_shell.c              \
    protocol/linux-dmabuf-unstable-v1-protocol.c \
    protocol/server-decoration-protocol.c \
    protocol/hmc-protocol.c         \
    protocol/wlr-layer-shell-unstable-v1-protocol.c \
    protocol/wayland-drm-protocol.c \
    protocol/xdg-decoration-unstable-v1-protocol.c \
    protocol/xdg-output-unstable-v1-protocol.c \
    protocol/xdg-shell-protocol.c

ifeq ($(shell uname),NetBSD)
    HMC_SOURCES += libhmc/seat-ws.c
else
    HMC_SOURCES += libhmc/seat.c
    $(dir)_PACKAGES += libinput
    ifeq ($(ENABLE_LIBUDEV),1)
        $(dir)_CFLAGS += -DENABLE_LIBUDEV
        $(dir)_PACKAGES += libudev
    endif
endif

ifeq ($(ENABLE_XWAYLAND),1)
$(dir)_CFLAGS += -DENABLE_XWAYLAND
$(dir)_PACKAGES += xcb xcb-composite xcb-ewmh xcb-icccm

HMC_SOURCES +=                      \
    libhmc/xserver.c                \
    libhmc/xwm.c
endif

HMC_STATIC_OBJECTS = $(HMC_SOURCES:%.c=%.o)
HMC_SHARED_OBJECTS = $(HMC_SOURCES:%.c=%.lo)

# Explicitly state dependencies on generated files
objects = $(foreach obj,$(1),$(dir)/$(obj).o $(dir)/$(obj).lo)
$(call objects,compositor panel_manager panel screen): protocol/hmc-server-protocol.h
$(call objects,dmabuf): protocol/linux-dmabuf-unstable-v1-server-protocol.h
$(call objects,drm drm_buffer): protocol/wayland-drm-server-protocol.h
$(call objects,kde_decoration): protocol/server-decoration-server-protocol.h
$(call objects,xdg_decoration): protocol/xdg-decoration-unstable-v1-server-protocol.h
$(call objects,xdg_output): protocol/xdg-output-unstable-v1-server-protocol.h
$(call objects,xdg_shell): protocol/xdg-shell-server-protocol.h
$(call objects,layer_shell): protocol/wlr-layer-shell-unstable-v1-server-protocol.h
$(call objects,pointer): cursor/cursor_data.h

$(dir)/libhmc-internal.o: $(HMC_STATIC_OBJECTS)
	$(link) -nostdlib -r

$(dir)/libhmc.o: $(dir)/libhmc-internal.o
	$(Q_OBJCOPY)$(OBJCOPY) --localize-hidden $< $@

$(dir)/libhmc.a: $(dir)/libhmc.o
	$(Q_AR)$(AR) cru $@ $^

$(dir)/$(LIBHMC_LIB): $(HMC_SHARED_OBJECTS)
	$(link) -shared -Wl,-soname,$(LIBHMC_SO) -Wl,-no-undefined $(libhmc_PACKAGE_LIBS)

$(dir)/$(LIBHMC_SO): $(dir)/$(LIBHMC_LIB)
	$(Q_SYM)ln -sf $(notdir $<) $@

$(dir)/$(LIBHMC_LINK): $(dir)/$(LIBHMC_SO)
	$(Q_SYM)ln -sf $(notdir $<) $@

.PHONY: install-libhmc.a
install-libhmc.a: $(dir)/libhmc.a | $(DESTDIR)$(LIBDIR)
	install -m 644 $< $(DESTDIR)$(LIBDIR)

.PHONY: install-$(LIBHMC_LIB)
install-$(LIBHMC_LIB): $(dir)/$(LIBHMC_LIB) | $(DESTDIR)$(LIBDIR)
	install -m 755 $< $(DESTDIR)$(LIBDIR)

.PHONY: install-$(LIBHMC_SO) install-$(LIBHMC_LINK)
install-$(LIBHMC_SO) install-$(LIBHMC_LINK): install-$(LIBHMC_LIB)
	ln -sf $(LIBHMC_LIB) $(DESTDIR)$(LIBDIR)/${@:install-%=%}

install-$(dir): $($(dir)_TARGETS:$(dir)/%=install-%) | $(DESTDIR)$(INCLUDEDIR)
	install -m 644 libhmc/hmc.h $(DESTDIR)$(INCLUDEDIR)

CLEAN_FILES += $(HMC_SHARED_OBJECTS) $(HMC_STATIC_OBJECTS)

include common.mk
