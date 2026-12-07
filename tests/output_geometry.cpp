#include "internal.hpp"
#include "xdg-output-server-protocol.h"

#include <wayland-server.h>
#include <sys/socket.h>
#include <cstdio>

namespace {

struct ServerOutput {
  wl_resource *core = nullptr;
  wl_resource *logical = nullptr;
};

void bind_output(wl_client *client, void *data, uint32_t version, uint32_t id) {
  auto &output = *static_cast<ServerOutput *>(data);
  output.core = wl_resource_create(client, &wl_output_interface, version, id);
  wl_output_send_geometry(output.core, 9, 11, 300, 200, WL_OUTPUT_SUBPIXEL_UNKNOWN,
                          "Fixture", "Monitor", WL_OUTPUT_TRANSFORM_90);
  wl_output_send_mode(output.core, WL_OUTPUT_MODE_CURRENT, 1800, 1080, 60000);
  wl_output_send_scale(output.core, 2);
  wl_output_send_done(output.core);
}

void destroy(wl_client *, wl_resource *resource) { wl_resource_destroy(resource); }

void bind_manager(wl_client *client, void *data, uint32_t version, uint32_t id) {
  static const struct zxdg_output_manager_v1_interface requests{
      destroy,
      [](wl_client *client, wl_resource *resource, uint32_t id, wl_resource *) {
        auto &output = *static_cast<ServerOutput *>(wl_resource_get_user_data(resource));
        output.logical = wl_resource_create(client, &zxdg_output_v1_interface,
                                             wl_resource_get_version(resource), id);
        static const struct zxdg_output_v1_interface requests{destroy};
        wl_resource_set_implementation(output.logical, &requests, &output, [](wl_resource *r) {
          static_cast<ServerOutput *>(wl_resource_get_user_data(r))->logical = nullptr;
        });
      }};
  auto *manager = wl_resource_create(client, &zxdg_output_manager_v1_interface, version, id);
  wl_resource_set_implementation(manager, &requests, data, nullptr);
}

} // namespace

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr); return 1; } } while (false)

int main() {
  using namespace plainroot::wayland::internal;
  int sockets[2]{};
  CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets) == 0);
  auto *server = wl_display_create();
  CHECK(server && wl_client_create(server, sockets[0]));
  plainroot_wayland_display client{};
  client.connection = wl_display_connect_to_fd(sockets[1]);
  client.owner_thread = std::this_thread::get_id();
  CHECK(client.connection);
  client.registry = wl_display_get_registry(client.connection);
  const wl_registry_listener listener{registry_global, registry_global_remove};
  CHECK(wl_registry_add_listener(client.registry, &listener, &client) == 0);
  const auto sync = [&] {
    auto *callback = wl_display_sync(client.connection);
    bool done = false;
    static const wl_callback_listener listener{
        [](void *data, wl_callback *callback, uint32_t) {
          *static_cast<bool *>(data) = true;
          wl_callback_destroy(callback);
        }};
    if (wl_callback_add_listener(callback, &listener, &done) != 0 ||
        wl_display_flush(client.connection) < 0 ||
        wl_event_loop_dispatch(wl_display_get_event_loop(server), 0) < 0)
      return false;
    wl_display_flush_clients(server);
    while (!done)
      if (wl_display_dispatch(client.connection) < 0) return false;
    return true;
  };
  plainroot_wayland_output_v1 snapshot{};
  snapshot.struct_size = sizeof(snapshot);
  const auto dimensions = [&](int32_t x, int32_t y, uint32_t width, uint32_t height) {
    return plainroot_wayland_display_get_output(&client, 0, &snapshot) &&
        snapshot.x == x && snapshot.y == y &&
        snapshot.width_logical == width && snapshot.height_logical == height &&
        snapshot.width_pixels == 1800 && snapshot.height_pixels == 1080 &&
        snapshot.scale == 2 && snapshot.transform == WL_OUTPUT_TRANSFORM_90;
  };
  for (const uint32_t version : {3U, 2U}) {
    ServerOutput output;
    auto *core = wl_global_create(server, &wl_output_interface, 2, &output, bind_output);
    CHECK(core && sync() && sync() && dimensions(9, 11, 540, 900));
    auto *manager = wl_global_create(server, &zxdg_output_manager_v1_interface,
                                     version, &output, bind_manager);
    CHECK(manager && sync() && sync() && sync() && output.logical);
    zxdg_output_v1_send_logical_position(output.logical, -1200, 22);
    zxdg_output_v1_send_logical_size(output.logical, 720, 1200);
    CHECK(sync() && dimensions(9, 11, 540, 900));
    if (version >= 3) {
      wl_output_send_done(output.core);
    } else {
      wl_output_send_done(output.core);
      CHECK(sync() && dimensions(9, 11, 540, 900));
      zxdg_output_v1_send_done(output.logical);
    }
    CHECK(sync() && dimensions(-1200, 22, 720, 1200));
    wl_global_destroy(core);
    wl_global_destroy(manager);
    CHECK(sync() && sync() && output.logical == nullptr);
    CHECK(plainroot_wayland_display_output_count(&client) == 0);
  }
  wl_registry_destroy(client.registry);
  wl_display_disconnect(client.connection);
  wl_display_destroy_clients(server);
  wl_display_destroy(server);
}
