#include "internal.hpp"

namespace plainroot::wayland::internal {

const wl_pointer_listener &pointer_protocol_listener() {
  static const wl_pointer_listener listener = {
      pointer_enter,
      pointer_leave,
      pointer_motion,
      pointer_button,
      pointer_axis,
      pointer_frame,
      pointer_axis_source,
      pointer_axis_stop,
      pointer_axis_discrete,
      pointer_axis_value120,
      pointer_axis_relative_direction,
  };
  return listener;
}

void pointer_enter(void *data, wl_pointer *, uint32_t, wl_surface *surface,
                   wl_fixed_t x, wl_fixed_t y) {
  auto *display = static_cast<plainroot_wayland_display *>(data);
  if (display == nullptr) return;
  const auto found = display->surfaces.find(surface);
  auto *window = found == display->surfaces.end() ? nullptr : found->second;
  display->pointer_window = window;
  display->pointer_x = wl_fixed_to_double(x);
  display->pointer_y = wl_fixed_to_double(y);
  if (window != nullptr) {
    window->pointer_entered = true;
    auto event = make_event(PLAINROOT_WAYLAND_EVENT_POINTER_ENTER, window->id);
    event.x = static_cast<float>(display->pointer_x);
    event.y = static_cast<float>(display->pointer_y);
    enqueue(display, event);
  }
}

void pointer_leave(void *data, wl_pointer *, uint32_t, wl_surface *surface) {
  auto *display = static_cast<plainroot_wayland_display *>(data);
  if (display == nullptr) return;
  const auto found = display->surfaces.find(surface);
  auto *window = found == display->surfaces.end() ? display->pointer_window
                                                   : found->second;
  if (window != nullptr) {
    window->pointer_entered = false;
    enqueue(display,
            make_event(PLAINROOT_WAYLAND_EVENT_POINTER_LEAVE, window->id));
  }
  if (display->pointer_window == window) display->pointer_window = nullptr;
}

void pointer_motion(void *data, wl_pointer *, uint32_t time, wl_fixed_t x,
                    wl_fixed_t y) {
  auto *display = static_cast<plainroot_wayland_display *>(data);
  auto *window = display == nullptr ? nullptr : display->pointer_window;
  if (window == nullptr) return;
  display->pointer_x = wl_fixed_to_double(x);
  display->pointer_y = wl_fixed_to_double(y);
  auto event = make_event(PLAINROOT_WAYLAND_EVENT_POINTER_MOTION, window->id);
  event.time_milliseconds = time;
  event.x = static_cast<float>(display->pointer_x);
  event.y = static_cast<float>(display->pointer_y);
  enqueue(display, event);
}

void pointer_button(void *data, wl_pointer *, uint32_t serial, uint32_t time,
                    uint32_t button, uint32_t state) {
  auto *display = static_cast<plainroot_wayland_display *>(data);
  auto *window = display == nullptr ? nullptr : display->pointer_window;
  if (window == nullptr) return;
  if (state == WL_POINTER_BUTTON_STATE_PRESSED)
    display->last_input_serial = serial;
  auto event = make_event(PLAINROOT_WAYLAND_EVENT_POINTER_BUTTON, window->id);
  event.time_milliseconds = time;
  event.code = button;
  event.flags = state == WL_POINTER_BUTTON_STATE_PRESSED
                    ? PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED
                    : PLAINROOT_WAYLAND_EVENT_FLAG_RELEASED;
  event.x = static_cast<float>(display->pointer_x);
  event.y = static_cast<float>(display->pointer_y);
  enqueue(display, event);
}

void pointer_axis(void *data, wl_pointer *, uint32_t time, uint32_t axis,
                  wl_fixed_t value) {
  auto *display = static_cast<plainroot_wayland_display *>(data);
  auto *window = display == nullptr ? nullptr : display->pointer_window;
  if (window == nullptr) return;
  auto event = make_event(PLAINROOT_WAYLAND_EVENT_POINTER_AXIS, window->id);
  event.time_milliseconds = time;
  event.code = axis;
  event.flags = axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL
                    ? PLAINROOT_WAYLAND_EVENT_FLAG_HORIZONTAL
                    : PLAINROOT_WAYLAND_EVENT_FLAG_VERTICAL;
  const float delta = static_cast<float>(wl_fixed_to_double(value));
  if (axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL)
    event.delta_x = delta;
  else
    event.delta_y = delta;
  enqueue(display, event);
}

void pointer_frame(void *, wl_pointer *) {}
void pointer_axis_source(void *, wl_pointer *, uint32_t) {}
void pointer_axis_stop(void *, wl_pointer *, uint32_t, uint32_t) {}
void pointer_axis_discrete(void *, wl_pointer *, uint32_t, int32_t) {}
void pointer_axis_value120(void *, wl_pointer *, uint32_t, int32_t) {}
void pointer_axis_relative_direction(void *, wl_pointer *, uint32_t,
                                     uint32_t) {}

}  // namespace plainroot::wayland::internal
