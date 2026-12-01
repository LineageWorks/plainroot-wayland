#include "internal.hpp"
#include "text-input-server-protocol.h"
#include <wayland-server.h>
#include <sys/socket.h>

#include <cstdio>
#include <cstring>

namespace {
struct Received {
  unsigned commits = 0, enables = 0, disables = 0;
  std::string surrounding;
  int32_t cursor = 0, anchor = 0, x = 0;
  uint32_t purpose = 0;
};
Received &received(wl_resource *r) {
  return *static_cast<Received *>(wl_resource_get_user_data(r));
}
constexpr auto requests = [] {
  struct zwp_text_input_v3_interface impl{};
  impl.enable = [](wl_client *, wl_resource *r) { ++received(r).enables; };
  impl.disable = [](wl_client *, wl_resource *r) { ++received(r).disables; };
  impl.commit = [](wl_client *, wl_resource *r) { ++received(r).commits; };
  impl.set_content_type = [](wl_client *, wl_resource *r, uint32_t, uint32_t purpose) {
    received(r).purpose = purpose;
  };
  impl.set_surrounding_text = [](wl_client *, wl_resource *r, const char *text, int32_t c, int32_t a) {
    auto &v = received(r);
    v.surrounding = text;
    v.cursor = c;
    v.anchor = a;
  };
  impl.set_text_change_cause = [](wl_client *, wl_resource *, uint32_t) {};
  impl.set_cursor_rectangle = [](wl_client *, wl_resource *r, int32_t x, int32_t, int32_t, int32_t) {
    received(r).x = x;
  };
  return impl;
}();
bool require(bool ok, const char *message) {
  if (!ok) std::fprintf(stderr, "%s\n", message);
  return ok;
}
}

int main() {
  // Pair client proxies with resources on a private connection. The test
  // drives both event loops, so it needs neither a compositor nor a seat.
  int sockets[2];
  if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets) < 0) return 1;
  auto *server = wl_display_create();
  if (!require(server, "could not create private display")) return 1;
  auto *peer = wl_client_create(server, sockets[0]);
  if (!require(peer, "could not create private client")) return 1;
  plainroot_wayland_display d{};
  d.owner_thread = std::this_thread::get_id();
  d.connection = wl_display_connect_to_fd(sockets[1]);
  if (!require(d.connection, "could not connect to private display")) return 1;
  auto *factory = reinterpret_cast<wl_proxy *>(d.connection);
  auto *surface = wl_proxy_create(factory, &wl_surface_interface);
  auto *text = wl_proxy_create(factory, &zwp_text_input_v3_interface);
  auto *server_surface = wl_resource_create(peer, &wl_surface_interface, 1, wl_proxy_get_id(surface));
  auto *server_text = wl_resource_create(peer, &zwp_text_input_v3_interface, 1, wl_proxy_get_id(text));
  if (!server_surface || !server_text) return 1;
  Received seen;
  wl_resource_set_implementation(server_text, &requests, &seen, nullptr);
  d.text_input = reinterpret_cast<zwp_text_input_v3 *>(text);
  zwp_text_input_v3_add_listener(d.text_input, &plainroot::wayland::internal::text_input_listener(), &d);
  plainroot_wayland_window window{};
  window.id = 14;
  window.display = &d;
  window.surface = reinterpret_cast<wl_surface *>(surface);
  d.surfaces.emplace(window.surface, &window);
  auto send = [&] {
    return wl_display_flush(d.connection) >= 0 &&
        wl_event_loop_dispatch(wl_display_get_event_loop(server), 0) >= 0;
  };
  auto dispatch = [&] {
    wl_display_flush_clients(server);
    return wl_display_dispatch(d.connection) >= 0;
  };
  auto next = [&](uint32_t type) {
    plainroot_wayland_event_v1 event{};
    event.struct_size = sizeof(event);
    return plainroot_wayland_display_next_event(&d, &event) &&
        event.type == type && event.window_id == window.id;
  };
  zwp_text_input_v3_send_enter(server_text, server_surface);
  if (!require(dispatch() && next(PLAINROOT_WAYLAND_EVENT_TEXT_INPUT_ENTER), "missing enter")) return 1;
  plainroot_wayland_text_input_state_v1 state{};
  state.struct_size = sizeof(state);
  state.field_id = 5;
  state.surrounding = "az";
  state.cursor = state.anchor = 1;
  state.x = 17;
  if (!require(plainroot_wayland_window_set_text_input_v1(&window, &state) && send() &&
               seen.enables == 1 && seen.commits == 1 && seen.surrounding == "az" &&
               seen.cursor == 1 && seen.anchor == 1 && seen.x == 17, "incorrect enable state")) return 1;

  zwp_text_input_v3_send_preedit_string(server_text, "é", 0, 2);
  zwp_text_input_v3_send_commit_string(server_text, "x");
  zwp_text_input_v3_send_delete_surrounding_text(server_text, 1, 1);
  zwp_text_input_v3_send_done(server_text, 1);
  zwp_text_input_v3_send_done(server_text, 1);
  plainroot_wayland_text_edit_v1 edit{};
  edit.struct_size = sizeof(edit);
  if (!require(dispatch() && next(PLAINROOT_WAYLAND_EVENT_TEXT_INPUT_DONE) &&
               plainroot_wayland_display_get_text_edit_v1(&d, &edit) && edit.field_id == 5 &&
               !std::strcmp(edit.preedit, "é") && !std::strcmp(edit.commit, "x") &&
               edit.cursor_end == 2 && edit.delete_before == 1 && edit.delete_after == 1,
               "preedit, delete and commit did not arrive atomically")) return 1;
  if (!require(next(PLAINROOT_WAYLAND_EVENT_TEXT_INPUT_DONE) &&
               plainroot_wayland_display_get_text_edit_v1(&d, &edit) &&
               !edit.commit && !*edit.preedit && !edit.delete_before && !edit.delete_after,
               "pending state leaked between batches")) return 1;

  state.x = 18;
  if (!plainroot_wayland_window_set_text_input_v1(&window, &state) || !send()) return 1;
  zwp_text_input_v3_send_done(server_text, 1);
  state.x = 19;
  if (!require(dispatch() && next(PLAINROOT_WAYLAND_EVENT_TEXT_INPUT_DONE) &&
               plainroot_wayland_window_set_text_input_v1(&window, &state) && send() &&
               seen.x == 18 && seen.commits == 2,
               "stale done serial overwrote pending protocol state")) return 1;
  zwp_text_input_v3_send_done(server_text, 2);
  if (!require(dispatch() && next(PLAINROOT_WAYLAND_EVENT_TEXT_INPUT_DONE) &&
               plainroot_wayland_window_set_text_input_v1(&window, &state) && send() &&
               seen.x == 19 && seen.commits == 3,
               "matching done serial did not release deferred updates")) return 1;
  state.field_id = 6;
  state.password = 1;
  state.surrounding = "private";
  if (!require(plainroot_wayland_window_set_text_input_v1(&window, &state) && send() &&
               seen.disables == 1 && seen.enables == 2 && seen.commits == 5 &&
               seen.purpose == ZWP_TEXT_INPUT_V3_CONTENT_PURPOSE_PASSWORD && seen.surrounding == "az",
               "switching fields did not isolate password input")) return 1;
  zwp_text_input_v3_send_commit_string(server_text, "stale");
  zwp_text_input_v3_send_done(server_text, 1);
  zwp_text_input_v3_send_leave(server_text, server_surface);
  if (!require(dispatch() && next(PLAINROOT_WAYLAND_EVENT_TEXT_INPUT_LEAVE),
               "edit from previous field accepted after focus switch")) return 1;
  wl_proxy_destroy(text);
  wl_proxy_destroy(surface);
  wl_display_disconnect(d.connection);
  wl_display_destroy_clients(server);
  wl_display_destroy(server);
}
