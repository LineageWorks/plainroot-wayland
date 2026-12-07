#ifndef PLAINROOT_WAYLAND_INTERNAL_HPP
#define PLAINROOT_WAYLAND_INTERNAL_HPP

#include <plainroot/wayland/wayland.h>

#include "xdg-shell-client-protocol.h"
#include "text-input-client-protocol.h"
#include <optional>
#include "xdg-foreign-client-protocol.h"
#include "wlr-layer-shell-client-protocol.h"
#include "presentation-time-client-protocol.h"
#include "xdg-activation-client-protocol.h"
#ifdef PLAINROOT_WAYLAND_HAS_XDG_DIALOG
#include "xdg-dialog-client-protocol.h"
#endif

#include <wayland-client.h>
#include <wayland-cursor.h>
#include <xkbcommon/xkbcommon.h>

#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

struct plainroot_wayland_output_state {
  struct LogicalGeometry {
    bool has_position = false;
    int32_t x = 0;
    int32_t y = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    bool operator==(const LogicalGeometry &) const = default;
  };

  plainroot_wayland_display *display = nullptr;
  uint32_t global_name = 0;
  uint32_t version = 1;
  uint64_t id = 0;
  wl_output *object = nullptr;
  struct zxdg_output_v1 *xdg_output = nullptr;
  LogicalGeometry logical, pending_logical;
  int32_t x = 0;
  int32_t y = 0;
  int32_t width = 0;
  int32_t height = 0;
  int32_t refresh = 0;
  int32_t transform = WL_OUTPUT_TRANSFORM_NORMAL;
  uint32_t scale = 1;
  bool ready = false;
  std::string name;
  std::string description;
  std::string make;
  std::string model;
};

struct plainroot_wayland_window {
  plainroot_wayland_display *display = nullptr;
  uint64_t id = 0;
  wl_surface *surface = nullptr;
  wl_callback *frame_callback = nullptr;
  std::unordered_map<struct wp_presentation_feedback *, uint64_t>
      presentation_feedbacks;
  xdg_surface *xdg = nullptr;
  xdg_toplevel *toplevel = nullptr;
  xdg_popup *popup = nullptr;
  uint64_t popup_parent_id = 0;
  uint32_t popup_reposition_token = 0;
  uint32_t pointer_press_serial = 0;
  uint32_t pointer_press_code = 0;
  uint32_t key_press_serial = 0;
  uint32_t key_press_code = 0;
  zxdg_exported_v2 *exported = nullptr;
  zxdg_imported_v2 *imported_parent = nullptr;
#ifdef PLAINROOT_WAYLAND_HAS_XDG_DIALOG
  xdg_dialog_v1 *dialog = nullptr;
#endif
  zwlr_layer_surface_v1 *layer_surface = nullptr;
  uint32_t width = 800;
  uint32_t height = 600;
  uint32_t minimum_width = 0;
  uint32_t minimum_height = 0;
  uint32_t maximum_width = 0;
  uint32_t maximum_height = 0;
  float scale = 1.0F;
  int32_t preferred_scale = 0;
  struct wp_fractional_scale_v1 *fractional_scale = nullptr;
  struct wp_viewport *viewport = nullptr;
  uint32_t fractional_scale_units = 0;
  uint64_t generation = 1;
  uint64_t next_frame_sequence = 0;
  uint64_t pending_presentation_feedback_sequence = 0;
  bool configured = false;
  bool pending_suspended = false;
  bool suspended = false;
  bool close_requested = false;
  bool keyboard_focused = false;
  bool pointer_entered = false;
  int32_t pending_width = 0;
  int32_t pending_height = 0;
  std::set<uint64_t> entered_outputs;
  std::string title;
  std::string app_id;
  std::string exported_handle;
};

struct plainroot_wayland_clipboard_source {
  ~plainroot_wayland_clipboard_source();

  plainroot_wayland_display *display = nullptr;
  wl_data_source *object = nullptr;
  std::string text;
  bool uri_list = false;
  int file_fd = -1;
  uint64_t file_size = 0;
};

struct plainroot_wayland_activation_request {
  plainroot_wayland_display *display;
  uint64_t id;
  plainroot_wayland_activation_token_fn callback;
  void *user_data;
  xdg_activation_token_v1 *proxy = nullptr;

  ~plainroot_wayland_activation_request() {
    if (proxy != nullptr) xdg_activation_token_v1_destroy(proxy);
  }
};

struct text_edit_batch {
  uint64_t field_id = 0;
  uint32_t serial = 0;
  std::string preedit;
  std::optional<std::string> commit;
  int32_t cursor_begin = 0, cursor_end = 0;
  uint32_t before = 0, after = 0;
};
struct queued_event {
  plainroot_wayland_event_v1 event;
  std::unique_ptr<text_edit_batch> edit;
};
struct plainroot_wayland_display {
  bool enable_fractional_scale = false;
  struct wp_fractional_scale_manager_v1 *fractional_scale_manager = nullptr;
  uint32_t fractional_scale_manager_name = 0;
  struct wp_viewporter *viewporter = nullptr;
  uint32_t viewporter_name = 0;
  struct zxdg_output_manager_v1 *xdg_output_manager = nullptr;
  uint32_t xdg_output_manager_name = 0;
  zwp_text_input_manager_v3 *text_manager = nullptr;
  uint32_t text_manager_name = 0;
  zwp_text_input_v3 *text_input = nullptr;
  uint64_t text_window = 0;
  uint32_t text_serial = 0, enabled_serial = 0;
  plainroot_wayland_text_input_state_v1 sent_text{};
  std::optional<std::string> sent_surrounding;
  bool defer_text_state = false;
  text_edit_batch pending_edit;
  std::unique_ptr<text_edit_batch> delivered_edit;
  wl_display *connection = nullptr;
  wl_registry *registry = nullptr;
  wl_compositor *compositor = nullptr;
  wl_shm *shared_memory = nullptr;
  wl_cursor_theme *cursor_theme = nullptr;
  wl_surface *cursor_surface = nullptr;
  xdg_wm_base *wm_base = nullptr;
  xdg_activation_v1 *activation = nullptr;
  uint32_t activation_global_name = 0;
  uint64_t next_activation_request = 1;
  std::unordered_map<uint64_t, std::unique_ptr<plainroot_wayland_activation_request>>
      activation_requests;
  struct wp_presentation *presentation = nullptr;
  uint32_t presentation_global_name = 0;
  uint32_t presentation_clock_id = 0;
  bool presentation_clock_id_valid = false;
  bool presentation_global_available = false;
  zxdg_exporter_v2 *xdg_exporter = nullptr;
  zxdg_importer_v2 *xdg_importer = nullptr;
#ifdef PLAINROOT_WAYLAND_HAS_XDG_DIALOG
  xdg_wm_dialog_v1 *xdg_dialog_manager = nullptr;
#endif
  zwlr_layer_shell_v1 *layer_shell = nullptr;
  uint32_t layer_shell_version = 0;
  wl_seat *seat = nullptr;
  wl_data_device_manager *data_device_manager = nullptr;
  wl_data_device *data_device = nullptr;
  uint32_t seat_global_name = 0;
  struct zwp_pointer_gestures_v1 *gesture_manager = nullptr;
  uint32_t gesture_manager_name = 0;
  struct zwp_pointer_gesture_swipe_v1 *swipe = nullptr;
  struct zwp_pointer_gesture_pinch_v1 *pinch = nullptr;
  // The begin surface owns the sequence until completion or cancellation.
  plainroot_wayland_event_v1 active_gesture{};
  wl_pointer *pointer = nullptr;
  wl_keyboard *keyboard = nullptr;
  xkb_context *xkb = nullptr;
  xkb_keymap *keymap = nullptr;
  xkb_state *key_state = nullptr;
  uint64_t next_window_id = 1;
  uint64_t next_output_id = 1;
  std::thread::id owner_thread;
  std::map<uint64_t, std::unique_ptr<plainroot_wayland_output_state>> outputs;
  std::unordered_map<uint32_t, uint64_t> output_globals;
  std::unordered_map<wl_output *, uint64_t> output_objects;
  std::map<uint64_t, std::unique_ptr<plainroot_wayland_window>> windows;
  std::unordered_map<wl_surface *, plainroot_wayland_window *> surfaces;
  std::unordered_map<wl_data_offer *, std::vector<std::string>> data_offers;
  std::unordered_map<wl_data_source *,
                     std::unique_ptr<plainroot_wayland_clipboard_source>>
      clipboard_sources;
  wl_data_offer *selection_offer = nullptr;
  wl_data_source *current_clipboard_source = nullptr;
  std::string received_clipboard_text;
  uint32_t last_input_serial = 0;
  uint64_t popup_id = 0;
  uint32_t delivered_input_serial = 0;
  uint64_t delivered_input_window_id = 0;
  std::deque<queued_event> events;
  std::deque<plainroot_wayland_presentation_feedback_v1>
      presentation_feedback_events;
  plainroot_wayland_window *keyboard_window = nullptr;
  plainroot_wayland_window *pointer_window = nullptr;
  double pointer_x = 0.0;
  double pointer_y = 0.0;
  bool event_allocation_failed = false;
};

namespace plainroot::wayland::internal {

uint32_t current_modifiers(const plainroot_wayland_display *display);

void set_error(char *buffer, size_t size, const char *message);
void set_error(char *buffer, size_t size, const std::string &message);
bool owner_thread(const plainroot_wayland_display *display);
void enqueue(plainroot_wayland_display *display,
             const plainroot_wayland_event_v1 &event) noexcept;
plainroot_wayland_event_v1 make_event(uint32_t type,
                                    uint64_t window_id = 0,
                                    uint64_t output_id = 0) noexcept;
void update_window_scale(plainroot_wayland_window *window);
constexpr uint32_t fractional_scale_denominator = 120;
void bind_scaling_global(plainroot_wayland_display *display, wl_registry *registry,
                         uint32_t name, const char *interface);
void remove_scaling_global(plainroot_wayland_display *display, uint32_t name);
void attach_fractional_scale(plainroot_wayland_window *window);
void release_fractional_scale(plainroot_wayland_window *window);
void update_window_viewport(plainroot_wayland_window *window);
void destroy_window(plainroot_wayland_window *window) noexcept;
const xdg_surface_listener &xdg_surface_protocol_listener();
const xdg_toplevel_listener &toplevel_protocol_listener();
const wl_surface_listener &surface_protocol_listener();
void remove_output(plainroot_wayland_display *display, uint32_t global_name);
const zwp_text_input_v3_listener &text_input_listener();
void bind_text_input(plainroot_wayland_display *display);
void release_text_input(plainroot_wayland_display *display);
void bind_gestures(plainroot_wayland_display *display);
void release_gestures(plainroot_wayland_display *display);
void release_gesture_manager(plainroot_wayland_display *display);
void cancel_gesture(plainroot_wayland_display *display);
void release_pointer(plainroot_wayland_display *display);
void update_seat(plainroot_wayland_display *display, uint32_t capabilities);
void initialize_pointer_cursor(plainroot_wayland_display *display) noexcept;
void destroy_pointer_cursor(plainroot_wayland_display *display) noexcept;
void update_data_device(plainroot_wayland_display *display);
void destroy_clipboard(plainroot_wayland_display *display) noexcept;

void registry_global(void *data, wl_registry *registry, uint32_t name,
                     const char *interface, uint32_t version);
void registry_global_remove(void *data, wl_registry *registry, uint32_t name);
void output_geometry(void *data, wl_output *output, int32_t x, int32_t y,
                     int32_t physical_width, int32_t physical_height,
                     int32_t subpixel, const char *make, const char *model,
                     int32_t transform);
void output_mode(void *data, wl_output *output, uint32_t flags, int32_t width,
                 int32_t height, int32_t refresh);
void output_done(void *data, wl_output *output);
void output_scale(void *data, wl_output *output, int32_t factor);
void output_name(void *data, wl_output *output, const char *name);
void output_description(void *data, wl_output *output,
                        const char *description);

void wm_ping(void *data, xdg_wm_base *wm_base, uint32_t serial);
void surface_configure(void *data, xdg_surface *surface, uint32_t serial);
void exported_handle(void *data, zxdg_exported_v2 *exported,
                     const char *handle);
void toplevel_configure(void *data, xdg_toplevel *toplevel, int32_t width,
                        int32_t height, wl_array *states);
void toplevel_close(void *data, xdg_toplevel *toplevel);
void toplevel_configure_bounds(void *data, xdg_toplevel *toplevel,
                               int32_t width, int32_t height);
void toplevel_wm_capabilities(void *data, xdg_toplevel *toplevel,
                              wl_array *capabilities);
void surface_enter(void *data, wl_surface *surface, wl_output *output);
void surface_leave(void *data, wl_surface *surface, wl_output *output);
void surface_preferred_scale(void *data, wl_surface *surface, int32_t scale);
void surface_preferred_transform(void *data, wl_surface *surface,
                                 uint32_t transform);
void surface_frame_done(void *data, wl_callback *callback,
                        uint32_t callback_data);
void presentation_clock_id(void *data, struct wp_presentation *presentation,
                           uint32_t clock_id);
void presentation_feedback_sync_output(
    void *data, struct wp_presentation_feedback *feedback,
    struct wl_output *output);
void presentation_feedback_presented(
    void *data, struct wp_presentation_feedback *feedback,
    uint32_t seconds_high,
    uint32_t seconds_low, uint32_t nanoseconds,
    uint32_t refresh_nanoseconds, uint32_t sequence_high,
    uint32_t sequence_low, uint32_t flags);
void presentation_feedback_discarded(
    void *data, struct wp_presentation_feedback *feedback);
const wl_callback_listener &frame_protocol_listener();
const struct wp_presentation_listener &presentation_protocol_listener();
const struct wp_presentation_feedback_listener &
presentation_feedback_protocol_listener();
const zwlr_layer_surface_v1_listener &layer_surface_protocol_listener();
void layer_surface_configure(void *data, zwlr_layer_surface_v1 *surface,
                             uint32_t serial, uint32_t width,
                             uint32_t height);
void layer_surface_closed(void *data, zwlr_layer_surface_v1 *surface);

void seat_capabilities(void *data, wl_seat *seat, uint32_t capabilities);
void seat_name(void *data, wl_seat *seat, const char *name);
const wl_keyboard_listener &keyboard_protocol_listener();
const wl_pointer_listener &pointer_protocol_listener();
void keyboard_keymap(void *data, wl_keyboard *keyboard, uint32_t format,
                     int32_t fd, uint32_t size);
void keyboard_enter(void *data, wl_keyboard *keyboard, uint32_t serial,
                    wl_surface *surface, wl_array *keys);
void keyboard_leave(void *data, wl_keyboard *keyboard, uint32_t serial,
                    wl_surface *surface);
void keyboard_key(void *data, wl_keyboard *keyboard, uint32_t serial,
                  uint32_t time, uint32_t key, uint32_t state);
void keyboard_modifiers(void *data, wl_keyboard *keyboard, uint32_t serial,
                        uint32_t depressed, uint32_t latched, uint32_t locked,
                        uint32_t group);
void keyboard_repeat_info(void *data, wl_keyboard *keyboard, int32_t rate,
                          int32_t delay);
void pointer_enter(void *data, wl_pointer *pointer, uint32_t serial,
                   wl_surface *surface, wl_fixed_t x, wl_fixed_t y);
void pointer_leave(void *data, wl_pointer *pointer, uint32_t serial,
                   wl_surface *surface);
void pointer_motion(void *data, wl_pointer *pointer, uint32_t time,
                    wl_fixed_t x, wl_fixed_t y);
void pointer_button(void *data, wl_pointer *pointer, uint32_t serial,
                    uint32_t time, uint32_t button, uint32_t state);
void pointer_axis(void *data, wl_pointer *pointer, uint32_t time,
                  uint32_t axis, wl_fixed_t value);
void pointer_frame(void *data, wl_pointer *pointer);
void pointer_axis_source(void *data, wl_pointer *pointer, uint32_t source);
void pointer_axis_stop(void *data, wl_pointer *pointer, uint32_t time,
                       uint32_t axis);
void pointer_axis_discrete(void *data, wl_pointer *pointer, uint32_t axis,
                           int32_t discrete);
void pointer_axis_value120(void *data, wl_pointer *pointer, uint32_t axis,
                           int32_t value120);
void pointer_axis_relative_direction(void *data, wl_pointer *pointer,
                                     uint32_t axis, uint32_t direction);

}  // namespace plainroot::wayland::internal

#endif
