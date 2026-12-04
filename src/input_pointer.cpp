#include "internal.hpp"

#include <cerrno>
#include <cstdlib>
#include <limits>

namespace plainroot::wayland::internal {
namespace {

int cursor_size_from_environment() noexcept {
  constexpr int fallback_size = 24;
  constexpr long maximum_size = 512;
  const char *value = std::getenv("XCURSOR_SIZE");
  if (value == nullptr || *value == '\0') return fallback_size;

  errno = 0;
  char *end = nullptr;
  const long size = std::strtol(value, &end, 10);
  if (errno != 0 || end == value || *end != '\0' || size <= 0 ||
      size > maximum_size)
    return fallback_size;
  return static_cast<int>(size);
}

wl_cursor *default_cursor(wl_cursor_theme *theme) noexcept {
  constexpr const char *names[] = {"left_ptr", "default", "arrow"};
  for (const char *name : names) {
    if (auto *cursor = wl_cursor_theme_get_cursor(theme, name)) return cursor;
  }
  return nullptr;
}

wl_cursor_theme *load_cursor_theme(const char *name, int size,
                                  wl_shm *shared_memory) noexcept {
  auto *theme = wl_cursor_theme_load(name, size, shared_memory);
  if (theme != nullptr && default_cursor(theme) == nullptr) {
    wl_cursor_theme_destroy(theme);
    return nullptr;
  }
  return theme;
}

void set_default_cursor(plainroot_wayland_display *display, wl_pointer *pointer,
                        uint32_t serial) noexcept {
  if (display == nullptr || pointer == nullptr) return;
  initialize_pointer_cursor(display);
  if (display->cursor_theme == nullptr || display->cursor_surface == nullptr)
    return;

  auto *cursor = default_cursor(display->cursor_theme);
  if (cursor == nullptr || cursor->image_count == 0 ||
      cursor->images == nullptr || cursor->images[0] == nullptr)
    return;
  auto *image = cursor->images[0];
  constexpr auto maximum_dimension =
      static_cast<uint32_t>(std::numeric_limits<int32_t>::max());
  if (image->width > maximum_dimension || image->height > maximum_dimension ||
      image->hotspot_x > maximum_dimension ||
      image->hotspot_y > maximum_dimension)
    return;
  auto *buffer = wl_cursor_image_get_buffer(image);
  if (buffer == nullptr) return;

  wl_pointer_set_cursor(pointer, serial, display->cursor_surface,
                        static_cast<int32_t>(image->hotspot_x),
                        static_cast<int32_t>(image->hotspot_y));
  wl_surface_attach(display->cursor_surface, buffer, 0, 0);
  wl_surface_damage(display->cursor_surface, 0, 0,
                    static_cast<int32_t>(image->width),
                    static_cast<int32_t>(image->height));
  wl_surface_commit(display->cursor_surface);
}

}  // namespace

void initialize_pointer_cursor(plainroot_wayland_display *display) noexcept {
  if (display == nullptr) return;
  if (display->shared_memory != nullptr && display->cursor_theme == nullptr) {
    const char *theme_name = std::getenv("XCURSOR_THEME");
    if (theme_name != nullptr && *theme_name == '\0') theme_name = nullptr;
    const int size = cursor_size_from_environment();
    display->cursor_theme =
        load_cursor_theme(theme_name, size, display->shared_memory);
    if (display->cursor_theme == nullptr && theme_name != nullptr)
      display->cursor_theme = load_cursor_theme(nullptr, size,
                                                display->shared_memory);
    if (display->cursor_theme == nullptr)
      display->cursor_theme = load_cursor_theme(
          "Adwaita", size, display->shared_memory);
  }
  if (display->compositor != nullptr && display->cursor_surface == nullptr)
    display->cursor_surface = wl_compositor_create_surface(display->compositor);
}

void destroy_pointer_cursor(plainroot_wayland_display *display) noexcept {
  if (display == nullptr) return;
  if (display->cursor_surface != nullptr) {
    wl_surface_destroy(display->cursor_surface);
    display->cursor_surface = nullptr;
  }
  if (display->cursor_theme != nullptr) {
    wl_cursor_theme_destroy(display->cursor_theme);
    display->cursor_theme = nullptr;
  }
  if (display->shared_memory != nullptr) {
    wl_shm_destroy(display->shared_memory);
    display->shared_memory = nullptr;
  }
}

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

void pointer_enter(void *data, wl_pointer *pointer, uint32_t serial,
                   wl_surface *surface,
                   wl_fixed_t x, wl_fixed_t y) {
  auto *display = static_cast<plainroot_wayland_display *>(data);
  if (display == nullptr) return;
  const auto found = display->surfaces.find(surface);
  auto *window = found == display->surfaces.end() ? nullptr : found->second;
  if (display->active_gesture.window_id &&
      (!window || display->active_gesture.window_id != window->id))
    cancel_gesture(display);
  display->pointer_window = window;
  display->pointer_x = wl_fixed_to_double(x);
  display->pointer_y = wl_fixed_to_double(y);
  if (window != nullptr) set_default_cursor(display, pointer, serial);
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
    if (display->active_gesture.window_id == window->id) cancel_gesture(display);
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
  if (state == WL_POINTER_BUTTON_STATE_PRESSED) {
    display->last_input_serial = serial;
    window->pointer_press_serial = serial;
    window->pointer_press_code = button;
  }
  auto event = make_event(PLAINROOT_WAYLAND_EVENT_POINTER_BUTTON, window->id);
  event.time_milliseconds = time;
  event.code = button;
  event.modifiers = current_modifiers(display);
  if (window->pointer_press_code == button) {
    event.input_serial = window->pointer_press_serial;
    if (state != WL_POINTER_BUTTON_STATE_PRESSED) window->pointer_press_serial = 0;
  }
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
