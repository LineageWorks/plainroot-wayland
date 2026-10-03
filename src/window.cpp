#include "internal.hpp"

extern "C" {

int lattice_wayland_window_create(
    lattice_wayland_display *display,
    const lattice_wayland_window_options_v1 *options,
    lattice_wayland_window **result, char *error_buffer,
    size_t error_buffer_size) {
  using namespace lattice::wayland::internal;
  if (result != nullptr) *result = nullptr;
  if (display == nullptr || result == nullptr || !owner_thread(display) ||
      display->compositor == nullptr || display->wm_base == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "a valid initialized Wayland display is required");
    return 0;
  }
  if (options != nullptr &&
      options->struct_size < sizeof(lattice_wayland_window_options_v1)) {
    set_error(error_buffer, error_buffer_size,
              "window options have an unsupported structure size");
    return 0;
  }
  if (options != nullptr &&
      (options->initial_width > static_cast<uint32_t>(INT32_MAX) ||
       options->initial_height > static_cast<uint32_t>(INT32_MAX) ||
       options->minimum_width > static_cast<uint32_t>(INT32_MAX) ||
       options->minimum_height > static_cast<uint32_t>(INT32_MAX))) {
    set_error(error_buffer, error_buffer_size,
              "window dimensions exceed the Wayland protocol range");
    return 0;
  }

  std::unique_ptr<lattice_wayland_window> window;
  try {
    window = std::make_unique<lattice_wayland_window>();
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
    }
    if (window->title.empty()) window->title = "Lattice Application";
    if (window->app_id.empty()) window->app_id = "org.lattice.Application";

    window->surface = wl_compositor_create_surface(display->compositor);
    if (window->surface == nullptr ||
        wl_surface_add_listener(window->surface, &surface_protocol_listener(),
                                window.get()) != 0) {
      set_error(error_buffer, error_buffer_size,
                "unable to create a Wayland surface");
      destroy_window(window.get());
      return 0;
    }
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

    xdg_toplevel_set_title(window->toplevel, window->title.c_str());
    xdg_toplevel_set_app_id(window->toplevel, window->app_id.c_str());
    xdg_toplevel_set_min_size(window->toplevel,
                              static_cast<int32_t>(window->minimum_width),
                              static_cast<int32_t>(window->minimum_height));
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

void lattice_wayland_window_destroy(lattice_wayland_window *window) {
  if (window == nullptr || !lattice::wayland::internal::owner_thread(
                               window->display))
    return;
  auto *display = window->display;
  const auto found = display->windows.find(window->id);
  if (found == display->windows.end()) return;
  lattice::wayland::internal::destroy_window(found->second.get());
  display->windows.erase(found);
}

int lattice_wayland_window_get_state(
    const lattice_wayland_window *window,
    lattice_wayland_window_state_v1 *state) {
  if (window == nullptr || state == nullptr ||
      state->struct_size < sizeof(lattice_wayland_window_state_v1) ||
      !lattice::wayland::internal::owner_thread(window->display))
    return 0;
  state->flags = 0;
  if (window->configured) state->flags |= LATTICE_WAYLAND_WINDOW_CONFIGURED;
  if (window->close_requested)
    state->flags |= LATTICE_WAYLAND_WINDOW_CLOSE_REQUESTED;
  if (window->keyboard_focused)
    state->flags |= LATTICE_WAYLAND_WINDOW_KEYBOARD_FOCUSED;
  if (window->pointer_entered)
    state->flags |= LATTICE_WAYLAND_WINDOW_POINTER_ENTERED;
  state->window_id = window->id;
  state->generation = window->generation;
  state->width = window->width;
  state->height = window->height;
  state->scale = window->scale;
  return 1;
}

uint64_t lattice_wayland_window_id(const lattice_wayland_window *window) {
  return window == nullptr ||
                 !lattice::wayland::internal::owner_thread(window->display)
             ? 0
             : window->id;
}

int lattice_wayland_window_set_title(lattice_wayland_window *window,
                                     const char *title) {
  if (window == nullptr || title == nullptr || window->toplevel == nullptr ||
      !lattice::wayland::internal::owner_thread(window->display))
    return 0;
  try {
    window->title = title;
    xdg_toplevel_set_title(window->toplevel, window->title.c_str());
    return 1;
  } catch (...) {
    return 0;
  }
}

int lattice_wayland_window_set_minimum_size(lattice_wayland_window *window,
                                            uint32_t width,
                                            uint32_t height) {
  if (window == nullptr || window->toplevel == nullptr ||
      width > static_cast<uint32_t>(INT32_MAX) ||
      height > static_cast<uint32_t>(INT32_MAX) ||
      !lattice::wayland::internal::owner_thread(window->display))
    return 0;
  window->minimum_width = width;
  window->minimum_height = height;
  xdg_toplevel_set_min_size(window->toplevel, static_cast<int32_t>(width),
                            static_cast<int32_t>(height));
  return 1;
}

int lattice_wayland_window_request_frame(lattice_wayland_window *window) {
  if (window == nullptr || window->surface == nullptr ||
      window->frame_callback != nullptr || !window->configured ||
      !lattice::wayland::internal::owner_thread(window->display))
    return 0;
  auto *callback = wl_surface_frame(window->surface);
  if (callback == nullptr) return 0;
  if (wl_callback_add_listener(callback,
                               &lattice::wayland::internal::frame_protocol_listener(),
                               window) != 0) {
    wl_callback_destroy(callback);
    return 0;
  }
  window->frame_callback = callback;
  return 1;
}

void *lattice_wayland_window_native_surface(lattice_wayland_window *window) {
  if (window == nullptr ||
      !lattice::wayland::internal::owner_thread(window->display))
    return nullptr;
  return window->surface;
}

}  // extern "C"
