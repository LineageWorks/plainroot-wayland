# lattice-wayland

`lattice-wayland` is the compositor-neutral Wayland client layer for
LatticeDesktop. It provides an initial versioned C API for display lifecycle,
output snapshots, ordinary `xdg-shell` toplevels, configure/close events, and
keyboard and pointer input. Output snapshots include compositor coordinates,
physical mode dimensions, integer scale, and derived logical dimensions. Its
implementation is C++ behind opaque C handles;
public headers do not include Wayland or XKB headers.

The client targets Hyprland and other Wayland compositors without depending on
compositor-specific IPC or protocols. The compositor owns window placement and
tiling. `wl_output` metadata and compositor configure events drive output and
window state. Layer-shell, fractional scaling, text-input methods, and
touchpad-specific gestures are not implemented in this first slice; they will
be added as optional, capability-detected support without making ordinary
toplevels depend on them.

Applications dispatch protocol events into a library-owned queue, then read
them with `lattice_wayland_display_next_event()`. Application work therefore
runs outside protocol callbacks. One thread owns a display and all windows
created from it. Native display/surface pointers are available as borrowed
`void *` integration handles for graphics backends; callers must not destroy
them or use them from another thread.

Window state and configure events report logical surface dimensions. The
window scale reports the integer buffer scale selected from the surface's
preferred scale or entered outputs. `lattice_wayland_window_request_frame()`
requests one compositor paced frame; dispatch queues a
`LATTICE_WAYLAND_EVENT_WINDOW_FRAME_READY` event, leaving the application to
render after it drains the event queue. At scales above one, the library sets
the Wayland surface buffer scale before the next committed buffer.

## Build

Dependencies are `wayland-client`, `wayland-protocols`, `wayland-scanner`, and
`xkbcommon`.

```sh
meson setup builddir --prefix=/usr/local
meson compile -C builddir
```

The optional client probe can be built with:

```sh
meson setup build-probe --prefix=/usr/local -Dbuild_probe=true
meson compile -C build-probe
```

The public header is `<lattice/wayland/wayland.h>`. Meson/pkg-config consumers
depend on `lattice-wayland >= 0.1.0`.

## License

Copyright © 2026 Alexei Nasra. This project is licensed under the GNU Lesser General Public License, version 3 or any later version. See [LICENSE](LICENSE) and [COPYING](COPYING).
