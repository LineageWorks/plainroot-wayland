#include "internal.hpp"
#include "pointer-gestures-server-protocol.h"
#include <wayland-server.h>
#include <sys/socket.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {
struct ServerSeat {
  wl_resource *seat{}, *pointer{}, *swipe{}, *pinch{};
  unsigned swipes_created{}, pinches_created{}, gestures_destroyed{}, pointers_released{};
};

ServerSeat &seat_for(wl_resource *r) {
  return *static_cast<ServerSeat *>(wl_resource_get_user_data(r));
}
void destroy(wl_client *, wl_resource *r) { wl_resource_destroy(r); }
void count_destroy(wl_resource *r) { ++seat_for(r).gestures_destroyed; }

void bind_seat(wl_client *client, void *data, uint32_t version, uint32_t id) {
  auto &s = *static_cast<ServerSeat *>(data);
  static constexpr auto requests = [] {
    struct wl_seat_interface impl{};
    impl.get_pointer = [](wl_client *client, wl_resource *r, uint32_t id) {
      auto &s = seat_for(r);
      static constexpr auto pointer_requests = [] {
        struct wl_pointer_interface impl{};
        impl.release = [](wl_client *, wl_resource *r) {
          ++seat_for(r).pointers_released;
          wl_resource_destroy(r);
        };
        return impl;
      }();
      s.pointer = wl_resource_create(client, &wl_pointer_interface, wl_resource_get_version(r), id);
      wl_resource_set_implementation(s.pointer, &pointer_requests, &s, nullptr);
    };
    return impl;
  }();
  s.seat = wl_resource_create(client, &wl_seat_interface, version, id);
  wl_resource_set_implementation(s.seat, &requests, &s, nullptr);
  wl_seat_send_capabilities(s.seat, 0);
}

void bind_manager(wl_client *client, void *data, uint32_t version, uint32_t id) {
  auto *manager = wl_resource_create(client, &zwp_pointer_gestures_v1_interface, version, id);
  static constexpr auto requests = [] {
    struct zwp_pointer_gestures_v1_interface impl{};
    impl.get_swipe_gesture = [](wl_client *client, wl_resource *r, uint32_t id, wl_resource *) {
      static const struct zwp_pointer_gesture_swipe_v1_interface requests{destroy};
      auto &s = seat_for(r);
      ++s.swipes_created;
      s.swipe = wl_resource_create(client, &zwp_pointer_gesture_swipe_v1_interface,
                                   wl_resource_get_version(r), id);
      wl_resource_set_implementation(s.swipe, &requests, &s, count_destroy);
    };
    impl.get_pinch_gesture = [](wl_client *client, wl_resource *r, uint32_t id, wl_resource *) {
      static const struct zwp_pointer_gesture_pinch_v1_interface requests{destroy};
      auto &s = seat_for(r);
      ++s.pinches_created;
      s.pinch = wl_resource_create(client, &zwp_pointer_gesture_pinch_v1_interface,
                                   wl_resource_get_version(r), id);
      wl_resource_set_implementation(s.pinch, &requests, &s, count_destroy);
    };
    impl.release = destroy;
    return impl;
  }();
  wl_resource_set_implementation(manager, &requests, data, nullptr);
}

bool check_legacy_size(plainroot_wayland_display &display, size_t size) {
  auto key = plainroot::wayland::internal::make_event(PLAINROOT_WAYLAND_EVENT_KEY, 3);
  key.input_serial = 187;
  plainroot::wayland::internal::enqueue(&display, key);
  plainroot_wayland_event_v1 out;
  std::memset(&out, 0xa5, sizeof(out));
  out.struct_size = size;
  if (!plainroot_wayland_display_next_event(&display, &out) || out.type != key.type ||
      out.struct_size != size || (size >= offsetof(decltype(out), gesture_phase) && out.input_serial != 187))
    return false;
  auto *bytes = reinterpret_cast<const unsigned char *>(&out);
  return std::all_of(bytes + size, bytes + sizeof(out), [](unsigned char c) { return c == 0xa5; });
}
}  // namespace

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr); return 1; } } while (false)

int main() {
  using namespace plainroot::wayland::internal;
  int sockets[2];
  CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets) == 0);
  auto *server = wl_display_create();
  CHECK(server);
  auto *peer = wl_client_create(server, sockets[0]);
  CHECK(peer);
  ServerSeat s;
  auto *seat_global = wl_global_create(server, &wl_seat_interface, 5, &s, bind_seat);
  CHECK(seat_global);
  auto *manager = wl_global_create(server, &zwp_pointer_gestures_v1_interface, 2, &s, bind_manager);
  CHECK(manager);
  plainroot_wayland_display d{};
  d.owner_thread = std::this_thread::get_id();
  d.connection = wl_display_connect_to_fd(sockets[1]);
  CHECK(d.connection);
  auto send = [&] {
    return wl_display_flush(d.connection) >= 0 && wl_event_loop_dispatch(wl_display_get_event_loop(server), 0) >= 0;
  };
  auto dispatch = [&] {
    wl_display_flush_clients(server);
    return wl_display_dispatch(d.connection) >= 0;
  };
  d.registry = wl_display_get_registry(d.connection);
  const wl_registry_listener registry{registry_global, registry_global_remove};
  CHECK(wl_registry_add_listener(d.registry, &registry, &d) == 0);
  CHECK(send() && dispatch() && send() && dispatch());
  CHECK(!plainroot_wayland_display_has_pointer_gestures_v1(&d));
  wl_seat_send_capabilities(s.seat, WL_SEAT_CAPABILITY_POINTER);
  CHECK(dispatch() && send() && plainroot_wayland_display_has_pointer_gestures_v1(&d));
  CHECK(s.swipes_created == 1 && s.pinches_created == 1);

  auto *surface = wl_proxy_create(reinterpret_cast<wl_proxy *>(d.connection), &wl_surface_interface);
  CHECK(surface);
  auto *server_surface = wl_resource_create(peer, &wl_surface_interface, 1, wl_proxy_get_id(surface));
  CHECK(server_surface);
  plainroot_wayland_window window{};
  window.id = 17;
  window.display = &d;
  window.surface = reinterpret_cast<wl_surface *>(surface);
  d.surfaces.emplace(window.surface, &window);
  const auto swipe = PLAINROOT_WAYLAND_EVENT_POINTER_SWIPE;
  const auto pinch = PLAINROOT_WAYLAND_EVENT_POINTER_PINCH;
  plainroot_wayland_event_v1 e{};
  auto next = [&](uint32_t type, uint32_t phase = 0) {
    e.struct_size = sizeof(e);
    return plainroot_wayland_display_next_event(&d, &e) && e.window_id == window.id &&
           e.type == type && e.gesture_phase == phase;
  };
  wl_pointer_send_enter(s.pointer, 1, server_surface, 0, 0);
  zwp_pointer_gesture_swipe_v1_send_begin(s.swipe, 2, 10, server_surface, 3);
  zwp_pointer_gesture_swipe_v1_send_update(s.swipe, 11, wl_fixed_from_double(2.5), wl_fixed_from_int(-3));
  zwp_pointer_gesture_swipe_v1_send_end(s.swipe, 3, 12, 0);
  CHECK(dispatch() && next(PLAINROOT_WAYLAND_EVENT_POINTER_ENTER));
  CHECK(next(swipe, PLAINROOT_WAYLAND_GESTURE_BEGIN) && e.gesture_fingers == 3 && e.scale == 1 && e.input_serial == 0);
  CHECK(next(swipe, PLAINROOT_WAYLAND_GESTURE_UPDATE) && e.delta_x == 2.5f && e.delta_y == -3);
  CHECK(next(swipe, PLAINROOT_WAYLAND_GESTURE_END) && e.delta_x == 0 && e.time_milliseconds == 12);

  zwp_pointer_gesture_pinch_v1_send_begin(s.pinch, 4, 13, server_surface, 2);
  zwp_pointer_gesture_pinch_v1_send_update(s.pinch, 14, 0, 0, wl_fixed_from_double(1.25), wl_fixed_from_double(-12.5));
  zwp_pointer_gesture_pinch_v1_send_end(s.pinch, 5, 15, 1);
  CHECK(dispatch() && next(pinch, PLAINROOT_WAYLAND_GESTURE_BEGIN) && e.scale == 1);
  CHECK(next(pinch, PLAINROOT_WAYLAND_GESTURE_UPDATE) && e.scale == 1.25f && e.gesture_rotation_degrees == -12.5f);
  CHECK(next(pinch, PLAINROOT_WAYLAND_GESTURE_CANCEL) && e.scale == 1.25f && e.gesture_rotation_degrees == 0);

  zwp_pointer_gesture_swipe_v1_send_begin(s.swipe, 6, 16, server_surface, 4);
  wl_pointer_send_leave(s.pointer, 7, server_surface);
  zwp_pointer_gesture_swipe_v1_send_end(s.swipe, 8, 17, 0);
  CHECK(dispatch() && next(swipe, PLAINROOT_WAYLAND_GESTURE_BEGIN));
  CHECK(next(swipe, PLAINROOT_WAYLAND_GESTURE_CANCEL) && next(PLAINROOT_WAYLAND_EVENT_POINTER_LEAVE) && d.events.empty());

  wl_pointer_send_enter(s.pointer, 9, server_surface, 0, 0);
  zwp_pointer_gesture_pinch_v1_send_begin(s.pinch, 10, 18, server_surface, 2);
  wl_seat_send_capabilities(s.seat, 0);
  CHECK(dispatch() && next(PLAINROOT_WAYLAND_EVENT_POINTER_ENTER) && next(pinch, PLAINROOT_WAYLAND_GESTURE_BEGIN));
  CHECK(next(pinch, PLAINROOT_WAYLAND_GESTURE_CANCEL) && next(PLAINROOT_WAYLAND_EVENT_POINTER_LEAVE));
  CHECK(!plainroot_wayland_display_has_pointer_gestures_v1(&d) && send() && s.gestures_destroyed == 2);
  CHECK(s.pointers_released == 1);
  wl_seat_send_capabilities(s.seat, WL_SEAT_CAPABILITY_POINTER);
  CHECK(dispatch() && send() && s.swipes_created == 2 && s.pinches_created == 2);
  wl_global_destroy(manager);
  CHECK(dispatch() && send() && !plainroot_wayland_display_has_pointer_gestures_v1(&d) && s.gestures_destroyed == 4);
  CHECK(wl_global_create(server, &zwp_pointer_gestures_v1_interface, 1, &s, bind_manager));
  CHECK(dispatch() && send() && plainroot_wayland_display_has_pointer_gestures_v1(&d));
  CHECK(s.swipes_created == 3 && s.pinches_created == 3);

  constexpr size_t serial_end = offsetof(decltype(e), input_serial) + sizeof(e.input_serial);
  constexpr size_t previous_size = (serial_end + alignof(decltype(e)) - 1) / alignof(decltype(e)) * alignof(decltype(e));
  CHECK(check_legacy_size(d, offsetof(decltype(e), input_serial)));
  CHECK(check_legacy_size(d, previous_size));
  zwp_pointer_gesture_swipe_v1_send_begin(s.swipe, 11, 19, server_surface, 3);
  wl_global_destroy(seat_global);
  CHECK(dispatch() && next(swipe, PLAINROOT_WAYLAND_GESTURE_BEGIN) && next(swipe, PLAINROOT_WAYLAND_GESTURE_CANCEL));
  CHECK(!d.seat && !plainroot_wayland_display_has_pointer_gestures_v1(&d));
  CHECK(send() && s.gestures_destroyed == 6 && s.pointers_released == 2);
  release_gesture_manager(&d);
  wl_registry_destroy(d.registry);
  wl_proxy_destroy(surface);
  wl_display_disconnect(d.connection);
  wl_display_destroy_clients(server);
  wl_display_destroy(server);
}
