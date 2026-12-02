#include "internal.hpp"

#include <climits>

namespace {

using Options = plainroot_wayland_layer_popup_options_v1;
using namespace plainroot::wayland::internal;

bool valid_position(const plainroot_wayland_window *parent, const Options *options) {
  return parent != nullptr && owner_thread(parent->display) &&
         parent->layer_surface != nullptr && parent->configured &&
         !parent->close_requested && parent->next_frame_sequence != 0 &&
         options != nullptr && options->struct_size >= sizeof(*options) &&
         options->width > 0 && options->height > 0 &&
         options->width <= INT_MAX && options->height <= INT_MAX &&
         options->anchor_x >= 0 && options->anchor_y >= 0 &&
         options->anchor_width > 0 && options->anchor_height > 0 &&
         uint64_t(options->anchor_x) + options->anchor_width <= parent->width &&
         uint64_t(options->anchor_y) + options->anchor_height <= parent->height &&
         options->align_right <= 1;
}

xdg_positioner *make_positioner(const plainroot_wayland_window *parent,
                               const Options &options) {
  auto *position = xdg_wm_base_create_positioner(parent->display->wm_base);
  if (position == nullptr) return nullptr;
  xdg_positioner_set_size(position, options.width, options.height);
  xdg_positioner_set_anchor_rect(position, options.anchor_x, options.anchor_y,
                                options.anchor_width, options.anchor_height);
  xdg_positioner_set_anchor(position, options.align_right
      ? XDG_POSITIONER_ANCHOR_BOTTOM_RIGHT : XDG_POSITIONER_ANCHOR_BOTTOM_LEFT);
  xdg_positioner_set_gravity(position, options.align_right
      ? XDG_POSITIONER_GRAVITY_BOTTOM_LEFT : XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT);
  xdg_positioner_set_constraint_adjustment(position,
      XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_X |
      XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_Y |
      XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_RESIZE_X |
      XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_RESIZE_Y);
  if (xdg_positioner_get_version(position) >= XDG_POSITIONER_SET_REACTIVE_SINCE_VERSION) {
    xdg_positioner_set_reactive(position);
    xdg_positioner_set_parent_size(position, parent->width, parent->height);
  }
  return position;
}

const xdg_popup_listener kPopupListener{
    [](void *data, xdg_popup *, int32_t, int32_t, int32_t width, int32_t height) {
      auto &window = *static_cast<plainroot_wayland_window *>(data);
      window.pending_width = width;
      window.pending_height = height;
    },
    [](void *data, xdg_popup *) {
      auto &window = *static_cast<plainroot_wayland_window *>(data);
      if (window.close_requested) return;
      window.close_requested = true;
      enqueue(window.display, make_event(PLAINROOT_WAYLAND_EVENT_WINDOW_CLOSE_REQUESTED,
                                         window.id));
    },
    [](void *, xdg_popup *, uint32_t) {},
};

} // namespace

extern "C" int plainroot_wayland_layer_popup_create_v1(
    plainroot_wayland_window *parent, const Options *options,
    plainroot_wayland_window **result, char *error_buffer, size_t error_buffer_size) {
  if (result != nullptr) *result = nullptr;
  if (result == nullptr || !valid_position(parent, options)) {
    set_error(error_buffer, error_buffer_size, "an anchored popup requires a mapped layer surface");
    return 0;
  }
  auto *display = parent->display;
  if (display->popup_id != 0 || display->wm_base == nullptr) {
    set_error(error_buffer, error_buffer_size, "a layer popup cannot be opened");
    return 0;
  }
  if (options->input_serial != 0 &&
      (display->seat == nullptr || display->delivered_input_window_id != parent->id ||
       display->delivered_input_serial != options->input_serial)) {
    set_error(error_buffer, error_buffer_size, "popup grab requires the parent input event");
    return 0;
  }

  std::unique_ptr<plainroot_wayland_window, decltype([](plainroot_wayland_window *value) {
    destroy_window(value);
    delete value;
  })> window;
  try {
    window.reset(new plainroot_wayland_window);
    window->display = display;
    window->id = display->next_window_id++;
    window->popup_parent_id = parent->id;
    window->width = options->width;
    window->height = options->height;
    if (parent->fractional_scale_units == 0)
      window->scale = parent->scale;

    window->surface = wl_compositor_create_surface(display->compositor);
    if (window->surface == nullptr ||
        wl_surface_add_listener(window->surface, &surface_protocol_listener(),
                                window.get()) != 0)
      throw std::bad_alloc();
    if (window->scale != 1.0F && wl_surface_get_version(window->surface) >=
        WL_SURFACE_SET_BUFFER_SCALE_SINCE_VERSION)
      wl_surface_set_buffer_scale(window->surface,
                                  static_cast<int32_t>(window->scale));
    attach_fractional_scale(window.get());
    window->xdg = xdg_wm_base_get_xdg_surface(display->wm_base, window->surface);
    if (window->xdg == nullptr ||
        xdg_surface_add_listener(window->xdg, &xdg_surface_protocol_listener(),
                                 window.get()) != 0)
      throw std::bad_alloc();
    auto *position = make_positioner(parent, *options);
    if (position == nullptr) throw std::bad_alloc();
    window->popup = xdg_surface_get_popup(window->xdg, nullptr, position);
    xdg_positioner_destroy(position);
    if (window->popup == nullptr ||
        xdg_popup_add_listener(window->popup, &kPopupListener, window.get()) != 0)
      throw std::bad_alloc();

    zwlr_layer_surface_v1_get_popup(parent->layer_surface, window->popup);
    if (options->input_serial != 0)
      xdg_popup_grab(window->popup, display->seat, options->input_serial);

    auto *raw = window.get();
    auto &slot = display->windows.try_emplace(raw->id).first->second;
    try {
      display->surfaces.emplace(raw->surface, raw);
    } catch (...) {
      display->windows.erase(raw->id);
      throw;
    }
    slot.reset(window.release());
    display->popup_id = raw->id;
    wl_surface_commit(raw->surface);
    *result = raw;
    return 1;
  } catch (...) {
    set_error(error_buffer, error_buffer_size, "unable to create the Wayland layer popup");
    return 0;
  }
}

extern "C" int plainroot_wayland_layer_popup_reposition_v1(
    plainroot_wayland_window *window, const Options *options) {
  if (window == nullptr || !owner_thread(window->display) || !window->configured ||
      window->close_requested || window->popup == nullptr ||
      xdg_popup_get_version(window->popup) < XDG_POPUP_REPOSITION_SINCE_VERSION)
    return 0;
  const auto found = window->display->windows.find(window->popup_parent_id);
  if (found == window->display->windows.end() || !valid_position(found->second.get(), options))
    return 0;
  auto *position = make_positioner(found->second.get(), *options);
  if (position == nullptr) return 0;
  xdg_popup_reposition(window->popup, position, ++window->popup_reposition_token);
  xdg_positioner_destroy(position);
  return 1;
}
