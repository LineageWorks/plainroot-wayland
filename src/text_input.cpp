#include "internal.hpp"

#include <cstring>

namespace plainroot::wayland::internal {
namespace {
using Display = plainroot_wayland_display;
Display &display(void *data) { return *static_cast<Display *>(data); }

void enter(void *data, zwp_text_input_v3 *, wl_surface *surface) {
  auto &d = display(data);
  auto found = d.surfaces.find(surface);
  d.text_window = found == d.surfaces.end() ? 0 : found->second->id;
  d.defer_text_state = false;
  d.sent_text = {};
  d.sent_surrounding.reset();
  d.pending_edit = {};
  if (d.text_window)
    enqueue(&d, make_event(PLAINROOT_WAYLAND_EVENT_TEXT_INPUT_ENTER, d.text_window));
}
void leave(void *data, zwp_text_input_v3 *, wl_surface *) {
  auto &d = display(data);
  if (d.text_window)
    enqueue(&d, make_event(PLAINROOT_WAYLAND_EVENT_TEXT_INPUT_LEAVE, d.text_window));
  d.text_window = 0;
  d.defer_text_state = false;
  d.sent_text = {};
  d.sent_surrounding.reset();
  d.pending_edit = {};
}
void preedit(void *data, zwp_text_input_v3 *, const char *text, int32_t begin, int32_t end) {
  auto &d = display(data);
  try {
    d.pending_edit.preedit = text ? text : "";
    d.pending_edit.cursor_begin = begin;
    d.pending_edit.cursor_end = end;
  } catch (...) { d.event_allocation_failed = true; }
}
void commit(void *data, zwp_text_input_v3 *, const char *text) {
  auto &d = display(data);
  try {
    if (text) d.pending_edit.commit.emplace(text);
    else d.pending_edit.commit.reset();
  } catch (...) { d.event_allocation_failed = true; }
}
void erase(void *data, zwp_text_input_v3 *, uint32_t before, uint32_t after) {
  display(data).pending_edit.before = before;
  display(data).pending_edit.after = after;
}
void done(void *data, zwp_text_input_v3 *, uint32_t serial) {
  auto &d = display(data);
  if (d.text_window && d.sent_text.field_id &&
      static_cast<int32_t>(serial - d.enabled_serial) >= 0) {
    try {
      d.pending_edit.field_id = d.sent_text.field_id;
      d.pending_edit.serial = serial;
      d.events.push_back({make_event(PLAINROOT_WAYLAND_EVENT_TEXT_INPUT_DONE, d.text_window),
                          std::make_unique<text_edit_batch>(std::move(d.pending_edit))});
    } catch (...) { d.event_allocation_failed = true; }
  }
  d.pending_edit = {};
}
constexpr auto listener = [] {
  zwp_text_input_v3_listener value{};
  value.enter = enter;
  value.leave = leave;
  value.preedit_string = preedit;
  value.commit_string = commit;
  value.delete_surrounding_text = erase;
  value.done = done;
  return value;
}();
}
const zwp_text_input_v3_listener &text_input_listener() { return listener; }
void bind_text_input(plainroot_wayland_display *d) {
  if (!d->text_manager || !d->seat || d->text_input) return;
  d->text_input = zwp_text_input_manager_v3_get_text_input(d->text_manager, d->seat);
  if (d->text_input)
    zwp_text_input_v3_add_listener(d->text_input, &text_input_listener(), d);
}
void release_text_input(plainroot_wayland_display *d) {
  if (!d->text_input) return;
  leave(d, d->text_input, nullptr);
  zwp_text_input_v3_destroy(d->text_input);
  d->text_input = nullptr;
  d->text_serial = 0;
}
}

extern "C" int plainroot_wayland_window_set_text_input_v1(
    plainroot_wayland_window *window, const plainroot_wayland_text_input_state_v1 *state) {
  if (!window || !plainroot::wayland::internal::owner_thread(window->display) ||
      (state && (state->struct_size < sizeof(*state) || !state->field_id))) return 0;
  const char *surrounding = state && !state->password ? state->surrounding : nullptr;
  if (surrounding) {
    const size_t length = strnlen(surrounding, 4001);
    auto offset_valid = [&](int32_t offset) {
      return offset >= 0 && static_cast<size_t>(offset) <= length &&
             (static_cast<unsigned char>(surrounding[offset]) & 0xc0) != 0x80;
    };
    if (length > 4000 || !offset_valid(state->cursor) || !offset_valid(state->anchor)) return 0;
  }
  auto &d = *window->display;
  if (!d.text_input || window->id != d.text_window) return 1;
  auto &old = d.sent_text;
  if (!state || state->field_id != old.field_id || old.password != state->password ||
      (d.sent_surrounding && !state->surrounding)) {
    d.defer_text_state = false;
    if (old.field_id) {
      zwp_text_input_v3_disable(d.text_input);
      zwp_text_input_v3_commit(d.text_input);
      ++d.text_serial;
      old = {};
      d.sent_surrounding.reset();
    }
    if (!state) return 1;
  }
  if (d.defer_text_state) return 1;
  const auto &s = *state;
  if (old.field_id == s.field_id && old.password == s.password && old.multiline == s.multiline &&
      old.cursor == s.cursor && old.anchor == s.anchor &&
      old.x == s.x && old.y == s.y && old.width == s.width && old.height == s.height &&
      (surrounding ? d.sent_surrounding && *d.sent_surrounding == surrounding : !d.sent_surrounding))
    return 1;
  try {
    if (surrounding) d.sent_surrounding.emplace(surrounding);
    else d.sent_surrounding.reset();
  } catch (...) { return 0; }
  if (!old.field_id) {
    zwp_text_input_v3_enable(d.text_input);
    d.enabled_serial = d.text_serial + 1;
  }
  const uint32_t hints = s.password ? ZWP_TEXT_INPUT_V3_CONTENT_HINT_HIDDEN_TEXT |
      ZWP_TEXT_INPUT_V3_CONTENT_HINT_SENSITIVE_DATA :
      (s.multiline ? ZWP_TEXT_INPUT_V3_CONTENT_HINT_MULTILINE : ZWP_TEXT_INPUT_V3_CONTENT_HINT_NONE);
  zwp_text_input_v3_set_content_type(d.text_input, hints, s.password ?
      ZWP_TEXT_INPUT_V3_CONTENT_PURPOSE_PASSWORD : ZWP_TEXT_INPUT_V3_CONTENT_PURPOSE_NORMAL);
  if (surrounding) zwp_text_input_v3_set_surrounding_text(d.text_input, surrounding, s.cursor, s.anchor);
  zwp_text_input_v3_set_text_change_cause(d.text_input, s.input_method_change ?
      ZWP_TEXT_INPUT_V3_CHANGE_CAUSE_INPUT_METHOD : ZWP_TEXT_INPUT_V3_CHANGE_CAUSE_OTHER);
  zwp_text_input_v3_set_cursor_rectangle(d.text_input, s.x, s.y, s.width, s.height);
  zwp_text_input_v3_commit(d.text_input);
  ++d.text_serial;
  old = s;
  old.surrounding = nullptr;
  return 1;
}
extern "C" int plainroot_wayland_display_get_text_edit_v1(
    const plainroot_wayland_display *display, plainroot_wayland_text_edit_v1 *out) {
  if (!plainroot::wayland::internal::owner_thread(display) || !out ||
      out->struct_size < sizeof(*out) || !display->delivered_edit) return 0;
  const auto &e = *display->delivered_edit;
  *out = {sizeof(*out), e.field_id, e.preedit.c_str(), e.commit ? e.commit->c_str() : nullptr,
          e.cursor_begin, e.cursor_end, e.before, e.after};
  return 1;
}
