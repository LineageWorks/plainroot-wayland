#include "internal.hpp"
#include "xdg-shell-server-protocol.h"
#include <wayland-server.h>
#include <sys/socket.h>
#include <array>
#include <cstdio>

namespace {
struct Surface {
  wl_resource *toplevel = nullptr;
  wl_resource *parent_at_commit = nullptr;
  wl_resource *parent = nullptr;
  bool committed = false;
};
struct State {
  std::array<Surface, 2> surfaces;
  unsigned next = 0;
};
Surface &surface(wl_resource *resource) {
  return *static_cast<Surface *>(wl_resource_get_user_data(resource));
}
const auto surface_requests = [] {
  struct wl_surface_interface impl{};
  impl.commit = [](wl_client *, wl_resource *r) {
    auto &s = surface(r);
    s.committed = true;
    s.parent_at_commit = s.parent;
  };
  return impl;
}();
const auto toplevel_requests = [] {
  struct xdg_toplevel_interface impl{};
  impl.set_parent = [](wl_client *, wl_resource *r, wl_resource *parent) { surface(r).parent = parent; };
  impl.set_title = impl.set_app_id = [](wl_client *, wl_resource *, const char *) {};
  impl.set_min_size = impl.set_max_size = [](wl_client *, wl_resource *, int32_t, int32_t) {};
  return impl;
}();
const auto role_requests = [] {
  struct xdg_surface_interface impl{};
  impl.get_toplevel = [](wl_client *c, wl_resource *r, uint32_t id) {
    auto *child = wl_resource_create(c, &xdg_toplevel_interface, 1, id);
    surface(r).toplevel = child;
    wl_resource_set_implementation(child, &toplevel_requests, &surface(r), nullptr);
  };
  return impl;
}();
const auto shell_requests = [] {
  struct xdg_wm_base_interface impl{};
  impl.get_xdg_surface = [](wl_client *c, wl_resource *, uint32_t id, wl_resource *wl_surface) {
    auto *role = wl_resource_create(c, &xdg_surface_interface, 1, id);
    wl_resource_set_implementation(role, &role_requests, &surface(wl_surface), nullptr);
  };
  return impl;
}();
const auto compositor_requests = [] {
  struct wl_compositor_interface impl{};
  impl.create_surface = [](wl_client *c, wl_resource *r, uint32_t id) {
    auto &state = *static_cast<State *>(wl_resource_get_user_data(r));
    auto *item = wl_resource_create(c, &wl_surface_interface, 1, id);
    wl_resource_set_implementation(item, &surface_requests, &state.surfaces.at(state.next++), nullptr);
  };
  return impl;
}();
}

int main() {
  int sockets[2]{};
  if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets)) return 1;
  auto *server = wl_display_create();
  if (!server) return 1;
  auto *peer = wl_client_create(server, sockets[0]);
  if (!peer) return 1;
  plainroot_wayland_display client{};
  client.owner_thread = std::this_thread::get_id();
  client.connection = wl_display_connect_to_fd(sockets[1]);
  if (!client.connection) return 1;
  State state;
  const auto bind = [&](const wl_interface *iface, const void *requests) {
    auto *proxy = wl_proxy_create(reinterpret_cast<wl_proxy *>(client.connection), iface);
    auto *resource = wl_resource_create(peer, iface, 1, wl_proxy_get_id(proxy));
    wl_resource_set_implementation(resource, requests, &state, nullptr);
    return proxy;
  };
  client.compositor = reinterpret_cast<wl_compositor *>(bind(&wl_compositor_interface, &compositor_requests));
  client.wm_base = reinterpret_cast<xdg_wm_base *>(bind(&xdg_wm_base_interface, &shell_requests));

  plainroot_wayland_window_options_v1 opts{};
  opts.struct_size = sizeof(opts);
  plainroot_wayland_window *parent = nullptr, *child = nullptr;
  char error[256]{};
  if (!plainroot_wayland_window_create(&client, &opts, &parent, error, sizeof(error))) return 1;
  if (wl_display_flush(client.connection) < 0 ||
      wl_event_loop_dispatch(wl_display_get_event_loop(server), 0) < 0 ||
      !state.surfaces[0].toplevel) return 1;
  // A client can veto a close and open a confirmation dialog on the same
  // parent. A later compositor close must still reach the client.
  for (unsigned i = 0; i < 2; ++i) {
    xdg_toplevel_send_close(state.surfaces[0].toplevel);
    wl_display_flush_clients(server);
    if (wl_display_dispatch(client.connection) < 0 || client.events.size() != i + 1)
      return 1;
  }
  opts.modal = 1;
  opts.parent_window_handle = "foreign";
  if (plainroot_wayland_window_create_transient_v1(parent, &opts, &child, error, sizeof(error)) || child) return 1;
  opts.parent_window_handle = nullptr;
  // No dialog manager or foreign handles are advertised by this server.
  if (!plainroot_wayland_window_create_transient_v1(parent, &opts, &child, error, sizeof(error))) {
    std::fprintf(stderr, "%s\n", error);
    return 1;
  }
  if (wl_display_flush(client.connection) < 0 ||
      wl_event_loop_dispatch(wl_display_get_event_loop(server), 0) < 0) return 1;
  const bool ok = state.next == 2 && state.surfaces[0].committed && state.surfaces[1].committed &&
      state.surfaces[1].parent_at_commit == state.surfaces[0].toplevel && state.surfaces[0].toplevel;
  plainroot_wayland_window_destroy(child);
  plainroot_wayland_window_destroy(parent);
  wl_proxy_destroy(reinterpret_cast<wl_proxy *>(client.compositor));
  wl_proxy_destroy(reinterpret_cast<wl_proxy *>(client.wm_base));
  wl_display_disconnect(client.connection);
  wl_display_destroy_clients(server);
  wl_display_destroy(server);
  return ok ? 0 : 1;
}
