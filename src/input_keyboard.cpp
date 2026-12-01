#include "internal.hpp"

#include <sys/mman.h>
#include <unistd.h>

namespace plainroot::wayland::internal {
namespace {

uint32_t current_modifiers(const plainroot_wayland_display *display) {
  if (display == nullptr || display->key_state == nullptr ||
      display->keymap == nullptr)
    return 0;
  uint32_t result = 0;
  const auto active = [&](const char *name) {
    return xkb_state_mod_name_is_active(display->key_state, name,
                                         XKB_STATE_MODS_EFFECTIVE) > 0;
  };
  if (active(XKB_MOD_NAME_SHIFT)) result |= PLAINROOT_WAYLAND_MODIFIER_SHIFT;
  if (active(XKB_MOD_NAME_CTRL)) result |= PLAINROOT_WAYLAND_MODIFIER_CONTROL;
  if (active(XKB_MOD_NAME_ALT)) result |= PLAINROOT_WAYLAND_MODIFIER_ALT;
  if (active(XKB_MOD_NAME_LOGO)) result |= PLAINROOT_WAYLAND_MODIFIER_SUPER;
  if (active(XKB_MOD_NAME_CAPS)) result |= PLAINROOT_WAYLAND_MODIFIER_CAPS_LOCK;
  if (active(XKB_MOD_NAME_NUM)) result |= PLAINROOT_WAYLAND_MODIFIER_NUM_LOCK;
  return result;
}

bool repeatable(const plainroot_wayland_display *display, uint32_t key) {
  return display->keymap && key <= UINT32_MAX - 8 &&
         xkb_keymap_key_repeats(display->keymap, key + 8) != 0;
}

}  // namespace

const wl_keyboard_listener &keyboard_protocol_listener() {
  static const wl_keyboard_listener listener = {
      keyboard_keymap,
      keyboard_enter,
      keyboard_leave,
      keyboard_key,
      keyboard_modifiers,
      keyboard_repeat_info,
  };
  return listener;
}

void keyboard_keymap(void *data, wl_keyboard *, uint32_t format, int32_t fd,
                     uint32_t size) {
  auto *display = static_cast<plainroot_wayland_display *>(data);
  // A replacement invalidates the previous map, including its repeat policy.
  xkb_state_unref(display->key_state);
  xkb_keymap_unref(display->keymap);
  display->key_state = nullptr;
  display->keymap = nullptr;
  if (fd < 0) return;
  if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 || size == 0) {
    close(fd);
    return;
  }
  void *mapping = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
  close(fd);
  if (mapping == MAP_FAILED) return;
  if (!display->xkb)
    display->xkb = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
  if (display->xkb) {
    const auto *text = static_cast<const char *>(mapping);
    display->keymap = xkb_keymap_new_from_buffer(display->xkb, text,
        size - (text[size - 1] == '\0'), XKB_KEYMAP_FORMAT_TEXT_V1,
        XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (display->keymap) display->key_state = xkb_state_new(display->keymap);
  }
  munmap(mapping, size);
}

void keyboard_enter(void *data, wl_keyboard *, uint32_t, wl_surface *surface,
                    wl_array *) {
  auto *display = static_cast<plainroot_wayland_display *>(data);
  if (display == nullptr) return;
  const auto found = display->surfaces.find(surface);
  auto *window = found == display->surfaces.end() ? nullptr : found->second;
  if (display->keyboard_window != nullptr &&
      display->keyboard_window != window) {
    display->keyboard_window->keyboard_focused = false;
    enqueue(display,
            make_event(PLAINROOT_WAYLAND_EVENT_KEYBOARD_FOCUS_OUT,
                       display->keyboard_window->id));
  }
  display->keyboard_window = window;
  if (window != nullptr) {
    window->keyboard_focused = true;
    enqueue(display,
            make_event(PLAINROOT_WAYLAND_EVENT_KEYBOARD_FOCUS_IN, window->id));
  }
}

void keyboard_leave(void *data, wl_keyboard *, uint32_t, wl_surface *surface) {
  auto *display = static_cast<plainroot_wayland_display *>(data);
  if (display == nullptr) return;
  const auto found = display->surfaces.find(surface);
  auto *window = found == display->surfaces.end() ? display->keyboard_window
                                                   : found->second;
  if (window != nullptr) {
    window->keyboard_focused = false;
    enqueue(display,
            make_event(PLAINROOT_WAYLAND_EVENT_KEYBOARD_FOCUS_OUT, window->id));
  }
  if (display->keyboard_window == window) display->keyboard_window = nullptr;
}

void keyboard_key(void *data, wl_keyboard *, uint32_t serial, uint32_t time,
                  uint32_t key, uint32_t state) {
  auto *display = static_cast<plainroot_wayland_display *>(data);
  auto *window = display == nullptr ? nullptr : display->keyboard_window;
  if (display == nullptr || window == nullptr) return;
  if (state == WL_KEYBOARD_KEY_STATE_PRESSED) {
    display->last_input_serial = serial;
    window->key_press_serial = serial;
    window->key_press_code = key;
  }
  // The compositor supplies authoritative modifiers and group via
  // wl_keyboard.modifiers. Mixing update_key with update_mask double-applies
  // transitions such as latched modifiers and layout switches.
  bool repeated = false;
#ifdef WL_KEYBOARD_KEY_STATE_REPEATED_SINCE_VERSION
  repeated = state == WL_KEYBOARD_KEY_STATE_REPEATED;
#endif
  auto event = make_event(PLAINROOT_WAYLAND_EVENT_KEY, window->id);
  event.time_milliseconds = time;
  event.code = key;
  if (!repeated && window->key_press_code == key) {
    event.input_serial = window->key_press_serial;
    if (state != WL_KEYBOARD_KEY_STATE_PRESSED) window->key_press_serial = 0;
  }
  event.keysym = display->key_state == nullptr || key > UINT32_MAX - 8
                     ? 0
                     : xkb_state_key_get_one_sym(display->key_state, key + 8);
  event.modifiers = current_modifiers(display);
  event.flags = state == WL_KEYBOARD_KEY_STATE_PRESSED || repeated
                    ? PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED
                    : PLAINROOT_WAYLAND_EVENT_FLAG_RELEASED;
  if (repeatable(display, key)) event.flags |= PLAINROOT_WAYLAND_EVENT_FLAG_REPEATABLE;
  if (repeated) event.flags |= PLAINROOT_WAYLAND_EVENT_FLAG_REPEATED;
  enqueue(display, event);
}

void keyboard_modifiers(void *data, wl_keyboard *, uint32_t, uint32_t depressed,
                        uint32_t latched, uint32_t locked, uint32_t group) {
  auto *display = static_cast<plainroot_wayland_display *>(data);
  if (display == nullptr || display->key_state == nullptr) return;
  xkb_state_update_mask(display->key_state, depressed, latched, locked, 0, 0,
                        group);
}

void keyboard_repeat_info(void *data, wl_keyboard *, int32_t rate,
                          int32_t delay) {
  auto *display = static_cast<plainroot_wayland_display *>(data);
  if (display == nullptr) return;
  const uint64_t window_id = display->keyboard_window == nullptr
                                 ? 0
                                 : display->keyboard_window->id;
  auto event = make_event(PLAINROOT_WAYLAND_EVENT_KEYBOARD_REPEAT_INFO,
                          window_id);
  event.width = rate;
  event.height = delay;
  enqueue(display, event);
}

}  // namespace plainroot::wayland::internal

extern "C" int plainroot_wayland_window_resolve_key_repeat_v1(
    const plainroot_wayland_window *window, uint32_t code,
    uint32_t *keysym, uint32_t *modifiers) {
  using namespace plainroot::wayland::internal;
  if (!window || !owner_thread(window->display) || !keysym || !modifiers)
    return 0;
  auto *display = window->display;
  if (display->keyboard_window != window || !display->key_state ||
      !repeatable(display, code))
    return 0;
  *keysym = xkb_state_key_get_one_sym(display->key_state, code + 8);
  *modifiers = current_modifiers(display);
  return 1;
}
