#include "internal.hpp"
#include "pointer-gestures-client-protocol.h"
#include "xdg-output-client-protocol.h"

#include <algorithm>
#include <cstring>

namespace plainroot::wayland::internal {
namespace {

const wl_registry_listener registry_listener = {
    registry_global,
    registry_global_remove,
};
const xdg_wm_base_listener wm_listener = {
    wm_ping,
};
const wl_output_listener output_listener = {
    output_geometry,
    output_mode,
    output_done,
    output_scale,
    output_name,
    output_description,
};
const wl_seat_listener seat_listener = {
    seat_capabilities,
    seat_name,
};

void output_changed(plainroot_wayland_output_state *output) {
  if (output == nullptr) return;
  auto event = make_event(PLAINROOT_WAYLAND_EVENT_OUTPUT_CHANGED, 0, output->id);
  enqueue(output->display, event);
}

constexpr uint32_t kXdgOutputUsesWlDone = 3;

const zxdg_output_v1_listener logical_output_listener{
    [](void *data, zxdg_output_v1 *, int32_t x, int32_t y) {
      auto &geometry = static_cast<plainroot_wayland_output_state *>(data)->pending_logical;
      geometry.has_position = true;
      geometry.x = x;
      geometry.y = y;
    },
    [](void *data, zxdg_output_v1 *, int32_t width, int32_t height) {
      if (width <= 0 || height <= 0) return;
      auto &geometry = static_cast<plainroot_wayland_output_state *>(data)->pending_logical;
      geometry.width = static_cast<uint32_t>(width);
      geometry.height = static_cast<uint32_t>(height);
    },
    [](void *data, zxdg_output_v1 *object) {
      auto *output = static_cast<plainroot_wayland_output_state *>(data);
      if (zxdg_output_v1_get_version(object) < kXdgOutputUsesWlDone &&
          output->logical != output->pending_logical) {
        output->logical = output->pending_logical;
        output_changed(output);
      }
    },
    [](void *, zxdg_output_v1 *, const char *) {},
    [](void *, zxdg_output_v1 *, const char *) {},
};

void attach_logical_output(plainroot_wayland_output_state *output) {
  auto *manager = output->display->xdg_output_manager;
  if (manager == nullptr || output->xdg_output != nullptr ||
      (output->version < 2 &&
       zxdg_output_manager_v1_get_version(manager) >= kXdgOutputUsesWlDone))
    return;
  auto *object = zxdg_output_manager_v1_get_xdg_output(manager, output->object);
  if (object == nullptr) return;
  if (zxdg_output_v1_add_listener(object, &logical_output_listener, output) == 0)
    output->xdg_output = object;
  else
    zxdg_output_v1_destroy(object);
}

}  // namespace

void registry_global(void *data, wl_registry *registry, uint32_t name,
                     const char *interface, uint32_t version) {
  auto *display = static_cast<plainroot_wayland_display *>(data);
  if (display == nullptr || interface == nullptr) return;
  if (display->enable_fractional_scale)
    bind_scaling_global(display, registry, name, interface);

  if (std::strcmp(interface, zxdg_output_manager_v1_interface.name) == 0 &&
      display->xdg_output_manager == nullptr) {
    display->xdg_output_manager = static_cast<zxdg_output_manager_v1 *>(
        wl_registry_bind(registry, name, &zxdg_output_manager_v1_interface,
                         std::min(version, kXdgOutputUsesWlDone)));
    if (display->xdg_output_manager != nullptr) {
      display->xdg_output_manager_name = name;
      for (auto &[id, output] : display->outputs)
        attach_logical_output(output.get());
    }
    return;
  }
  if (std::strcmp(interface, wl_compositor_interface.name) == 0 &&
      display->compositor == nullptr) {
    const uint32_t bind_version =
        std::min(version, static_cast<uint32_t>(wl_compositor_interface.version));
    display->compositor = static_cast<wl_compositor *>(wl_registry_bind(
        registry, name, &wl_compositor_interface, bind_version));
    initialize_pointer_cursor(display);
    return;
  }
  if (std::strcmp(interface, wl_shm_interface.name) == 0 &&
      display->shared_memory == nullptr) {
    display->shared_memory = static_cast<wl_shm *>(wl_registry_bind(
        registry, name, &wl_shm_interface, 1));
    initialize_pointer_cursor(display);
    return;
  }
  if (std::strcmp(interface, xdg_wm_base_interface.name) == 0 &&
      display->wm_base == nullptr) {
    const uint32_t bind_version =
        std::min(version, static_cast<uint32_t>(xdg_wm_base_interface.version));
    display->wm_base = static_cast<xdg_wm_base *>(wl_registry_bind(
        registry, name, &xdg_wm_base_interface, bind_version));
    if (display->wm_base != nullptr)
      xdg_wm_base_add_listener(display->wm_base, &wm_listener, display);
    return;
  }
  if (std::strcmp(interface, xdg_activation_v1_interface.name) == 0 &&
      display->activation == nullptr) {
    display->activation = static_cast<xdg_activation_v1 *>(
        wl_registry_bind(registry, name, &xdg_activation_v1_interface, 1));
    if (display->activation != nullptr) display->activation_global_name = name;
    return;
  }
  if (std::strcmp(interface, wp_presentation_interface.name) == 0 &&
      display->presentation == nullptr) {
    display->presentation_global_name = name;
    display->presentation_global_available = true;
    display->presentation = static_cast<struct wp_presentation *>(
        wl_registry_bind(
        registry, name, &wp_presentation_interface,
        std::min(version,
                 static_cast<uint32_t>(wp_presentation_interface.version))));
    if (display->presentation != nullptr)
      wp_presentation_add_listener(display->presentation,
                                   &presentation_protocol_listener(), display);
    else
      display->presentation_global_available = false;
    return;
  }
  if (std::strcmp(interface, zxdg_exporter_v2_interface.name) == 0 &&
      display->xdg_exporter == nullptr) {
    display->xdg_exporter = static_cast<zxdg_exporter_v2 *>(wl_registry_bind(
        registry, name, &zxdg_exporter_v2_interface,
        std::min(version,
                 static_cast<uint32_t>(zxdg_exporter_v2_interface.version))));
    return;
  }
  if (std::strcmp(interface, zxdg_importer_v2_interface.name) == 0 &&
      display->xdg_importer == nullptr) {
    display->xdg_importer = static_cast<zxdg_importer_v2 *>(wl_registry_bind(
        registry, name, &zxdg_importer_v2_interface,
        std::min(version,
                 static_cast<uint32_t>(zxdg_importer_v2_interface.version))));
    return;
  }
#ifdef PLAINROOT_WAYLAND_HAS_XDG_DIALOG
  if (std::strcmp(interface, xdg_wm_dialog_v1_interface.name) == 0 &&
      display->xdg_dialog_manager == nullptr) {
    display->xdg_dialog_manager =
        static_cast<xdg_wm_dialog_v1 *>(wl_registry_bind(
            registry, name, &xdg_wm_dialog_v1_interface,
            std::min(version,
                     static_cast<uint32_t>(xdg_wm_dialog_v1_interface.version))));
    return;
  }
#endif
  if (std::strcmp(interface, zwlr_layer_shell_v1_interface.name) == 0 &&
      display->layer_shell == nullptr) {
    display->layer_shell_version = std::min(version, 4u);
    display->layer_shell = static_cast<zwlr_layer_shell_v1 *>(wl_registry_bind(
        registry, name, &zwlr_layer_shell_v1_interface,
        display->layer_shell_version));
    return;
  }
  if (std::strcmp(interface, wl_data_device_manager_interface.name) == 0 &&
      display->data_device_manager == nullptr) {
    const uint32_t bind_version =
        std::min(version, static_cast<uint32_t>(
                              wl_data_device_manager_interface.version));
    display->data_device_manager =
        static_cast<wl_data_device_manager *>(wl_registry_bind(
            registry, name, &wl_data_device_manager_interface, bind_version));
    update_data_device(display);
    return;
  }
  if (std::strcmp(interface, zwp_text_input_manager_v3_interface.name) == 0 &&
      display->text_manager == nullptr) {
    display->text_manager = static_cast<zwp_text_input_manager_v3 *>(
        wl_registry_bind(registry, name, &zwp_text_input_manager_v3_interface, 1));
    display->text_manager_name = name;
    bind_text_input(display);
    return;
  }
  if (std::strcmp(interface, zwp_pointer_gestures_v1_interface.name) == 0 &&
      !display->gesture_manager) {
    display->gesture_manager = static_cast<zwp_pointer_gestures_v1 *>(
        wl_registry_bind(registry, name, &zwp_pointer_gestures_v1_interface,
                         std::min(version, 2u)));
    display->gesture_manager_name = name;
    bind_gestures(display);
    return;
  }
  if (std::strcmp(interface, wl_seat_interface.name) == 0 &&
      display->seat == nullptr) {
    const uint32_t bind_version =
        std::min(version, static_cast<uint32_t>(wl_seat_interface.version));
    display->seat = static_cast<wl_seat *>(wl_registry_bind(
        registry, name, &wl_seat_interface, bind_version));
    if (display->seat != nullptr) {
      display->seat_global_name = name;
      bind_text_input(display);
      wl_seat_add_listener(display->seat, &seat_listener, display);
    }
    return;
  }
  if (std::strcmp(interface, wl_output_interface.name) != 0) return;

  try {
    auto output = std::make_unique<plainroot_wayland_output_state>();
    output->display = display;
    output->global_name = name;
    output->id = display->next_output_id++;
    output->version =
        std::min(version, static_cast<uint32_t>(wl_output_interface.version));
    output->object = static_cast<wl_output *>(wl_registry_bind(
        registry, name, &wl_output_interface, output->version));
    if (output->object == nullptr) return;

    const auto id = output->id;
    auto *registered = output.get();
    if (wl_output_add_listener(output->object, &output_listener,
                               output.get()) != 0) {
      wl_output_destroy(output->object);
      output->object = nullptr;
      return;
    }
    wl_output *native_output = output->object;
    try {
      display->output_globals.emplace(name, id);
      display->output_objects.emplace(native_output, id);
      display->outputs.emplace(id, std::move(output));
    } catch (...) {
      const auto global_it = display->output_globals.find(name);
      if (global_it != display->output_globals.end())
        display->output_globals.erase(global_it);
      const auto object_it = display->output_objects.find(native_output);
      if (object_it != display->output_objects.end())
        display->output_objects.erase(object_it);
      wl_output_destroy(native_output);
      display->event_allocation_failed = true;
      return;
    }
    attach_logical_output(registered);
    enqueue(display, make_event(PLAINROOT_WAYLAND_EVENT_OUTPUT_ADDED, 0, id));
  } catch (...) {
    display->event_allocation_failed = true;
  }
}

void registry_global_remove(void *data, wl_registry *, uint32_t name) {
  auto *display = static_cast<plainroot_wayland_display *>(data);
  if (display == nullptr) return;
  remove_output(display, name);
  remove_scaling_global(display, name);
  if (display->xdg_output_manager != nullptr &&
      display->xdg_output_manager_name == name) {
    zxdg_output_manager_v1_destroy(display->xdg_output_manager);
    display->xdg_output_manager = nullptr;
    display->xdg_output_manager_name = 0;
  }
  if (display->gesture_manager && display->gesture_manager_name == name)
    release_gesture_manager(display);
  if (display->text_manager && display->text_manager_name == name) {
    release_text_input(display);
    zwp_text_input_manager_v3_destroy(display->text_manager);
    display->text_manager = nullptr;
  }
  if (display->seat != nullptr && display->seat_global_name == name) {
    release_text_input(display);
    update_seat(display, 0);
    wl_seat_destroy(display->seat);
    display->seat = nullptr;
    display->seat_global_name = 0;
  }
  if (display->presentation != nullptr &&
      display->presentation_global_name == name)
    display->presentation_global_available = false;
  if (display->activation != nullptr && display->activation_global_name == name) {
    xdg_activation_v1_destroy(display->activation);
    display->activation = nullptr;
    display->activation_global_name = 0;
  }
}

void remove_output(plainroot_wayland_display *display, uint32_t global_name) {
  if (display == nullptr) return;
  const auto global = display->output_globals.find(global_name);
  if (global == display->output_globals.end()) return;
  const uint64_t id = global->second;
  const auto output_it = display->outputs.find(id);
  if (output_it == display->outputs.end()) return;

  auto *output = output_it->second.get();
  if (output->xdg_output != nullptr)
    zxdg_output_v1_destroy(output->xdg_output);
  if (output->object != nullptr) {
    display->output_objects.erase(output->object);
    wl_output_destroy(output->object);
  }
  display->output_globals.erase(global);
  display->outputs.erase(output_it);

  for (auto &[window_id, window] : display->windows) {
    if (window->entered_outputs.erase(id) != 0) {
      enqueue(display, make_event(PLAINROOT_WAYLAND_EVENT_WINDOW_OUTPUT_LEAVE,
                                  window_id, id));
      update_window_scale(window.get());
    }
  }
  enqueue(display, make_event(PLAINROOT_WAYLAND_EVENT_OUTPUT_REMOVED, 0, id));
}

void output_geometry(void *data, wl_output *, int32_t x, int32_t y,
                     int32_t, int32_t, int32_t, const char *make,
                     const char *model, int32_t transform) {
  auto *output = static_cast<plainroot_wayland_output_state *>(data);
  if (output == nullptr) return;
  output->x = x;
  output->y = y;
  try {
    output->make = make == nullptr ? "" : make;
    output->model = model == nullptr ? "" : model;
  } catch (...) {
    output->display->event_allocation_failed = true;
    return;
  }
  output->transform = transform;
  if (output->version < 2) output_changed(output);
}

void output_mode(void *data, wl_output *, uint32_t flags, int32_t width,
                 int32_t height, int32_t refresh) {
  auto *output = static_cast<plainroot_wayland_output_state *>(data);
  if (output == nullptr || (flags & WL_OUTPUT_MODE_CURRENT) == 0) return;
  output->width = width;
  output->height = height;
  output->refresh = refresh;
  if (output->version < 2) output_changed(output);
}

void output_done(void *data, wl_output *) {
  auto *output = static_cast<plainroot_wayland_output_state *>(data);
  if (output == nullptr) return;
  if (output->xdg_output != nullptr &&
      zxdg_output_v1_get_version(output->xdg_output) >= kXdgOutputUsesWlDone)
    output->logical = output->pending_logical;
  output->ready = true;
  output_changed(output);
}

void output_scale(void *data, wl_output *, int32_t factor) {
  auto *output = static_cast<plainroot_wayland_output_state *>(data);
  if (output == nullptr) return;
  output->scale = factor > 0 ? static_cast<uint32_t>(factor) : 1;
  if (output->version < 2) output_changed(output);
  for (auto &[id, window] : output->display->windows) {
    if (window->entered_outputs.contains(output->id))
      update_window_scale(window.get());
  }
}

void output_name(void *data, wl_output *, const char *name) {
  auto *output = static_cast<plainroot_wayland_output_state *>(data);
  if (output == nullptr) return;
  try {
    output->name = name == nullptr ? "" : name;
  } catch (...) {
    output->display->event_allocation_failed = true;
  }
}

void output_description(void *data, wl_output *, const char *description) {
  auto *output = static_cast<plainroot_wayland_output_state *>(data);
  if (output == nullptr) return;
  try {
    output->description = description == nullptr ? "" : description;
  } catch (...) {
    output->display->event_allocation_failed = true;
  }
}

void wm_ping(void *, xdg_wm_base *wm_base, uint32_t serial) {
  xdg_wm_base_pong(wm_base, serial);
}

}  // namespace plainroot::wayland::internal
