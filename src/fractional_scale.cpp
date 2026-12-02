#include "internal.hpp"

#include "fractional-scale-client-protocol.h"
#include "viewporter-client-protocol.h"

#include <cstring>

namespace plainroot::wayland::internal {
namespace {

void preferred_fractional_scale(void *data, wp_fractional_scale_v1 *,
                                uint32_t scale) {
  auto *window = static_cast<plainroot_wayland_window *>(data);
  if (scale == 0 || scale == window->fractional_scale_units) return;
  const bool first_preference = window->fractional_scale_units == 0;
  window->fractional_scale_units = scale;
  if (first_preference) {
    if (wl_surface_get_version(window->surface) >=
        WL_SURFACE_SET_BUFFER_SCALE_SINCE_VERSION)
      wl_surface_set_buffer_scale(window->surface, 1);
    update_window_viewport(window);
  }
  update_window_scale(window);
}

constexpr wp_fractional_scale_v1_listener listener{preferred_fractional_scale};

}  // namespace

void bind_scaling_global(plainroot_wayland_display *display, wl_registry *registry,
                         uint32_t name, const char *interface) {
  if (display->fractional_scale_manager == nullptr &&
      std::strcmp(interface, wp_fractional_scale_manager_v1_interface.name) == 0) {
    display->fractional_scale_manager = static_cast<wp_fractional_scale_manager_v1 *>(
        wl_registry_bind(registry, name, &wp_fractional_scale_manager_v1_interface, 1));
    if (display->fractional_scale_manager != nullptr)
      display->fractional_scale_manager_name = name;
  } else if (display->viewporter == nullptr &&
             std::strcmp(interface, wp_viewporter_interface.name) == 0) {
    display->viewporter = static_cast<wp_viewporter *>(
        wl_registry_bind(registry, name, &wp_viewporter_interface, 1));
    if (display->viewporter != nullptr) display->viewporter_name = name;
  }
}

void remove_scaling_global(plainroot_wayland_display *display, uint32_t name) {
  if (display->fractional_scale_manager != nullptr &&
      display->fractional_scale_manager_name == name) {
    wp_fractional_scale_manager_v1_destroy(display->fractional_scale_manager);
    display->fractional_scale_manager = nullptr;
    display->fractional_scale_manager_name = 0;
  }
  if (display->viewporter != nullptr && display->viewporter_name == name) {
    wp_viewporter_destroy(display->viewporter);
    display->viewporter = nullptr;
    display->viewporter_name = 0;
  }
}

void attach_fractional_scale(plainroot_wayland_window *window) {
  const auto *display = window->display;
  if (display->fractional_scale_manager == nullptr ||
      display->viewporter == nullptr)
    return;
  window->viewport = wp_viewporter_get_viewport(display->viewporter, window->surface);
  if (window->viewport == nullptr) return;
  window->fractional_scale = wp_fractional_scale_manager_v1_get_fractional_scale(
      display->fractional_scale_manager, window->surface);
  if (window->fractional_scale == nullptr ||
      wp_fractional_scale_v1_add_listener(window->fractional_scale, &listener,
                                          window) != 0)
    release_fractional_scale(window);
}

void release_fractional_scale(plainroot_wayland_window *window) {
  if (window->fractional_scale != nullptr) {
    wp_fractional_scale_v1_destroy(window->fractional_scale);
    window->fractional_scale = nullptr;
  }
  if (window->viewport != nullptr) {
    wp_viewport_destroy(window->viewport);
    window->viewport = nullptr;
  }
  window->fractional_scale_units = 0;
}

void update_window_viewport(plainroot_wayland_window *window) {
  if (window->fractional_scale_units == 0 || !window->configured ||
      window->width > INT32_MAX || window->height > INT32_MAX)
    return;
  wp_viewport_set_destination(window->viewport,
                             static_cast<int32_t>(window->width),
                             static_cast<int32_t>(window->height));
}

}  // namespace plainroot::wayland::internal
