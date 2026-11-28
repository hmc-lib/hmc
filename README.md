hmc
===
hmc (hyper minimal compositor) is a small Wayland compositor library forked
from [swc](https://github.com/michaelforney/swc) by Michael Forney.

Changes from swc
----------------
* wlr-layer-shell, so waybar and other layer-shell bars work
* fullscreen windows stack above bars
* runs on DRM devices without a render node, like simpledrm
* software cursor when the display has no cursor plane
* wallpaper on `SIGUSR1` and screenshots on `SIGUSR2`
* everything renamed from `swc` to `hmc`: `hmc.h`, `libhmc`, `hmc.pc`, `hmc-launch`

Dependencies
------------
* wayland
* wayland-protocols
* libdrm
* libinput (Linux only)
* libxkbcommon
* pixman
* [wld](https://github.com/michaelforney/wld)
* linux\[>=3.12\] (for `EVIOCREVOKE`) or NetBSD\[>=9.0\]

For input hotplugging on Linux, libudev is also required.

For XWayland support:

* libxcb
* xcb-util-wm

Building
--------
```sh
make
sudo make install
```

Without XWayland:

```sh
make ENABLE_XWAYLAND=0
```

License
-------
MIT, see `LICENSE`.
