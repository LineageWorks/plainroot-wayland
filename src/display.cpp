#include "internal.hpp"
#include "xdg-output-client-protocol.h"

#include <algorithm>
#include <chrono>
#include <cerrno>
#include <cstring>
#include <limits>
#include <poll.h>
#include <string>
#include <vector>

namespace plainroot::wayland::internal {
namespace {

void destroy_display(plainroot_wayland_display *display) noexcept {
  if (display == nullptr) return;
  display->activation_requests.clear();
  if (display->activation != nullptr) xdg_activation_v1_destroy(display->activation);
  for (auto &[id, window] : display->windows)
    destroy_window(window.get());
  display->windows.clear();
  remove_scaling_global(display, display->fractional_scale_manager_name);
  remove_scaling_global(display, display->viewporter_name);
  release_text_input(display);
  if (display->text_manager) zwp_text_input_manager_v3_destroy(display->text_manager);
  release_gesture_manager(display);
  destroy_clipboard(display);
  release_pointer(display);
  if (display->keyboard != nullptr) wl_keyboard_destroy(display->keyboard);
  display->keyboard = nullptr;
  if (display->seat != nullptr) wl_seat_destroy(display->seat);
  display->seat = nullptr;
  destroy_pointer_cursor(display);
  if (display->data_device_manager != nullptr)
    wl_data_device_manager_destroy(display->data_device_manager);
  display->data_device_manager = nullptr;
  for (auto &[id, output] : display->outputs) {
    if (output->xdg_output != nullptr) zxdg_output_v1_destroy(output->xdg_output);
    if (output->object != nullptr) wl_output_destroy(output->object);
  }
  display->outputs.clear();
  if (display->xdg_output_manager != nullptr)
    zxdg_output_manager_v1_destroy(display->xdg_output_manager);
  if (display->layer_shell != nullptr) {
    if (display->layer_shell_version >= 3)
      zwlr_layer_shell_v1_destroy(display->layer_shell);
    else
      wl_proxy_destroy(reinterpret_cast<wl_proxy *>(display->layer_shell));
    display->layer_shell = nullptr;
  }
  if (display->wm_base != nullptr) xdg_wm_base_destroy(display->wm_base);
  if (display->presentation != nullptr) {
    wp_presentation_destroy(display->presentation);
    display->presentation = nullptr;
  }
  if (display->xdg_exporter != nullptr)
    zxdg_exporter_v2_destroy(display->xdg_exporter);
  if (display->xdg_importer != nullptr)
    zxdg_importer_v2_destroy(display->xdg_importer);
#ifdef PLAINROOT_WAYLAND_HAS_XDG_DIALOG
  if (display->xdg_dialog_manager != nullptr)
    xdg_wm_dialog_v1_destroy(display->xdg_dialog_manager);
#endif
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
  constexpr size_t base_size =
      offsetof(plainroot_wayland_display_options_v1, enable_fractional_scale);
  constexpr size_t fractional_option_size = base_size + sizeof(uint32_t);
  if (result != nullptr) *result = nullptr;
  if (result == nullptr ||
      (options != nullptr &&
       options->struct_size < base_size)) {
    set_error(error_buffer, error_buffer_size,
              "invalid Wayland display options");
    return 0;
  }
  try {
    auto display = std::make_unique<plainroot_wayland_display>();
    display->enable_fractional_scale =
        options != nullptr && options->struct_size >= fractional_option_size &&
        options->enable_fractional_scale != 0;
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

int plainroot_wayland_display_dispatch_with_fds_v1(
    plainroot_wayland_display *display,
    plainroot_wayland_poll_fd_v1 *additional_fds,
    size_t additional_fd_count, int timeout_milliseconds,
    char *error_buffer, size_t error_buffer_size) {
  using namespace plainroot::wayland::internal;
  constexpr uint32_t known_flags =
      PLAINROOT_WAYLAND_POLL_READABLE | PLAINROOT_WAYLAND_POLL_WRITABLE |
      PLAINROOT_WAYLAND_POLL_PRIORITY;
  if (!owner_thread(display) || timeout_milliseconds < -1 ||
      (additional_fd_count != 0 && additional_fds == nullptr) ||
      additional_fd_count >=
          static_cast<size_t>(std::numeric_limits<nfds_t>::max())) {
    set_error(error_buffer, error_buffer_size,
              "invalid display or dispatch timeout");
    return 0;
  }
  for (size_t index = 0; index < additional_fd_count; ++index) {
    auto &descriptor = additional_fds[index];
    descriptor.revents = 0;
    if (descriptor.struct_size < sizeof(plainroot_wayland_poll_fd_v1) ||
        descriptor.fd < 0 || (descriptor.events & ~known_flags) != 0) {
      set_error(error_buffer, error_buffer_size,
                "invalid additional poll descriptor");
      return 0;
    }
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
  std::vector<pollfd> descriptors;
  try {
    descriptors.reserve(additional_fd_count + 1);
    pollfd wayland_descriptor{};
    wayland_descriptor.fd = wl_display_get_fd(display->connection);
    wayland_descriptor.events = POLLIN | (needs_write ? POLLOUT : 0);
    descriptors.push_back(wayland_descriptor);
    for (size_t index = 0; index < additional_fd_count; ++index) {
      const auto &extra = additional_fds[index];
      pollfd descriptor{};
      descriptor.fd = extra.fd;
      if ((extra.events & PLAINROOT_WAYLAND_POLL_READABLE) != 0)
        descriptor.events |= POLLIN;
      if ((extra.events & PLAINROOT_WAYLAND_POLL_WRITABLE) != 0)
        descriptor.events |= POLLOUT;
      if ((extra.events & PLAINROOT_WAYLAND_POLL_PRIORITY) != 0)
        descriptor.events |= POLLPRI;
      descriptors.push_back(descriptor);
    }
  } catch (...) {
    wl_display_cancel_read(display->connection);
    set_error(error_buffer, error_buffer_size,
              "unable to allocate poll descriptors");
    return 0;
  }

  const auto deadline = timeout_milliseconds < 0
      ? std::chrono::steady_clock::time_point::max()
      : std::chrono::steady_clock::now() +
            std::chrono::milliseconds(timeout_milliseconds);
  int result;
  do {
    int wait_milliseconds = timeout_milliseconds;
    if (timeout_milliseconds >= 0) {
      const auto remaining = deadline - std::chrono::steady_clock::now();
      if (remaining <= std::chrono::steady_clock::duration::zero()) {
        wait_milliseconds = 0;
      } else {
        const auto whole = std::chrono::duration_cast<std::chrono::milliseconds>(
            remaining);
        const auto rounded = whole +
            (whole < remaining ? std::chrono::milliseconds(1)
                               : std::chrono::milliseconds(0));
        wait_milliseconds = static_cast<int>(std::min<int64_t>(
            rounded.count(), std::numeric_limits<int>::max()));
      }
    }
    result = poll(descriptors.data(), static_cast<nfds_t>(descriptors.size()),
                  wait_milliseconds);
  } while (result < 0 && errno == EINTR &&
           (timeout_milliseconds < 0 ||
            std::chrono::steady_clock::now() < deadline));
  if (result < 0 && errno == EINTR && timeout_milliseconds >= 0 &&
      std::chrono::steady_clock::now() >= deadline)
    result = 0;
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
  const short wayland_revents = descriptors.front().revents;
  for (size_t index = 0; index < additional_fd_count; ++index) {
    const short revents = descriptors[index + 1].revents;
    uint32_t flags = 0;
    if ((revents & POLLIN) != 0)
      flags |= PLAINROOT_WAYLAND_POLL_READABLE;
    if ((revents & POLLOUT) != 0)
      flags |= PLAINROOT_WAYLAND_POLL_WRITABLE;
    if ((revents & POLLPRI) != 0)
      flags |= PLAINROOT_WAYLAND_POLL_PRIORITY;
    if ((revents & POLLERR) != 0)
      flags |= PLAINROOT_WAYLAND_POLL_ERROR;
    if ((revents & POLLHUP) != 0)
      flags |= PLAINROOT_WAYLAND_POLL_HANGUP;
    if ((revents & POLLNVAL) != 0)
      flags |= PLAINROOT_WAYLAND_POLL_INVALID;
    additional_fds[index].revents = flags;
  }
  if ((wayland_revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
    wl_display_cancel_read(display->connection);
    set_error(error_buffer, error_buffer_size,
              "the Wayland display connection was closed");
    return 0;
  }
  if ((wayland_revents & POLLIN) != 0) {
    if (wl_display_read_events(display->connection) < 0) {
      set_error(error_buffer, error_buffer_size,
                std::string("reading Wayland events failed: ") +
                    std::strerror(errno));
      return 0;
    }
  } else {
    wl_display_cancel_read(display->connection);
  }
  if ((wayland_revents & POLLOUT) != 0 &&
      wl_display_flush(display->connection) < 0 && errno != EAGAIN) {
    set_error(error_buffer, error_buffer_size,
              std::string("unable to flush Wayland requests: ") +
                  std::strerror(errno));
    return 0;
  }
  return dispatch_pending(display, error_buffer, error_buffer_size) ? 1 : 0;
}

int plainroot_wayland_display_dispatch(plainroot_wayland_display *display,
                                     int timeout_milliseconds,
                                     char *error_buffer,
                                     size_t error_buffer_size) {
  return plainroot_wayland_display_dispatch_with_fds_v1(
      display, nullptr, 0, timeout_milliseconds, error_buffer,
      error_buffer_size);
}

void *plainroot_wayland_display_native_handle(plainroot_wayland_display *display) {
  if (!plainroot::wayland::internal::owner_thread(display)) return nullptr;
  return display->connection;
}

}  // extern "C"
