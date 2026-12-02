#include "internal.hpp"

#include <cerrno>
#include <cstring>
#include <poll.h>

namespace {

uint64_t next_frame_sequence(const plainroot_wayland_window *window) {
  uint64_t sequence = window->next_frame_sequence + 1;
  if (sequence == 0) ++sequence;
  return sequence;
}

bool queue_presentation_feedback(plainroot_wayland_window *window,
                                 uint64_t sequence) {
  auto *display = window->display;
  if (display->presentation == nullptr ||
      !display->presentation_global_available)
    return false;
  auto *feedback = wp_presentation_feedback(display->presentation,
                                            window->surface);
  if (feedback == nullptr ||
      wp_presentation_feedback_add_listener(
          feedback,
          &plainroot::wayland::internal::
               presentation_feedback_protocol_listener(),
          window) != 0) {
    if (feedback != nullptr) wp_presentation_feedback_destroy(feedback);
    return false;
  }
  try {
    window->presentation_feedbacks.emplace(feedback, sequence);
  } catch (...) {
    wp_presentation_feedback_destroy(feedback);
    display->event_allocation_failed = true;
    return false;
  }
  window->pending_presentation_feedback_sequence = sequence;
  return true;
}

void imported_parent_destroyed(void *data, zxdg_imported_v2 *imported) {
  auto *window = static_cast<plainroot_wayland_window *>(data);
  if (window == nullptr || window->imported_parent != imported) return;
  zxdg_imported_v2_destroy(imported);
  window->imported_parent = nullptr;
  if (!window->close_requested) {
    window->close_requested = true;
    plainroot::wayland::internal::enqueue(
        window->display,
        plainroot::wayland::internal::make_event(
            PLAINROOT_WAYLAND_EVENT_WINDOW_CLOSE_REQUESTED, window->id));
  }
}

const zxdg_imported_v2_listener &imported_parent_listener() {
  static const zxdg_imported_v2_listener listener = {
      imported_parent_destroyed,
  };
  return listener;
}

}  // namespace

extern "C" {

static int create_toplevel(
    plainroot_wayland_display *display, plainroot_wayland_window *parent,
    const plainroot_wayland_window_options_v1 *options,
    plainroot_wayland_window **result, char *error_buffer,
    size_t error_buffer_size) {
  using namespace plainroot::wayland::internal;
  if (result != nullptr) *result = nullptr;
  if (display == nullptr || result == nullptr || !owner_thread(display) ||
      display->compositor == nullptr || display->wm_base == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "a valid initialized Wayland display is required");
    return 0;
  }
  constexpr auto legacy_options_size =
      offsetof(plainroot_wayland_window_options_v1, maximum_width);
  if (options != nullptr && options->struct_size < legacy_options_size) {
    set_error(error_buffer, error_buffer_size,
              "window options have an unsupported structure size");
    return 0;
  }
  constexpr size_t size_limits_size =
      offsetof(plainroot_wayland_window_options_v1, maximum_height) +
      sizeof(uint32_t);
  constexpr size_t parent_handle_size =
      offsetof(plainroot_wayland_window_options_v1, parent_window_handle) +
      sizeof(const char *);
  constexpr size_t modal_size =
      offsetof(plainroot_wayland_window_options_v1, modal) +
      sizeof(uint32_t);
  const bool has_size_limits =
      options != nullptr && options->struct_size >= size_limits_size;
  const bool has_parent_handle =
      options != nullptr && options->struct_size >= parent_handle_size;
  const bool has_modal = options != nullptr && options->struct_size >= modal_size;
  const bool foreign_parent = has_parent_handle && options->parent_window_handle != nullptr &&
                              options->parent_window_handle[0] != '\0';
  if (parent != nullptr &&
      (parent->display != display || parent->toplevel == nullptr ||
       foreign_parent)) {
    set_error(error_buffer, error_buffer_size, "invalid local transient parent");
    return 0;
  }
  const bool modal_requested = has_modal && options->modal != 0 &&
                               (parent != nullptr || foreign_parent);
  if (options != nullptr && has_modal && options->modal > 1U) {
    set_error(error_buffer, error_buffer_size,
              "window modal hint must be zero or one");
    return 0;
  }
  if (options != nullptr && has_parent_handle &&
      options->parent_window_handle != nullptr) {
    size_t handle_length = 0;
    while (handle_length <= 4096U &&
           options->parent_window_handle[handle_length] != '\0')
      ++handle_length;
    if (handle_length > 4096U) {
      set_error(error_buffer, error_buffer_size,
                "parent window handle exceeds the supported length");
      return 0;
    }
  }
  if (options != nullptr &&
      (options->initial_width > static_cast<uint32_t>(INT32_MAX) ||
       options->initial_height > static_cast<uint32_t>(INT32_MAX) ||
       options->minimum_width > static_cast<uint32_t>(INT32_MAX) ||
       options->minimum_height > static_cast<uint32_t>(INT32_MAX) ||
       (has_size_limits &&
        (options->maximum_width > static_cast<uint32_t>(INT32_MAX) ||
         options->maximum_height > static_cast<uint32_t>(INT32_MAX) ||
         (options->maximum_width != 0 &&
          options->maximum_width < options->minimum_width) ||
         (options->maximum_height != 0 &&
          options->maximum_height < options->minimum_height))))) {
    set_error(error_buffer, error_buffer_size,
              "window dimensions or size limits are invalid");
    return 0;
  }

  std::unique_ptr<plainroot_wayland_window> window;
  try {
    window = std::make_unique<plainroot_wayland_window>();
    window->display = display;
    window->id = display->next_window_id++;
    if (options != nullptr) {
      window->title = options->title == nullptr ? "" : options->title;
      window->app_id = options->app_id == nullptr ? "" : options->app_id;
      if (options->initial_width != 0) window->width = options->initial_width;
      if (options->initial_height != 0)
        window->height = options->initial_height;
      window->minimum_width = options->minimum_width;
      window->minimum_height = options->minimum_height;
      if (has_size_limits) {
        window->maximum_width = options->maximum_width;
        window->maximum_height = options->maximum_height;
      }
    }
    if (window->title.empty()) window->title = "PlainrootDE Application";
    if (window->app_id.empty()) window->app_id = "org.plainroot.Application";

    window->surface = wl_compositor_create_surface(display->compositor);
    if (window->surface == nullptr ||
        wl_surface_add_listener(window->surface, &surface_protocol_listener(),
                                window.get()) != 0) {
      set_error(error_buffer, error_buffer_size,
                "unable to create a Wayland surface");
      destroy_window(window.get());
      return 0;
    }
    attach_fractional_scale(window.get());
    window->xdg = xdg_wm_base_get_xdg_surface(display->wm_base,
                                              window->surface);
    if (window->xdg == nullptr ||
        xdg_surface_add_listener(window->xdg,
                                 &xdg_surface_protocol_listener(),
                                 window.get()) != 0) {
      set_error(error_buffer, error_buffer_size,
                "unable to create an xdg surface");
      destroy_window(window.get());
      return 0;
    }
    window->toplevel = xdg_surface_get_toplevel(window->xdg);
    if (window->toplevel == nullptr ||
        xdg_toplevel_add_listener(window->toplevel,
                                  &toplevel_protocol_listener(),
                                  window.get()) != 0) {
      set_error(error_buffer, error_buffer_size,
                "unable to create an xdg toplevel");
      destroy_window(window.get());
      return 0;
    }

    if (display->xdg_exporter != nullptr) {
      window->exported = zxdg_exporter_v2_export_toplevel(
          display->xdg_exporter, window->surface);
      if (window->exported != nullptr) {
        static const zxdg_exported_v2_listener exported_listener = {
            plainroot::wayland::internal::exported_handle,
        };
        if (zxdg_exported_v2_add_listener(window->exported,
                                          &exported_listener,
                                          window.get()) != 0) {
          zxdg_exported_v2_destroy(window->exported);
          window->exported = nullptr;
        }
      }
    }

    if (parent != nullptr) xdg_toplevel_set_parent(window->toplevel, parent->toplevel);

    if (has_parent_handle && options->parent_window_handle != nullptr &&
        options->parent_window_handle[0] != '\0' &&
        display->xdg_importer != nullptr) {
      window->imported_parent = zxdg_importer_v2_import_toplevel(
          display->xdg_importer, options->parent_window_handle);
      if (window->imported_parent != nullptr &&
          zxdg_imported_v2_add_listener(window->imported_parent,
                                        &imported_parent_listener(),
                                        window.get()) != 0) {
        zxdg_imported_v2_destroy(window->imported_parent);
        window->imported_parent = nullptr;
      }
      if (window->imported_parent != nullptr)
        zxdg_imported_v2_set_parent_of(window->imported_parent,
                                       window->surface);
    }
    if (modal_requested && parent == nullptr && window->imported_parent == nullptr) {
      set_error(error_buffer, error_buffer_size,
                "unable to import the requested modal parent window");
      destroy_window(window.get());
      return 0;
    }
#ifdef PLAINROOT_WAYLAND_HAS_XDG_DIALOG
    if (modal_requested && parent == nullptr && display->xdg_dialog_manager == nullptr) {
      set_error(error_buffer, error_buffer_size,
                "the compositor does not expose modal dialog support");
      destroy_window(window.get());
      return 0;
    }
    if (modal_requested && display->xdg_dialog_manager != nullptr) {
      window->dialog = xdg_wm_dialog_v1_get_xdg_dialog(
          display->xdg_dialog_manager, window->toplevel);
      if (window->dialog == nullptr) {
        set_error(error_buffer, error_buffer_size,
                  "unable to create the compositor modal dialog handle");
        destroy_window(window.get());
        return 0;
      }
      xdg_dialog_v1_set_modal(window->dialog);
    }
#else
    if (modal_requested && parent == nullptr) {
      set_error(error_buffer, error_buffer_size,
                "this build does not include modal dialog protocol support");
      destroy_window(window.get());
      return 0;
    }
#endif

    xdg_toplevel_set_title(window->toplevel, window->title.c_str());
    xdg_toplevel_set_app_id(window->toplevel, window->app_id.c_str());
    xdg_toplevel_set_min_size(window->toplevel,
                              static_cast<int32_t>(window->minimum_width),
                              static_cast<int32_t>(window->minimum_height));
    xdg_toplevel_set_max_size(window->toplevel,
                              static_cast<int32_t>(window->maximum_width),
                              static_cast<int32_t>(window->maximum_height));
    auto *raw_window = window.get();
    const auto [window_it, inserted] =
        display->windows.emplace(window->id, nullptr);
    if (!inserted) {
      set_error(error_buffer, error_buffer_size,
                "unable to allocate a unique Wayland window identifier");
      destroy_window(window.get());
      return 0;
    }
    window_it->second = std::move(window);
    try {
      display->surfaces.emplace(raw_window->surface, raw_window);
    } catch (...) {
      destroy_window(raw_window);
      display->windows.erase(window_it);
      throw;
    }
    wl_surface_commit(raw_window->surface);
    *result = raw_window;
    return 1;
  } catch (...) {
    if (window != nullptr) destroy_window(window.get());
    set_error(error_buffer, error_buffer_size,
              "unable to allocate a Wayland window");
    return 0;
  }
}

int plainroot_wayland_window_create(
    plainroot_wayland_display *display, const plainroot_wayland_window_options_v1 *options,
    plainroot_wayland_window **result, char *error_buffer, size_t error_buffer_size) {
  return create_toplevel(display, nullptr, options, result, error_buffer, error_buffer_size);
}

int plainroot_wayland_window_create_transient_v1(
    plainroot_wayland_window *parent, const plainroot_wayland_window_options_v1 *options,
    plainroot_wayland_window **result, char *error_buffer, size_t error_buffer_size) {
  return create_toplevel(parent ? parent->display : nullptr, parent, options, result,
                         error_buffer, error_buffer_size);
}

void plainroot_wayland_window_destroy(plainroot_wayland_window *window) {
  if (window == nullptr || !plainroot::wayland::internal::owner_thread(
                               window->display))
    return;
  auto *display = window->display;
  const auto found = display->windows.find(window->id);
  if (found == display->windows.end()) return;
  plainroot::wayland::internal::destroy_window(found->second.get());
  display->windows.erase(found);

  // Persistent Wayland clients (including portal backends) may keep their
  // display connection open after destroying the last toplevel. Flush now so
  // the compositor receives the xdg_toplevel/xdg_surface destroy requests even
  // when the client has no remaining windows to drive another event dispatch.
  if (wl_display_flush(display->connection) < 0 && errno == EAGAIN) {
    pollfd writable{};
    writable.fd = wl_display_get_fd(display->connection);
    writable.events = POLLOUT;
    int ready = 0;
    do {
      ready = poll(&writable, 1, 100);
    } while (ready < 0 && errno == EINTR);
    if (ready > 0 && (writable.revents & POLLOUT) != 0)
      (void)wl_display_flush(display->connection);
  }
}

int plainroot_wayland_window_get_state(
    const plainroot_wayland_window *window,
    plainroot_wayland_window_state_v1 *state) {
  if (window == nullptr || state == nullptr ||
      state->struct_size < sizeof(plainroot_wayland_window_state_v1) ||
      !plainroot::wayland::internal::owner_thread(window->display))
    return 0;
  state->flags = 0;
  if (window->suspended) state->flags |= PLAINROOT_WAYLAND_WINDOW_SUSPENDED;
  if (window->configured) state->flags |= PLAINROOT_WAYLAND_WINDOW_CONFIGURED;
  if (window->close_requested)
    state->flags |= PLAINROOT_WAYLAND_WINDOW_CLOSE_REQUESTED;
  if (window->keyboard_focused)
    state->flags |= PLAINROOT_WAYLAND_WINDOW_KEYBOARD_FOCUSED;
  if (window->pointer_entered)
    state->flags |= PLAINROOT_WAYLAND_WINDOW_POINTER_ENTERED;
  state->window_id = window->id;
  state->generation = window->generation;
  state->width = window->width;
  state->height = window->height;
  state->scale = window->scale;
  return 1;
}

int plainroot_wayland_window_get_buffer_size_v1(
    const plainroot_wayland_window *window, uint32_t *width, uint32_t *height) {
  using namespace plainroot::wayland::internal;
  if (window == nullptr || width == nullptr || height == nullptr ||
      !owner_thread(window->display) || !window->configured)
    return 0;
  const auto to_pixels = [window](uint32_t logical) {
    if (window->fractional_scale_units == 0)
      return logical * static_cast<uint64_t>(window->scale);
    return (logical * static_cast<uint64_t>(window->fractional_scale_units) +
            fractional_scale_denominator / 2) / fractional_scale_denominator;
  };
  const auto pixel_width = to_pixels(window->width);
  const auto pixel_height = to_pixels(window->height);
  if (pixel_width == 0 || pixel_width > UINT32_MAX ||
      pixel_height == 0 || pixel_height > UINT32_MAX)
    return 0;
  *width = static_cast<uint32_t>(pixel_width);
  *height = static_cast<uint32_t>(pixel_height);
  return 1;
}

uint64_t plainroot_wayland_window_id(const plainroot_wayland_window *window) {
  return window == nullptr ||
                 !plainroot::wayland::internal::owner_thread(window->display)
             ? 0
             : window->id;
}

int plainroot_wayland_window_set_title(plainroot_wayland_window *window,
                                     const char *title) {
  if (window == nullptr || title == nullptr || window->toplevel == nullptr ||
      !plainroot::wayland::internal::owner_thread(window->display))
    return 0;
  try {
    window->title = title;
    xdg_toplevel_set_title(window->toplevel, window->title.c_str());
    return 1;
  } catch (...) {
    return 0;
  }
}

int plainroot_wayland_window_set_minimum_size(plainroot_wayland_window *window,
                                            uint32_t width,
                                            uint32_t height) {
  if (window == nullptr || window->toplevel == nullptr ||
      width > static_cast<uint32_t>(INT32_MAX) ||
      height > static_cast<uint32_t>(INT32_MAX) ||
      !plainroot::wayland::internal::owner_thread(window->display))
    return 0;
  window->minimum_width = width;
  window->minimum_height = height;
  xdg_toplevel_set_min_size(window->toplevel, static_cast<int32_t>(width),
                            static_cast<int32_t>(height));
  return 1;
}

int plainroot_wayland_window_get_exported_handle_v1(
    const plainroot_wayland_window *window, char *handle_buffer,
    size_t handle_buffer_size, size_t *handle_length) {
  if (handle_length != nullptr) *handle_length = 0;
  if (window == nullptr || handle_buffer == nullptr || handle_length == nullptr ||
      !plainroot::wayland::internal::owner_thread(window->display) ||
      window->exported_handle.empty())
    return 0;
  *handle_length = window->exported_handle.size();
  if (handle_buffer_size <= window->exported_handle.size()) return 0;
  std::memcpy(handle_buffer, window->exported_handle.c_str(),
              window->exported_handle.size() + 1);
  return 1;
}

int plainroot_wayland_window_request_frame(plainroot_wayland_window *window) {
  if (window == nullptr || window->surface == nullptr ||
      window->frame_callback != nullptr || !window->configured ||
      !plainroot::wayland::internal::owner_thread(window->display))
    return 0;
  auto *callback = wl_surface_frame(window->surface);
  if (callback == nullptr) return 0;
  if (wl_callback_add_listener(callback,
                               &plainroot::wayland::internal::frame_protocol_listener(),
                               window) != 0) {
    wl_callback_destroy(callback);
    return 0;
  }
  window->frame_callback = callback;
  if (window->pending_presentation_feedback_sequence == 0) {
    const uint64_t sequence = next_frame_sequence(window);
    window->next_frame_sequence = sequence;
    (void)queue_presentation_feedback(window, sequence);
  }
  return 1;
}

int plainroot_wayland_window_request_presentation_feedback_v1(
    plainroot_wayland_window *window, uint64_t *frame_sequence) {
  if (frame_sequence != nullptr) *frame_sequence = 0;
  if (window == nullptr || window->surface == nullptr || frame_sequence == nullptr ||
      !window->configured ||
      !plainroot::wayland::internal::owner_thread(window->display))
    return 0;
  auto *display = window->display;
  if (display->presentation == nullptr ||
      !display->presentation_global_available)
    return 0;
  if (window->pending_presentation_feedback_sequence != 0) {
    *frame_sequence = window->pending_presentation_feedback_sequence;
    return 1;
  }
  const uint64_t sequence = next_frame_sequence(window);
  if (!queue_presentation_feedback(window, sequence)) return 0;
  window->next_frame_sequence = sequence;
  *frame_sequence = sequence;
  return 1;
}

int plainroot_wayland_window_mark_frame_committed_v1(
    plainroot_wayland_window *window, uint64_t frame_sequence) {
  if (window == nullptr || frame_sequence == 0 ||
      !plainroot::wayland::internal::owner_thread(window->display) ||
      frame_sequence > window->next_frame_sequence)
    return 0;
  if (window->pending_presentation_feedback_sequence == frame_sequence)
    window->pending_presentation_feedback_sequence = 0;
  return window->pending_presentation_feedback_sequence == 0;
}

uint64_t plainroot_wayland_window_last_frame_sequence_v1(
    const plainroot_wayland_window *window) {
  if (window == nullptr ||
      !plainroot::wayland::internal::owner_thread(window->display))
    return 0;
  return window->next_frame_sequence;
}

void *plainroot_wayland_window_native_surface(plainroot_wayland_window *window) {
  if (window == nullptr ||
      !plainroot::wayland::internal::owner_thread(window->display))
    return nullptr;
  return window->surface;
}

}  // extern "C"
