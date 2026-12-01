#include "internal.hpp"

namespace plainroot::wayland::internal {
namespace {

void enqueue_focus(plainroot_wayland_display *display,
                   plainroot_wayland_window *window, uint32_t type) {
  if (window == nullptr) return;
  enqueue(display, make_event(type, window->id));
}

}  // namespace

void release_pointer(plainroot_wayland_display *display) {
  if (!display->pointer) return;
  if (wl_pointer_get_version(display->pointer) >= WL_POINTER_RELEASE_SINCE_VERSION)
    wl_pointer_release(display->pointer);
  else
    wl_pointer_destroy(display->pointer);
  display->pointer = nullptr;
}

void update_seat(plainroot_wayland_display *display, uint32_t capabilities) {
  if (display == nullptr || display->seat == nullptr) return;
  if ((capabilities & WL_SEAT_CAPABILITY_KEYBOARD) != 0 &&
      display->keyboard == nullptr) {
    display->keyboard = wl_seat_get_keyboard(display->seat);
    if (display->keyboard != nullptr &&
        wl_keyboard_add_listener(display->keyboard,
                                &keyboard_protocol_listener(), display) != 0) {
      wl_keyboard_destroy(display->keyboard);
      display->keyboard = nullptr;
    }
  } else if ((capabilities & WL_SEAT_CAPABILITY_KEYBOARD) == 0 &&
             display->keyboard != nullptr) {
    if (display->keyboard_window != nullptr) {
      display->keyboard_window->keyboard_focused = false;
      enqueue_focus(display, display->keyboard_window,
                    PLAINROOT_WAYLAND_EVENT_KEYBOARD_FOCUS_OUT);
      display->keyboard_window = nullptr;
    }
    wl_keyboard_destroy(display->keyboard);
    display->keyboard = nullptr;
    if (display->key_state != nullptr) xkb_state_unref(display->key_state);
    if (display->keymap != nullptr) xkb_keymap_unref(display->keymap);
    display->key_state = nullptr;
    display->keymap = nullptr;
  }

  if ((capabilities & WL_SEAT_CAPABILITY_POINTER) != 0 &&
      display->pointer == nullptr) {
    display->pointer = wl_seat_get_pointer(display->seat);
    if (display->pointer != nullptr &&
        wl_pointer_add_listener(display->pointer,
                                &pointer_protocol_listener(), display) != 0) {
      release_pointer(display);
    }
    bind_gestures(display);
  } else if ((capabilities & WL_SEAT_CAPABILITY_POINTER) == 0 &&
             display->pointer != nullptr) {
    release_gestures(display);
    if (display->pointer_window != nullptr) {
      display->pointer_window->pointer_entered = false;
      enqueue_focus(display, display->pointer_window,
                    PLAINROOT_WAYLAND_EVENT_POINTER_LEAVE);
      display->pointer_window = nullptr;
    }
    release_pointer(display);
  }
  update_data_device(display);
}

void seat_capabilities(void *data, wl_seat *, uint32_t capabilities) {
  update_seat(static_cast<plainroot_wayland_display *>(data), capabilities);
}

void seat_name(void *, wl_seat *, const char *) {}

}  // namespace plainroot::wayland::internal
