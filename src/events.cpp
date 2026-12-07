#include "internal.hpp"

#include <algorithm>
#include <cstring>
#include <cstddef>

namespace plainroot::wayland::internal {

void set_error(char *buffer, size_t size, const char *message) {
  if (buffer == nullptr || size == 0) return;
  const char *source = message == nullptr ? "unknown error" : message;
  const size_t length = std::min(size - 1, std::strlen(source));
  std::memcpy(buffer, source, length);
  buffer[length] = '\0';
}

void set_error(char *buffer, size_t size, const std::string &message) {
  set_error(buffer, size, message.c_str());
}

bool owner_thread(const plainroot_wayland_display *display) {
  return display != nullptr &&
         display->owner_thread == std::this_thread::get_id();
}

plainroot_wayland_event_v1 make_event(uint32_t type, uint64_t window_id,
                                    uint64_t output_id) noexcept {
  plainroot_wayland_event_v1 event{};
  event.struct_size = sizeof(event);
  event.type = type;
  event.window_id = window_id;
  event.output_id = output_id;
  return event;
}

void enqueue(plainroot_wayland_display *display,
             const plainroot_wayland_event_v1 &event) noexcept {
  if (display == nullptr) return;
  try {
    display->events.push_back({event, {}});
  } catch (...) {
    display->event_allocation_failed = true;
  }
}

}  // namespace plainroot::wayland::internal

extern "C" {

uint32_t plainroot_wayland_abi_version(void) {
  return PLAINROOT_WAYLAND_ABI_VERSION;
}

int plainroot_wayland_display_next_event(plainroot_wayland_display *display,
                                       plainroot_wayland_event_v1 *event) {
  constexpr size_t legacy_size = offsetof(plainroot_wayland_event_v1, input_serial);
  if (display == nullptr || event == nullptr ||
      event->struct_size < legacy_size ||
      !plainroot::wayland::internal::owner_thread(display))
    return 0;
  if (display->events.empty()) return 0;
  auto &queued = display->events.front();
  const auto &next = queued.event;
  display->delivered_edit = std::move(queued.edit);
  if (display->delivered_edit && next.window_id == display->text_window &&
      display->delivered_edit->field_id == display->sent_text.field_id)
    display->defer_text_state = display->delivered_edit->serial != display->text_serial;
  const size_t size = std::min<size_t>(event->struct_size, sizeof(*event));
  display->delivered_input_serial = next.input_serial;
  display->delivered_input_window_id = next.window_id;
  std::memcpy(event, &next, size);
  event->struct_size = static_cast<uint32_t>(size);
  display->events.pop_front();
  return 1;
}

int plainroot_wayland_display_has_presentation_feedback_v1(
    const plainroot_wayland_display *display) {
  return plainroot::wayland::internal::owner_thread(display) &&
         display->presentation != nullptr &&
         display->presentation_global_available &&
         display->presentation_clock_id_valid;
}

int plainroot_wayland_display_next_presentation_feedback_v1(
    plainroot_wayland_display *display,
    plainroot_wayland_presentation_feedback_v1 *feedback) {
  if (display == nullptr || feedback == nullptr ||
      feedback->struct_size <
          sizeof(plainroot_wayland_presentation_feedback_v1) ||
      !plainroot::wayland::internal::owner_thread(display) ||
      display->presentation_feedback_events.empty())
    return 0;
  *feedback = display->presentation_feedback_events.front();
  display->presentation_feedback_events.pop_front();
  return 1;
}

size_t plainroot_wayland_display_output_count(
    const plainroot_wayland_display *display) {
  if (display == nullptr ||
      !plainroot::wayland::internal::owner_thread(display))
    return 0;
  return display->outputs.size();
}

int plainroot_wayland_display_get_output(
    const plainroot_wayland_display *display, size_t index,
    plainroot_wayland_output_v1 *output) {
  if (display == nullptr || output == nullptr ||
      output->struct_size < sizeof(plainroot_wayland_output_v1) ||
      !plainroot::wayland::internal::owner_thread(display) ||
      index >= display->outputs.size())
    return 0;
  auto it = display->outputs.begin();
  std::advance(it, static_cast<ptrdiff_t>(index));
  const auto &source = *it->second;
  output->output_id = source.id;
  output->x = source.logical.has_position ? source.logical.x : source.x;
  output->y = source.logical.has_position ? source.logical.y : source.y;
  output->width_pixels = source.width > 0 ? source.width : 0;
  output->height_pixels = source.height > 0 ? source.height : 0;
  uint32_t logical_width = output->width_pixels / source.scale;
  uint32_t logical_height = output->height_pixels / source.scale;
  if (source.transform == WL_OUTPUT_TRANSFORM_90 ||
      source.transform == WL_OUTPUT_TRANSFORM_270 ||
      source.transform == WL_OUTPUT_TRANSFORM_FLIPPED_90 ||
      source.transform == WL_OUTPUT_TRANSFORM_FLIPPED_270)
    std::swap(logical_width, logical_height);
  output->width_logical = source.logical.width != 0 ? source.logical.width : logical_width;
  output->height_logical = source.logical.height != 0 ? source.logical.height : logical_height;
  output->scale = source.scale;
  output->refresh_millihertz = source.refresh;
  output->transform = source.transform;
  auto copy = [](char *destination, size_t capacity, const std::string &value) {
    const size_t length = std::min(capacity - 1, value.size());
    std::memcpy(destination, value.data(), length);
    destination[length] = '\0';
  };
  copy(output->name, sizeof(output->name), source.name);
  copy(output->description, sizeof(output->description), source.description);
  copy(output->make, sizeof(output->make), source.make);
  copy(output->model, sizeof(output->model), source.model);
  return 1;
}

}  // extern "C"
