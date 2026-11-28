# hmc: launch/local.mk

dir := launch

$(dir)_TARGETS  := $(dir)/hmc-launch
$(dir)_PACKAGES := libdrm

ifeq ($(shell uname),NetBSD)
	DEVMAJOR_OBJ=devmajor-netbsd.o
else
	DEVMAJOR_OBJ=devmajor-linux.o
endif

$(dir)/hmc-launch: $(dir)/$(DEVMAJOR_OBJ) $(dir)/launch.o $(dir)/protocol.o
	$(link) $(launch_PACKAGE_LIBS)

install-$(dir): $(dir)/hmc-launch | $(DESTDIR)$(BINDIR)
	install -m 4755 launch/hmc-launch $(DESTDIR)$(BINDIR)

CLEAN_FILES += $(dir)/launch.o
CLEAN_FILES += $(dir)/$(DEVMAJOR_OBJ)

include common.mk

