#include "internal.hpp"

#include <cerrno>
#include <cstring>
#include <poll.h>
#include <string>

namespace plainroot::wayland::internal {
namespace {

void destroy_display(plainroot_wayland_display *display) noexcept {
  if (display == nullptr) return;
  for (auto &[id, window] : display->windows)
    destroy_window(window.get());
  display->windows.clear();
  destroy_clipboard(display);
  if (display->pointer != nullptr) wl_pointer_destroy(display->pointer);
  if (display->keyboard != nullptr) wl_keyboard_destroy(display->keyboard);
  display->pointer = nullptr;
  display->keyboard = nullptr;
  if (display->seat != nullptr) wl_seat_destroy(display->seat);
  display->seat = nullptr;
  destroy_pointer_cursor(display);
  if (display->data_device_manager != nullptr)
    wl_data_device_manager_destroy(display->data_device_manager);
  display->data_device_manager = nullptr;
  for (auto &[id, output] : display->outputs) {
    if (output->object != nullptr) wl_output_destroy(output->object);
  }
  display->outputs.clear();
  if (display->layer_shell != nullptr) {
    if (display->layer_shell_version >= 3)
      zwlr_layer_shell_v1_destroy(display->layer_shell);
    else
      wl_proxy_destroy(reinterpret_cast<wl_proxy *>(display->layer_shell));
    display->layer_shell = nullptr;
  }
  if (display->wm_base != nullptr) xdg_wm_base_destroy(display->wm_base);
  if (display->compositor != nullptr)
    wl_compositor_destroy(display->compositor);
  if (display->registry != nullptr) wl_registry_destroy(display->registry);
  if (display->key_state != nullptr) xkb_state_unref(display->key_state);
  if (display->keymap != nullptr) xkb_keymap_unref(display->keymap);
  if (display->xkb != nullptr) xkb_context_unref(display->xkb);
  if (display->connection != nullptr)
    wl_display_disconnect(display->connection);
}

bool dispatch_pending(plainroot_wayland_display *display, char *error_buffer,
                      size_t error_buffer_size) {
  if (wl_display_dispatch_pending(display->connection) < 0) {
    set_error(error_buffer, error_buffer_size,
              std::string("Wayland event dispatch failed: ") +
                  std::strerror(errno));
    return false;
  }
  if (display->event_allocation_failed) {
    set_error(error_buffer, error_buffer_size,
              "unable to queue a Wayland event");
    return false;
  }
  return true;
}

}  // namespace
}  // namespace plainroot::wayland::internal

extern "C" {

int plainroot_wayland_display_create(
    const plainroot_wayland_display_options_v1 *options,
    plainroot_wayland_display **result, char *error_buffer,
    size_t error_buffer_size) {
  using namespace plainroot::wayland::internal;
  if (result != nullptr) *result = nullptr;
  if (result == nullptr ||
      (options != nullptr &&
       options->struct_size < sizeof(plainroot_wayland_display_options_v1))) {
    set_error(error_buffer, error_buffer_size,
              "invalid Wayland display options");
    return 0;
  }
  try {
    auto display = std::make_unique<plainroot_wayland_display>();
    display->owner_thread = std::this_thread::get_id();
    display->connection =
        wl_display_connect(options == nullptr ? nullptr : options->display_name);
    if (display->connection == nullptr) {
      set_error(error_buffer, error_buffer_size,
                std::string("unable to connect to the Wayland display: ") +
                    std::strerror(errno));
      return 0;
    }
    display->xkb = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    display->registry = wl_display_get_registry(display->connection);
    static const wl_registry_listener listener = {
        registry_global,
        registry_global_remove,
    };
    if (display->xkb == nullptr || display->registry == nullptr ||
        wl_registry_add_listener(display->registry, &listener, display.get()) !=
            0) {
      set_error(error_buffer, error_buffer_size,
                "unable to initialize Wayland registry or keyboard state");
      destroy_display(display.get());
      return 0;
    }
    if (wl_display_roundtrip(display->connection) < 0 ||
        wl_display_roundtrip(display->connection) < 0) {
      set_error(error_buffer, error_buffer_size,
                std::string("Wayland registry discovery failed: ") +
                    std::strerror(errno));
      destroy_display(display.get());
      return 0;
    }
    if (display->event_allocation_failed) {
      set_error(error_buffer, error_buffer_size,
                "unable to queue initial Wayland registry events");
      destroy_display(display.get());
      return 0;
    }
    if (display->compositor == nullptr || display->wm_base == nullptr) {
      set_error(error_buffer, error_buffer_size,
                "the compositor does not provide wl_compositor and xdg-shell");
      destroy_display(display.get());
      return 0;
    }
    *result = display.release();
    return 1;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unable to allocate the Wayland client");
    return 0;
  }
}

void plainroot_wayland_display_destroy(plainroot_wayland_display *display) {
  if (display == nullptr ||
      !plainroot::wayland::internal::owner_thread(display))
    return;
  plainroot::wayland::internal::destroy_display(display);
  delete display;
}

int plainroot_wayland_display_file_descriptor(
    plainroot_wayland_display *display) {
  if (!plainroot::wayland::internal::owner_thread(display)) return -1;
  return wl_display_get_fd(display->connection);
}

int plainroot_wayland_display_dispatch(plainroot_wayland_display *display,
                                     int timeout_milliseconds,
                                     char *error_buffer,
                                     size_t error_buffer_size) {
  using namespace plainroot::wayland::internal;
  if (!owner_thread(display) || timeout_milliseconds < -1) {
    set_error(error_buffer, error_buffer_size,
              "invalid display or dispatch timeout");
    return 0;
  }
  if (!dispatch_pending(display, error_buffer, error_buffer_size)) return 0;
  if (!display->events.empty()) {
    if (wl_display_flush(display->connection) < 0 && errno != EAGAIN) {
      set_error(error_buffer, error_buffer_size,
                std::string("unable to flush Wayland requests: ") +
                    std::strerror(errno));
      return 0;
    }
    return 1;
  }

  while (wl_display_prepare_read(display->connection) != 0) {
    if (!dispatch_pending(display, error_buffer, error_buffer_size)) return 0;
    if (!display->events.empty()) {
      if (wl_display_flush(display->connection) < 0 && errno != EAGAIN) {
        set_error(error_buffer, error_buffer_size,
                  std::string("unable to flush Wayland requests: ") +
                      std::strerror(errno));
        return 0;
      }
      return 1;
    }
  }

  bool needs_write = false;
  if (wl_display_flush(display->connection) < 0) {
    if (errno != EAGAIN) {
      wl_display_cancel_read(display->connection);
      set_error(error_buffer, error_buffer_size,
                std::string("unable to flush Wayland requests: ") +
                    std::strerror(errno));
      return 0;
    }
    needs_write = true;
  }
  pollfd descriptor{};
  descriptor.fd = wl_display_get_fd(display->connection);
  descriptor.events = POLLIN | (needs_write ? POLLOUT : 0);
  int result;
  do {
    result = poll(&descriptor, 1, timeout_milliseconds);
  } while (result < 0 && errno == EINTR);
  if (result < 0) {
    wl_display_cancel_read(display->connection);
    set_error(error_buffer, error_buffer_size,
              std::string("polling the Wayland display failed: ") +
                  std::strerror(errno));
    return 0;
  }
  if (result == 0) {
    wl_display_cancel_read(display->connection);
    return 1;
  }
  if ((descriptor.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
    wl_display_cancel_read(display->connection);
    set_error(error_buffer, error_buffer_size,
              "the Wayland display connection was closed");
    return 0;
  }
  if ((descriptor.revents & POLLIN) != 0) {
    if (wl_display_read_events(display->connection) < 0) {
      set_error(error_buffer, error_buffer_size,
                std::string("reading Wayland events failed: ") +
                    std::strerror(errno));
      return 0;
    }
  } else {
    wl_display_cancel_read(display->connection);
  }
  if ((descriptor.revents & POLLOUT) != 0 &&
      wl_display_flush(display->connection) < 0 && errno != EAGAIN) {
    set_error(error_buffer, error_buffer_size,
              std::string("unable to flush Wayland requests: ") +
                  std::strerror(errno));
    return 0;
  }
  return dispatch_pending(display, error_buffer, error_buffer_size) ? 1 : 0;
}

void *plainroot_wayland_display_native_handle(plainroot_wayland_display *display) {
  if (!plainroot::wayland::internal::owner_thread(display)) return nullptr;
  return display->connection;
}

}  // extern "C"
