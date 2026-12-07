# plainroot-wayland

`plainroot-wayland` is the compositor-neutral Wayland client layer for
PlainrootDE. It provides an initial versioned C API for display lifecycle,
output snapshots, ordinary `xdg-shell` toplevels, optional `wlr-layer-shell`
surfaces, configure/close events, and keyboard and pointer input. Output
snapshots include compositor coordinates,
physical mode dimensions, integer scale, and derived logical dimensions. Its
implementation is C++ behind opaque C handles;
public headers do not include Wayland or XKB headers.

The client targets Hyprland and other Wayland compositors without depending on
compositor-specific IPC. The compositor owns toplevel placement and tiling.
`wl_output` metadata and compositor configure events drive output and surface
state. Layer-shell is detected as an optional capability; ordinary toplevels
continue to work when it is unavailable. The core data-device protocol
provides UTF-8 clipboard text. Compositors advertising
`zwp_text_input_manager_v3` also support input-method focus, bounded surrounding
text, cursor geometry, and atomic preedit, delete and commit batches. Applications
enable text input for a focused editable control after a text-input enter event
and retrieve each edit immediately after its done event.

When the seat has a pointer and the compositor advertises
`zwp_pointer_gestures_v1`, applications can also receive swipe and pinch
events. `plainroot_wayland_display_has_pointer_gestures_v1()` reports current
availability. The begin surface owns the gesture through end or cancellation.
Pointer focus loss, seat removal and protocol removal cancel an active
sequence.

Applications that render to pixel buffers can opt in to fractional scaling
with `enable_fractional_scale` in the display options. Wayland uses
`fractional-scale-v1` and `viewporter` when both are advertised, with integer
scaling otherwise. Window state and input retain logical coordinates. Use
`plainroot_wayland_window_get_buffer_size_v1()` for the physical buffer extent
and recheck it when the window size or scale changes.

Output snapshots use the compositor's logical position and extent from
`zxdg_output_manager_v1` when available. Otherwise they use the core
`wl_output` position and the mode's extent adjusted for integer scale and
orientation. Physical mode dimensions and integer buffer scale remain
available in both cases.

Keyboard press events report whether the current XKB map permits repetition.
When a client repeat timer fires, `plainroot_wayland_window_resolve_key_repeat_v1()`
translates the held evdev key using current focus, modifiers and layout. On
compositors that send keyboard repeats themselves, the event carries both the
pressed and repeated flags.

Applications dispatch protocol events into a library-owned queue, then read
them with `plainroot_wayland_display_next_event()`. Application work therefore
runs outside protocol callbacks. One thread owns a display and all windows
created from it. Native display/surface pointers are available as borrowed
`void *` integration handles for graphics backends; callers must not destroy
them or use them from another thread.

Window state and configure events report logical surface dimensions. The
window scale reports the integer buffer scale selected from the surface's
preferred scale or entered outputs. `plainroot_wayland_window_request_frame()`
requests one compositor paced frame; dispatch queues a
`PLAINROOT_WAYLAND_EVENT_WINDOW_FRAME_READY` event, leaving the application to
render after it drains the event queue. At scales above one, the library sets
the Wayland surface buffer scale before the next committed buffer.
Toplevel creation accepts optional logical minimum and maximum dimensions.
Zero means that the corresponding limit is unbounded; the compositor applies
these limits while choosing the configured size.
Newer window options can also import an `xdg-foreign` v2 parent handle to make
a toplevel transient for a window owned by another client. When the installed
Wayland protocols and compositor expose the testing `xdg-dialog-v1` interface,
the caller may request a modal presentation hint. For a modal request with a
parent handle, window creation fails if the handle cannot be imported or modal
support is unavailable; it no longer silently opens an unparented window. The
modal request is still only a hint: parent event filtering depends on compositor
policy, so callers must not assume every compositor blocks parent input.
Destroyed imported handles are consumed and released safely.
The affected toplevel also receives the regular window-close-request event, so
transient consumers can cancel their work through the ordinary close lifecycle.

Layer surfaces use the same opaque lifecycle handle and frame events as
toplevels. `plainroot_wayland_layer_surface_create_v1()` accepts an output ID,
layer, anchors, logical size, exclusive zone, keyboard-interactivity mode, and
optional margins in top/right/bottom/left order. Callers using the original
v1 options size receive zero margins.
The compositor's `wlr-layer-shell` implementation is required only when an
application requests a layer surface.

On xdg-shell v6 and later a configured toplevel can report
`PLAINROOT_WAYLAND_WINDOW_SUSPENDED` while the compositor has stopped
repainting its surface. Read the window state after a configure event to
detect suspension and resumption. Size and render-target generation stay
stable when only suspension changes.

For two toplevels on the same connection, `plainroot_wayland_window_create_transient_v1`
establishes their local xdg-shell parent relationship before mapping. A modal
child also requests the xdg-dialog hint on compositors that advertise it.
Callers own both windows, input filtering and child teardown.

## Build

Dependencies are `wayland-client`, `wayland-cursor`, `wayland-protocols`,
`wayland-scanner`, and `xkbcommon`. The library sets the themed default pointer
cursor when Wayland pointer focus enters one of its windows, using the active
`XCURSOR_THEME` and `XCURSOR_SIZE` environment values when available.

```sh
meson setup builddir --prefix=/usr/local
meson compile -C builddir
```

The optional client probe can be built with:

```sh
meson setup build-probe --prefix=/usr/local -Dbuild_probe=true
meson compile -C build-probe
```

This also builds `plainroot-wayland-parent-lifecycle-probe`. Run it from an
active Hyprland session to verify the imported-parent lifecycle: the probe
creates and maps a parent and a modal child on separate Wayland connections,
destroys its parent, and checks that the child receives
`PLAINROOT_WAYLAND_EVENT_WINDOW_CLOSE_REQUESTED`. It destroys its own test
windows before exiting. A missing `xdg-foreign` or `xdg-dialog-v1` capability
is reported as a failure.

The public header is `<plainroot/wayland/wayland.h>`. Meson/pkg-config consumers
depend on `plainroot-wayland >= 0.5.1`.

## License

Copyright © 2026 Alexei Nasra. This project is licensed under the GNU Lesser General Public License, version 3 or any later version. See [LICENSE](LICENSE) and [COPYING](COPYING).
