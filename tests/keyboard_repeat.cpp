#include "internal.hpp"

#include <linux/input-event-codes.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

namespace {
bool check(bool ok, const char *message) {
  if (!ok) std::fprintf(stderr, "%s\n", message);
  return ok;
}

bool install_layout(plainroot_wayland_display &display, const char *layout) {
  xkb_rule_names rules{};
  rules.layout = layout;
  using Keymap = std::unique_ptr<xkb_keymap, decltype(&xkb_keymap_unref)>;
  Keymap map{xkb_keymap_new_from_names(display.xkb, &rules, XKB_KEYMAP_COMPILE_NO_FLAGS),
             xkb_keymap_unref};
  if (!map) return false;
  std::unique_ptr<char, decltype(&std::free)> serialized{
      xkb_keymap_get_as_string(map.get(), XKB_KEYMAP_FORMAT_TEXT_V1), std::free};
  const auto close_file = [](FILE *stream) { std::fclose(stream); };
  std::unique_ptr<FILE, decltype(close_file)> file{std::tmpfile(), close_file};
  if (!serialized || !file) return false;
  const auto size = std::strlen(serialized.get()) + 1;
  if (std::fwrite(serialized.get(), 1, size, file.get()) != size ||
      std::fflush(file.get()) != 0) return false;
  plainroot::wayland::internal::keyboard_keymap(
      &display, nullptr, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, dup(fileno(file.get())), size);
  return display.key_state != nullptr;
}
}

int main() {
  using namespace plainroot::wayland::internal;
  plainroot_wayland_display display{};
  plainroot_wayland_window window{};
  display.owner_thread = std::this_thread::get_id();
  window.display = &display;
  display.keyboard_window = &window;
  display.xkb = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
  if (!display.xkb || !install_layout(display, "us")) return 1;
  plainroot_wayland_event_v1 event{};
  event.struct_size = sizeof(event);
  auto key = [&](uint32_t code, uint32_t state) {
    keyboard_key(&display, nullptr, 42, 100, code, state);
    return plainroot_wayland_display_next_event(&display, &event) != 0;
  };
  if (!check(key(KEY_Q, WL_KEYBOARD_KEY_STATE_PRESSED) &&
             (event.flags & PLAINROOT_WAYLAND_EVENT_FLAG_REPEATABLE) && event.keysym == XKB_KEY_q,
             "letter press must carry the active map's repeatability")) return 1;
#ifdef WL_KEYBOARD_KEY_STATE_REPEATED_SINCE_VERSION
  if (!check(key(KEY_Q, WL_KEYBOARD_KEY_STATE_REPEATED) && event.input_serial == 0 &&
             (event.flags & PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED) &&
             (event.flags & PLAINROOT_WAYLAND_EVENT_FLAG_REPEATED),
             "compositor repeat must remain a key-down without a grab serial")) return 1;
  if (!check(key(KEY_Q, WL_KEYBOARD_KEY_STATE_RELEASED) && event.input_serial == 42,
             "compositor repeat must preserve the matching release serial")) return 1;
#endif
  uint32_t sym = 0, mods = 0;
  if (!check(key(KEY_LEFTSHIFT, WL_KEYBOARD_KEY_STATE_PRESSED) &&
             !(event.flags & PLAINROOT_WAYLAND_EVENT_FLAG_REPEATABLE) &&
             !plainroot_wayland_window_resolve_key_repeat_v1(&window, KEY_LEFTSHIFT, &sym, &mods),
             "modifier key must not start repeat")) return 1;
  const auto shift = xkb_keymap_mod_get_index(display.keymap, XKB_MOD_NAME_SHIFT);
  keyboard_modifiers(&display, nullptr, 1, 1U << shift, 0, 0, 0);
  if (!check(plainroot_wayland_window_resolve_key_repeat_v1(&window, KEY_Q, &sym, &mods) &&
             sym == XKB_KEY_Q && (mods & PLAINROOT_WAYLAND_MODIFIER_SHIFT),
             "repeat must use the current modifier mask")) return 1;
  keyboard_modifiers(&display, nullptr, 2, 0, 0, 0, 0);
  if (!check(install_layout(display, "fr") &&
             plainroot_wayland_window_resolve_key_repeat_v1(&window, KEY_Q, &sym, &mods) &&
             sym == XKB_KEY_a && mods == 0, "repeat must follow replacement keymap")) return 1;
  display.keyboard_window = nullptr;
  if (!check(!plainroot_wayland_window_resolve_key_repeat_v1(&window, KEY_Q, &sym, &mods),
             "unfocused window must reject a repeat")) return 1;
  display.keyboard_window = &window;
  keyboard_keymap(&display, nullptr, WL_KEYBOARD_KEYMAP_FORMAT_NO_KEYMAP, -1, 0);
  const bool cleared = !plainroot_wayland_window_resolve_key_repeat_v1(&window, KEY_Q, &sym, &mods);
  xkb_context_unref(display.xkb);
  return check(cleared, "removed map must invalidate repeat resolution") ? 0 : 1;
}
