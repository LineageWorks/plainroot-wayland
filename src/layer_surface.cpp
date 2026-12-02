#include "internal.hpp"

#include <algorithm>
#include <climits>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <memory>

namespace plainroot::wayland::internal {

const zwlr_layer_surface_v1_listener &layer_surface_protocol_listener() {
  static const zwlr_layer_surface_v1_listener listener = {
      layer_surface_configure,
      layer_surface_closed,
  };
  return listener;
}

void layer_surface_configure(void *data, zwlr_layer_surface_v1 *surface,
                             uint32_t serial, uint32_t width,
                             uint32_t height) {
  auto *window = static_cast<plainroot_wayland_window *>(data);
  if (window == nullptr) return;
  zwlr_layer_surface_v1_ack_configure(surface, serial);
  const uint32_t next_width = width > 0 ? width : window->width;
  const uint32_t next_height = height > 0 ? height : window->height;
  const bool size_changed = !window->configured || next_width != window->width ||
                            next_height != window->height;
  if (size_changed) ++window->generation;
  window->width = next_width;
  window->height = next_height;
  window->configured = true;
  if (size_changed) update_window_viewport(window);
  auto event = make_event(PLAINROOT_WAYLAND_EVENT_WINDOW_CONFIGURED, window->id);
  event.width = static_cast<int32_t>(window->width);
  event.height = static_cast<int32_t>(window->height);
  event.scale = window->scale;
  enqueue(window->display, event);
}

void layer_surface_closed(void *data, zwlr_layer_surface_v1 *) {
  auto *window = static_cast<plainroot_wayland_window *>(data);
  if (window == nullptr || window->close_requested) return;
  window->close_requested = true;
  enqueue(window->display,
          make_event(PLAINROOT_WAYLAND_EVENT_WINDOW_CLOSE_REQUESTED, window->id));
}

} // namespace plainroot::wayland::internal

extern "C" int plainroot_wayland_layer_surface_set_bounds_v1(
    plainroot_wayland_window *window, uint32_t width, uint32_t height,
    const int32_t margins[4]) {
  if (window == nullptr || !plainroot::wayland::internal::owner_thread(window->display) ||
      window->layer_surface == nullptr || window->close_requested || !window->configured ||
      width == 0 || width > INT_MAX || height == 0 || height > INT_MAX || margins == nullptr ||
      std::any_of(margins, margins + 4, [](int32_t margin) { return margin < 0; }))
    return 0;
  zwlr_layer_surface_v1_set_size(window->layer_surface, width, height);
  zwlr_layer_surface_v1_set_margin(window->layer_surface, margins[0], margins[1], margins[2], margins[3]);
  wl_surface_commit(window->surface);
  return 1;
}

extern "C" int plainroot_wayland_layer_surface_set_keyboard_interactivity_v1(
    plainroot_wayland_window *window, uint32_t interactivity) {
  using namespace plainroot::wayland::internal;
  if (window == nullptr || !owner_thread(window->display) ||
      window->layer_surface == nullptr || window->close_requested ||
      !window->configured || window->next_frame_sequence == 0 ||
      interactivity > PLAINROOT_WAYLAND_LAYER_KEYBOARD_ON_DEMAND ||
      (interactivity == PLAINROOT_WAYLAND_LAYER_KEYBOARD_ON_DEMAND &&
       window->display->layer_shell_version < 4))
    return 0;
  zwlr_layer_surface_v1_set_keyboard_interactivity(window->layer_surface,
                                                    interactivity);
  wl_surface_commit(window->surface);
  return 1;
}

extern "C" int plainroot_wayland_layer_surface_create_v1(
    plainroot_wayland_display *display,
    const plainroot_wayland_layer_surface_options_v1 *options,
    plainroot_wayland_window **result, char *error_buffer,
    size_t error_buffer_size) {
  using namespace plainroot::wayland::internal;
  constexpr auto minimum_options_size =
      offsetof(plainroot_wayland_layer_surface_options_v1, margins);
  const bool has_margin =
      options != nullptr &&
      options->struct_size >=
          minimum_options_size + sizeof(options->margins);
  if (result != nullptr) *result = nullptr;
  if (display == nullptr || options == nullptr || result == nullptr ||
      !owner_thread(display) || display->compositor == nullptr ||
      display->layer_shell == nullptr ||
      options->struct_size < minimum_options_size) {
    set_error(error_buffer, error_buffer_size,
              "layer surfaces require valid options and compositor support");
    return 0;
  }
  constexpr uint32_t valid_anchors =
      PLAINROOT_WAYLAND_LAYER_ANCHOR_TOP |
      PLAINROOT_WAYLAND_LAYER_ANCHOR_BOTTOM |
      PLAINROOT_WAYLAND_LAYER_ANCHOR_LEFT |
      PLAINROOT_WAYLAND_LAYER_ANCHOR_RIGHT;
  if (options->layer > PLAINROOT_WAYLAND_LAYER_OVERLAY ||
      (options->anchors & ~valid_anchors) != 0 ||
      options->exclusive_zone < -1 ||
      (has_margin &&
       std::any_of(std::begin(options->margins), std::end(options->margins),
                   [](int32_t margin) { return margin < 0; })) ||
      options->keyboard_interactivity >
          PLAINROOT_WAYLAND_LAYER_KEYBOARD_ON_DEMAND ||
      options->width > static_cast<uint32_t>(INT_MAX) ||
      options->height > static_cast<uint32_t>(INT_MAX) ||
      (options->width == 0 &&
       (options->anchors & (PLAINROOT_WAYLAND_LAYER_ANCHOR_LEFT |
                            PLAINROOT_WAYLAND_LAYER_ANCHOR_RIGHT)) !=
           (PLAINROOT_WAYLAND_LAYER_ANCHOR_LEFT |
            PLAINROOT_WAYLAND_LAYER_ANCHOR_RIGHT)) ||
      (options->height == 0 &&
       (options->anchors & (PLAINROOT_WAYLAND_LAYER_ANCHOR_TOP |
                            PLAINROOT_WAYLAND_LAYER_ANCHOR_BOTTOM)) !=
           (PLAINROOT_WAYLAND_LAYER_ANCHOR_TOP |
            PLAINROOT_WAYLAND_LAYER_ANCHOR_BOTTOM)) ||
      (options->namespace_name != nullptr &&
       std::strlen(options->namespace_name) > 255)) {
    set_error(error_buffer, error_buffer_size,
              "invalid layer-surface dimensions or placement options");
    return 0;
  }
  if (options->keyboard_interactivity ==
          PLAINROOT_WAYLAND_LAYER_KEYBOARD_ON_DEMAND &&
      display->layer_shell_version < 4) {
    set_error(error_buffer, error_buffer_size,
              "the compositor's layer-shell version lacks on-demand keyboard focus");
    return 0;
  }

  wl_output *output = nullptr;
  if (options->output_id != 0) {
    const auto found = display->outputs.find(options->output_id);
    if (found == display->outputs.end() || found->second->object == nullptr) {
      set_error(error_buffer, error_buffer_size,
                "the requested output is no longer available");
      return 0;
    }
    output = found->second->object;
  }

  std::unique_ptr<plainroot_wayland_window> window;
  try {
    window = std::make_unique<plainroot_wayland_window>();
    window->display = display;
    window->id = display->next_window_id++;
    if (options->width != 0) window->width = options->width;
    if (options->height != 0) window->height = options->height;

    window->surface = wl_compositor_create_surface(display->compositor);
    if (window->surface == nullptr ||
        wl_surface_add_listener(window->surface, &surface_protocol_listener(),
                                window.get()) != 0) {
      set_error(error_buffer, error_buffer_size,
                "unable to create a Wayland layer surface");
      destroy_window(window.get());
      return 0;
    }
    attach_fractional_scale(window.get());
    window->layer_surface = zwlr_layer_shell_v1_get_layer_surface(
        display->layer_shell, window->surface, output,
        static_cast<uint32_t>(options->layer),
        options->namespace_name == nullptr ? "plainroot-panel"
                                           : options->namespace_name);
    if (window->layer_surface == nullptr ||
        zwlr_layer_surface_v1_add_listener(
            window->layer_surface, &layer_surface_protocol_listener(),
            window.get()) != 0) {
      set_error(error_buffer, error_buffer_size,
                "unable to create the compositor layer-surface role");
      destroy_window(window.get());
      return 0;
    }
    zwlr_layer_surface_v1_set_anchor(window->layer_surface,
                                     options->anchors);
    zwlr_layer_surface_v1_set_size(window->layer_surface, options->width,
                                   options->height);
    zwlr_layer_surface_v1_set_exclusive_zone(window->layer_surface,
                                            options->exclusive_zone);
    zwlr_layer_surface_v1_set_margin(
        window->layer_surface, has_margin ? options->margins[0] : 0,
        has_margin ? options->margins[1] : 0,
        has_margin ? options->margins[2] : 0,
        has_margin ? options->margins[3] : 0);
    zwlr_layer_surface_v1_set_keyboard_interactivity(
        window->layer_surface, options->keyboard_interactivity);

    auto *raw_window = window.get();
    const auto [window_it, inserted] =
        display->windows.emplace(window->id, nullptr);
    if (!inserted) {
      set_error(error_buffer, error_buffer_size,
                "unable to allocate a unique Wayland surface identifier");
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
              "unable to allocate a Wayland layer surface");
    return 0;
  }
}
