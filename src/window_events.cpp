#include "internal.hpp"

#include <algorithm>

namespace plainroot::wayland::internal {

const xdg_surface_listener &xdg_surface_protocol_listener() {
  static const xdg_surface_listener listener = {
      surface_configure,
  };
  return listener;
}

const xdg_toplevel_listener &toplevel_protocol_listener() {
  static const xdg_toplevel_listener listener = {
      toplevel_configure,
      toplevel_close,
      toplevel_configure_bounds,
      toplevel_wm_capabilities,
  };
  return listener;
}

const wl_surface_listener &surface_protocol_listener() {
  static const wl_surface_listener listener = {
      surface_enter,
      surface_leave,
      surface_preferred_scale,
      surface_preferred_transform,
  };
  return listener;
}

const wl_callback_listener &frame_protocol_listener() {
  static const wl_callback_listener listener = {surface_frame_done};
  return listener;
}

const struct wp_presentation_listener &presentation_protocol_listener() {
  static const struct wp_presentation_listener listener = {
      presentation_clock_id};
  return listener;
}

const struct wp_presentation_feedback_listener &
presentation_feedback_protocol_listener() {
  static const struct wp_presentation_feedback_listener listener = {
      presentation_feedback_sync_output,
      presentation_feedback_presented,
      presentation_feedback_discarded,
  };
  return listener;
}

void destroy_window(plainroot_wayland_window *window) noexcept {
  if (window == nullptr) return;
  auto *display = window->display;
  if (display != nullptr) {
    if (display->keyboard_window == window) {
      display->keyboard_window = nullptr;
      window->keyboard_focused = false;
    }
    if (display->pointer_window == window) {
      display->pointer_window = nullptr;
      window->pointer_entered = false;
    }
    if (display->active_gesture.window_id == window->id) cancel_gesture(display);
    if (display->text_window == window->id) {
      plainroot_wayland_window_set_text_input_v1(window, nullptr);
      display->text_window = 0;
    }
    if (window->surface != nullptr) display->surfaces.erase(window->surface);
    if (display->popup_id == window->id) {
      display->popup_id = 0;
    } else if (display->popup_id != 0) {
      const auto found = display->windows.find(display->popup_id);
      if (found != display->windows.end() &&
          found->second->popup_parent_id == window->id) {
        auto *child = found->second.get();
        if (!child->close_requested)
          enqueue(display, make_event(PLAINROOT_WAYLAND_EVENT_WINDOW_CLOSE_REQUESTED,
                                      child->id));
        child->close_requested = true;
        destroy_window(child);
      }
    }
  }
  if (window->popup != nullptr) {
    xdg_popup_destroy(window->popup);
    window->popup = nullptr;
  }
  if (window->layer_surface != nullptr) {
    zwlr_layer_surface_v1_destroy(window->layer_surface);
    window->layer_surface = nullptr;
  }
  if (window->exported != nullptr) {
    zxdg_exported_v2_destroy(window->exported);
    window->exported = nullptr;
  }
#ifdef PLAINROOT_WAYLAND_HAS_XDG_DIALOG
  if (window->dialog != nullptr) {
    xdg_dialog_v1_destroy(window->dialog);
    window->dialog = nullptr;
  }
#endif
  if (window->imported_parent != nullptr) {
    zxdg_imported_v2_destroy(window->imported_parent);
    window->imported_parent = nullptr;
  }
  if (window->toplevel != nullptr) {
    xdg_toplevel_destroy(window->toplevel);
    window->toplevel = nullptr;
  }
  if (window->frame_callback != nullptr) {
    wl_callback_destroy(window->frame_callback);
    window->frame_callback = nullptr;
  }
  for (const auto &[feedback, sequence] : window->presentation_feedbacks) {
    (void)sequence;
    wp_presentation_feedback_destroy(feedback);
  }
  window->presentation_feedbacks.clear();
  if (window->xdg != nullptr) {
    xdg_surface_destroy(window->xdg);
    window->xdg = nullptr;
  }
  release_fractional_scale(window);
  if (window->surface != nullptr) {
    wl_surface_destroy(window->surface);
    window->surface = nullptr;
  }
}

void toplevel_configure(void *data, xdg_toplevel *, int32_t width,
                        int32_t height, wl_array *states) {
  auto *window = static_cast<plainroot_wayland_window *>(data);
  if (window == nullptr) return;
  window->pending_suspended = false;
#ifdef XDG_TOPLEVEL_STATE_SUSPENDED_SINCE_VERSION
  if (states != nullptr && states->size >= sizeof(uint32_t)) {
    const auto *first = static_cast<const uint32_t *>(states->data);
    const auto *end = first + states->size / sizeof(uint32_t);
    window->pending_suspended =
        std::find(first, end, XDG_TOPLEVEL_STATE_SUSPENDED) != end;
  }
#else
  (void)states;
#endif
  window->pending_width = width;
  window->pending_height = height;
}

void toplevel_close(void *data, xdg_toplevel *) {
  auto *window = static_cast<plainroot_wayland_window *>(data);
  if (window == nullptr) return;
  // Each compositor request can be vetoed independently by the application.
  window->close_requested = true;
  enqueue(window->display,
          make_event(PLAINROOT_WAYLAND_EVENT_WINDOW_CLOSE_REQUESTED, window->id));
}

void toplevel_configure_bounds(void *, xdg_toplevel *, int32_t, int32_t) {}
void toplevel_wm_capabilities(void *, xdg_toplevel *, wl_array *) {}

void exported_handle(void *data, zxdg_exported_v2 *, const char *handle) {
  auto *window = static_cast<plainroot_wayland_window *>(data);
  if (window == nullptr || handle == nullptr || *handle == '\0') return;
  try {
    window->exported_handle = handle;
  } catch (...) {
    if (window->display != nullptr)
      window->display->event_allocation_failed = true;
  }
}

void surface_configure(void *data, xdg_surface *surface, uint32_t serial) {
  auto *window = static_cast<plainroot_wayland_window *>(data);
  if (window == nullptr) return;
  xdg_surface_ack_configure(surface, serial);
  const uint32_t next_width = window->pending_width > 0
                                  ? static_cast<uint32_t>(window->pending_width)
                                  : window->width;
  const uint32_t next_height = window->pending_height > 0
                                   ? static_cast<uint32_t>(window->pending_height)
                                   : window->height;
  const bool size_changed = !window->configured || next_width != window->width ||
                            next_height != window->height;
  if (size_changed) ++window->generation;
  window->width = next_width;
  window->height = next_height;
  window->configured = true;
  if (size_changed) update_window_viewport(window);
  window->suspended = window->pending_suspended;
  auto event = make_event(PLAINROOT_WAYLAND_EVENT_WINDOW_CONFIGURED, window->id);
  event.width = static_cast<int32_t>(window->width);
  event.height = static_cast<int32_t>(window->height);
  event.scale = window->scale;
  enqueue(window->display, event);
}

void surface_enter(void *data, wl_surface *, wl_output *output_object) {
  auto *window = static_cast<plainroot_wayland_window *>(data);
  if (window == nullptr || output_object == nullptr) return;
  auto *display = window->display;
  const auto found = display->output_objects.find(output_object);
  if (found == display->output_objects.end()) return;
  bool inserted = false;
  try {
    inserted = window->entered_outputs.insert(found->second).second;
  } catch (...) {
    display->event_allocation_failed = true;
    return;
  }
  if (inserted) {
    enqueue(display, make_event(PLAINROOT_WAYLAND_EVENT_WINDOW_OUTPUT_ENTER,
                                window->id, found->second));
    update_window_scale(window);
  }
}

void surface_leave(void *data, wl_surface *, wl_output *output_object) {
  auto *window = static_cast<plainroot_wayland_window *>(data);
  if (window == nullptr || output_object == nullptr) return;
  auto *display = window->display;
  const auto found = display->output_objects.find(output_object);
  if (found == display->output_objects.end()) return;
  if (window->entered_outputs.erase(found->second) != 0) {
    enqueue(display, make_event(PLAINROOT_WAYLAND_EVENT_WINDOW_OUTPUT_LEAVE,
                                window->id, found->second));
    update_window_scale(window);
  }
}

void surface_preferred_scale(void *data, wl_surface *, int32_t scale) {
  auto *window = static_cast<plainroot_wayland_window *>(data);
  if (window == nullptr) return;
  window->preferred_scale = scale > 0 ? scale : 0;
  update_window_scale(window);
}

void surface_preferred_transform(void *, wl_surface *, uint32_t) {}

void surface_frame_done(void *data, wl_callback *callback, uint32_t) {
  auto *window = static_cast<plainroot_wayland_window *>(data);
  if (window == nullptr || window->frame_callback != callback) return;
  window->frame_callback = nullptr;
  wl_callback_destroy(callback);
  enqueue(window->display,
          make_event(PLAINROOT_WAYLAND_EVENT_WINDOW_FRAME_READY, window->id));
}

void presentation_clock_id(void *data, struct wp_presentation *,
                           uint32_t clock_id) {
  auto *display = static_cast<plainroot_wayland_display *>(data);
  if (display == nullptr) return;
  display->presentation_clock_id = clock_id;
  display->presentation_clock_id_valid = true;
}

void presentation_feedback_sync_output(
    void *, struct wp_presentation_feedback *, struct wl_output *) {}

void presentation_feedback_presented(
    void *data, struct wp_presentation_feedback *feedback,
    uint32_t seconds_high,
    uint32_t seconds_low, uint32_t nanoseconds,
    uint32_t refresh_nanoseconds, uint32_t sequence_high,
    uint32_t sequence_low, uint32_t flags) {
  auto *window = static_cast<plainroot_wayland_window *>(data);
  if (window == nullptr || window->display == nullptr || feedback == nullptr)
    return;
  const auto it = window->presentation_feedbacks.find(feedback);
  if (it == window->presentation_feedbacks.end()) {
    wp_presentation_feedback_destroy(feedback);
    return;
  }

  plainroot_wayland_presentation_feedback_v1 event{};
  event.struct_size = sizeof(event);
  event.outcome = PLAINROOT_WAYLAND_PRESENTATION_PRESENTED;
  event.window_id = window->id;
  event.frame_sequence = it->second;
  event.clock_id = window->display->presentation_clock_id;
  event.seconds_high = seconds_high;
  event.seconds_low = seconds_low;
  event.nanoseconds = nanoseconds;
  event.refresh_nanoseconds = refresh_nanoseconds;
  event.sequence_high = sequence_high;
  event.sequence_low = sequence_low;
  event.flags = flags;
  if (window->pending_presentation_feedback_sequence == it->second)
    window->pending_presentation_feedback_sequence = 0;
  window->presentation_feedbacks.erase(it);
  wp_presentation_feedback_destroy(feedback);
  try {
    window->display->presentation_feedback_events.push_back(event);
  } catch (...) {
    window->display->event_allocation_failed = true;
  }
}

void presentation_feedback_discarded(
    void *data, struct wp_presentation_feedback *feedback) {
  auto *window = static_cast<plainroot_wayland_window *>(data);
  if (window == nullptr || window->display == nullptr || feedback == nullptr)
    return;
  const auto it = window->presentation_feedbacks.find(feedback);
  if (it == window->presentation_feedbacks.end()) {
    wp_presentation_feedback_destroy(feedback);
    return;
  }

  plainroot_wayland_presentation_feedback_v1 event{};
  event.struct_size = sizeof(event);
  event.outcome = PLAINROOT_WAYLAND_PRESENTATION_DISCARDED;
  event.window_id = window->id;
  event.frame_sequence = it->second;
  if (window->pending_presentation_feedback_sequence == it->second)
    window->pending_presentation_feedback_sequence = 0;
  window->presentation_feedbacks.erase(it);
  wp_presentation_feedback_destroy(feedback);
  try {
    window->display->presentation_feedback_events.push_back(event);
  } catch (...) {
    window->display->event_allocation_failed = true;
  }
}

void update_window_scale(plainroot_wayland_window *window) {
  if (window == nullptr || window->display == nullptr) return;
  float scale = window->preferred_scale > 0
                    ? static_cast<float>(window->preferred_scale)
                    : 1.0F;
  if (window->preferred_scale <= 0) {
    for (const auto id : window->entered_outputs) {
      const auto output = window->display->outputs.find(id);
      if (output != window->display->outputs.end())
        scale = std::max(scale, static_cast<float>(output->second->scale));
    }
  }
  if (window->surface != nullptr && wl_surface_get_version(window->surface) <
      WL_SURFACE_SET_BUFFER_SCALE_SINCE_VERSION)
    scale = 1.0F;
  if (window->fractional_scale_units != 0)
    scale = static_cast<float>(window->fractional_scale_units) /
            fractional_scale_denominator;
  if (scale == window->scale) return;
  window->scale = scale;
  if (window->surface != nullptr && window->fractional_scale_units == 0 &&
      wl_surface_get_version(window->surface) >= WL_SURFACE_SET_BUFFER_SCALE_SINCE_VERSION)
    wl_surface_set_buffer_scale(window->surface,
                                std::max(1, static_cast<int32_t>(scale)));
  ++window->generation;
  auto event = make_event(PLAINROOT_WAYLAND_EVENT_WINDOW_SCALE_CHANGED,
                          window->id);
  event.scale = scale;
  event.width = static_cast<int32_t>(window->width);
  event.height = static_cast<int32_t>(window->height);
  enqueue(window->display, event);
}

}  // namespace plainroot::wayland::internal
