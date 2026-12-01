#include "internal.hpp"
#include "pointer-gestures-client-protocol.h"

namespace plainroot::wayland::internal {
namespace {
void finish(plainroot_wayland_display *display, uint32_t kind, uint32_t time, bool cancelled) {
  auto &event = display->active_gesture;
  if (!event.window_id || event.type != kind) return;
  event.time_milliseconds = time;
  event.gesture_phase = cancelled ? PLAINROOT_WAYLAND_GESTURE_CANCEL : PLAINROOT_WAYLAND_GESTURE_END;
  event.delta_x = event.delta_y = event.gesture_rotation_degrees = 0;
  enqueue(display, event);
  event = {};
}

void begin(void *data, uint32_t kind, uint32_t time, wl_surface *surface, uint32_t fingers) {
  auto *display = static_cast<plainroot_wayland_display *>(data);
  cancel_gesture(display);
  auto found = display->surfaces.find(surface);
  if (found == display->surfaces.end() || fingers == 0) return;
  auto &event = display->active_gesture;
  event = make_event(kind, found->second->id);
  event.gesture_phase = PLAINROOT_WAYLAND_GESTURE_BEGIN;
  event.gesture_fingers = fingers;
  event.time_milliseconds = time;
  event.scale = 1;
  enqueue(display, event);
}

void update(void *data, uint32_t kind, uint32_t time, wl_fixed_t dx, wl_fixed_t dy,
            double scale, double rotation) {
  auto *display = static_cast<plainroot_wayland_display *>(data);
  auto &event = display->active_gesture;
  if (!event.window_id || event.type != kind) return;
  event.time_milliseconds = time;
  event.gesture_phase = PLAINROOT_WAYLAND_GESTURE_UPDATE;
  event.delta_x = static_cast<float>(wl_fixed_to_double(dx));
  event.delta_y = static_cast<float>(wl_fixed_to_double(dy));
  event.scale = static_cast<float>(scale);
  event.gesture_rotation_degrees = static_cast<float>(rotation);
  enqueue(display, event);
}

const zwp_pointer_gesture_swipe_v1_listener swipe_listener{
    [](void *data, zwp_pointer_gesture_swipe_v1 *, uint32_t, uint32_t time,
       wl_surface *surface, uint32_t fingers) {
      begin(data, PLAINROOT_WAYLAND_EVENT_POINTER_SWIPE, time, surface, fingers);
    },
    [](void *data, zwp_pointer_gesture_swipe_v1 *, uint32_t time, wl_fixed_t dx, wl_fixed_t dy) {
      update(data, PLAINROOT_WAYLAND_EVENT_POINTER_SWIPE, time, dx, dy, 1, 0);
    },
    [](void *data, zwp_pointer_gesture_swipe_v1 *, uint32_t, uint32_t time, int32_t cancelled) {
      finish(static_cast<plainroot_wayland_display *>(data), PLAINROOT_WAYLAND_EVENT_POINTER_SWIPE,
             time, cancelled != 0);
    }};
const zwp_pointer_gesture_pinch_v1_listener pinch_listener{
    [](void *data, zwp_pointer_gesture_pinch_v1 *, uint32_t, uint32_t time,
       wl_surface *surface, uint32_t fingers) {
      begin(data, PLAINROOT_WAYLAND_EVENT_POINTER_PINCH, time, surface, fingers);
    },
    [](void *data, zwp_pointer_gesture_pinch_v1 *, uint32_t time, wl_fixed_t dx, wl_fixed_t dy,
       wl_fixed_t scale, wl_fixed_t rotation) {
      update(data, PLAINROOT_WAYLAND_EVENT_POINTER_PINCH, time, dx, dy,
             wl_fixed_to_double(scale), wl_fixed_to_double(rotation));
    },
    [](void *data, zwp_pointer_gesture_pinch_v1 *, uint32_t, uint32_t time, int32_t cancelled) {
      finish(static_cast<plainroot_wayland_display *>(data), PLAINROOT_WAYLAND_EVENT_POINTER_PINCH,
             time, cancelled != 0);
    }};
}  // namespace

void cancel_gesture(plainroot_wayland_display *display) {
  const auto &active = display->active_gesture;
  finish(display, active.type, active.time_milliseconds, true);
}
void bind_gestures(plainroot_wayland_display *display) {
  if (!display->pointer || !display->gesture_manager || display->swipe) return;
  display->swipe = zwp_pointer_gestures_v1_get_swipe_gesture(display->gesture_manager, display->pointer);
  display->pinch = zwp_pointer_gestures_v1_get_pinch_gesture(display->gesture_manager, display->pointer);
  if (!display->swipe || !display->pinch ||
      zwp_pointer_gesture_swipe_v1_add_listener(display->swipe, &swipe_listener, display) ||
      zwp_pointer_gesture_pinch_v1_add_listener(display->pinch, &pinch_listener, display)) {
    release_gestures(display);
  }
}
void release_gestures(plainroot_wayland_display *display) {
  cancel_gesture(display);
  if (display->swipe) zwp_pointer_gesture_swipe_v1_destroy(display->swipe);
  if (display->pinch) zwp_pointer_gesture_pinch_v1_destroy(display->pinch);
  display->swipe = nullptr;
  display->pinch = nullptr;
}
void release_gesture_manager(plainroot_wayland_display *display) {
  release_gestures(display);
  if (!display->gesture_manager) return;
  if (zwp_pointer_gestures_v1_get_version(display->gesture_manager) >=
      ZWP_POINTER_GESTURES_V1_RELEASE_SINCE_VERSION)
    zwp_pointer_gestures_v1_release(display->gesture_manager);
  else
    zwp_pointer_gestures_v1_destroy(display->gesture_manager);
  display->gesture_manager = nullptr;
  display->gesture_manager_name = 0;
}
}  // namespace plainroot::wayland::internal

extern "C" int plainroot_wayland_display_has_pointer_gestures_v1(
    const plainroot_wayland_display *display) {
  return plainroot::wayland::internal::owner_thread(display) && display->swipe && display->pinch;
}
