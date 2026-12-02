#include "internal.hpp"

#include <sys/socket.h>
#include <unistd.h>
#include <cstdio>

namespace {
bool check(bool condition, const char *message) {
  if (!condition) std::fprintf(stderr, "%s\n", message);
  return condition;
}
}

int main() {
#ifndef XDG_TOPLEVEL_STATE_SUSPENDED_SINCE_VERSION
  return 77;
#else
  int sockets[2];
  if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets)) return 1;
  plainroot_wayland_display display{};
  display.connection = wl_display_connect_to_fd(sockets[0]);
  if (!display.connection) return 1;
  display.owner_thread = std::this_thread::get_id();
  auto *proxy = wl_proxy_create(reinterpret_cast<wl_proxy *>(display.connection),
                                &xdg_surface_interface);
  auto *surface = reinterpret_cast<xdg_surface *>(proxy);
  plainroot_wayland_window window{};
  window.display = &display;
  auto suspended = [&]() {
    plainroot_wayland_window_state_v1 state{};
    state.struct_size = sizeof(state);
    return plainroot_wayland_window_get_state(&window, &state) &&
           (state.flags & PLAINROOT_WAYLAND_WINDOW_SUSPENDED) != 0;
  };
  using namespace plainroot::wayland::internal;
  wl_array states{};
  surface_configure(&window, surface, 1);
  const auto generation = window.generation;
  uint32_t active_states[] = {XDG_TOPLEVEL_STATE_ACTIVATED,
                              XDG_TOPLEVEL_STATE_SUSPENDED};
  states.data = active_states;
  states.size = sizeof(active_states);
  toplevel_configure(&window, nullptr, 0, 0, &states);
  if (!check(!suspended(), "suspension must wait for the surface configure")) return 1;
  surface_configure(&window, surface, 2);
  if (!check(suspended(), "surface configure publishes suspension")) return 1;
  states.size = 0;
  toplevel_configure(&window, nullptr, 0, 0, &states);
  if (!check(suspended(), "resume must wait for the surface configure")) return 1;
  surface_configure(&window, surface, 3);
  bool ok = check(!suspended() && window.generation == generation,
                  "resume clears suspension without replacing the render target");
  window.width = 35;
  window.height = 25;
  window.fractional_scale_units = 156;
  uint32_t width = 0;
  uint32_t height = 0;
  ok &= check(plainroot_wayland_window_get_buffer_size_v1(&window, &width, &height) &&
                  width == 46 && height == 33,
              "fractional half-pixel buffer extents round up exactly");
  window.fractional_scale_units = 0;
  window.scale = 2.0F;
  ok &= check(plainroot_wayland_window_get_buffer_size_v1(&window, &width, &height) &&
                  width == 70 && height == 50,
              "integer buffer extents retain integer scaling");
  wl_proxy_destroy(proxy);
  wl_display_disconnect(display.connection);
  close(sockets[1]);
  return ok ? 0 : 1;
#endif
}
