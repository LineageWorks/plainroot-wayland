#ifndef LATTICE_WAYLAND_WAYLAND_H
#define LATTICE_WAYLAND_WAYLAND_H

#include <stddef.h>
#include <stdint.h>

#if defined _WIN32 || defined __CYGWIN__
#  ifdef LATTICE_WAYLAND_BUILD
#    define LATTICE_WAYLAND_API __declspec(dllexport)
#  else
#    define LATTICE_WAYLAND_API __declspec(dllimport)
#  endif
#elif defined __GNUC__
#  define LATTICE_WAYLAND_API __attribute__((visibility("default")))
#else
#  define LATTICE_WAYLAND_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define LATTICE_WAYLAND_ABI_VERSION 1u

typedef struct lattice_wayland_display lattice_wayland_display;
typedef struct lattice_wayland_window lattice_wayland_window;

enum lattice_wayland_layer_v1 {
  LATTICE_WAYLAND_LAYER_BACKGROUND = 0,
  LATTICE_WAYLAND_LAYER_BOTTOM = 1,
  LATTICE_WAYLAND_LAYER_TOP = 2,
  LATTICE_WAYLAND_LAYER_OVERLAY = 3,
};

enum lattice_wayland_layer_anchor_v1 {
  LATTICE_WAYLAND_LAYER_ANCHOR_TOP = 1u << 0,
  LATTICE_WAYLAND_LAYER_ANCHOR_BOTTOM = 1u << 1,
  LATTICE_WAYLAND_LAYER_ANCHOR_LEFT = 1u << 2,
  LATTICE_WAYLAND_LAYER_ANCHOR_RIGHT = 1u << 3,
};

enum lattice_wayland_layer_keyboard_interactivity_v1 {
  LATTICE_WAYLAND_LAYER_KEYBOARD_NONE = 0,
  LATTICE_WAYLAND_LAYER_KEYBOARD_EXCLUSIVE = 1,
  LATTICE_WAYLAND_LAYER_KEYBOARD_ON_DEMAND = 2,
};

typedef struct lattice_wayland_display_options_v1 {
  uint32_t struct_size;
  /* Null uses the display selected by WAYLAND_DISPLAY and XDG_RUNTIME_DIR. */
  const char *display_name;
} lattice_wayland_display_options_v1;

typedef struct lattice_wayland_window_options_v1 {
  uint32_t struct_size;
  const char *title;
  const char *app_id;
  uint32_t initial_width;
  uint32_t initial_height;
  uint32_t minimum_width;
  uint32_t minimum_height;
} lattice_wayland_window_options_v1;

/* Layer surfaces are optional compositor capabilities. A zero width or
 * height asks the compositor to size that dimension from opposing anchors.
 * output_id zero lets the compositor choose an output. */
typedef struct lattice_wayland_layer_surface_options_v1 {
  uint32_t struct_size;
  uint64_t output_id;
  const char *namespace_name;
  uint32_t layer;
  uint32_t anchors;
  uint32_t width;
  uint32_t height;
  int32_t exclusive_zone;
  uint32_t keyboard_interactivity;
  /* Optional logical-unit margins ordered top, right, bottom, left. Older
   * v1 callers may omit this appended field. */
  int32_t margins[4];
} lattice_wayland_layer_surface_options_v1;

typedef struct lattice_wayland_output_v1 {
  uint32_t struct_size;
  uint64_t output_id;
  /* Position is in compositor surface coordinates; modes are physical px. */
  int32_t x;
  int32_t y;
  uint32_t width_pixels;
  uint32_t height_pixels;
  uint32_t width_logical;
  uint32_t height_logical;
  /* wl_output integer scale and transform values. */
  uint32_t scale;
  int32_t refresh_millihertz;
  int32_t transform;
  char name[128];
  char description[256];
  char make[128];
  char model[128];
} lattice_wayland_output_v1;

enum lattice_wayland_output_transform_v1 {
  LATTICE_WAYLAND_OUTPUT_TRANSFORM_NORMAL = 0,
  LATTICE_WAYLAND_OUTPUT_TRANSFORM_90 = 1,
  LATTICE_WAYLAND_OUTPUT_TRANSFORM_180 = 2,
  LATTICE_WAYLAND_OUTPUT_TRANSFORM_270 = 3,
  LATTICE_WAYLAND_OUTPUT_TRANSFORM_FLIPPED = 4,
  LATTICE_WAYLAND_OUTPUT_TRANSFORM_FLIPPED_90 = 5,
  LATTICE_WAYLAND_OUTPUT_TRANSFORM_FLIPPED_180 = 6,
  LATTICE_WAYLAND_OUTPUT_TRANSFORM_FLIPPED_270 = 7,
};

enum lattice_wayland_event_type_v1 {
  LATTICE_WAYLAND_EVENT_OUTPUT_ADDED = 1,
  LATTICE_WAYLAND_EVENT_OUTPUT_CHANGED = 2,
  LATTICE_WAYLAND_EVENT_OUTPUT_REMOVED = 3,
  LATTICE_WAYLAND_EVENT_WINDOW_CONFIGURED = 4,
  LATTICE_WAYLAND_EVENT_WINDOW_CLOSE_REQUESTED = 5,
  LATTICE_WAYLAND_EVENT_WINDOW_OUTPUT_ENTER = 6,
  LATTICE_WAYLAND_EVENT_WINDOW_OUTPUT_LEAVE = 7,
  LATTICE_WAYLAND_EVENT_WINDOW_SCALE_CHANGED = 8,
  LATTICE_WAYLAND_EVENT_KEYBOARD_FOCUS_IN = 9,
  LATTICE_WAYLAND_EVENT_KEYBOARD_FOCUS_OUT = 10,
  LATTICE_WAYLAND_EVENT_KEY = 11,
  LATTICE_WAYLAND_EVENT_POINTER_ENTER = 12,
  LATTICE_WAYLAND_EVENT_POINTER_LEAVE = 13,
  LATTICE_WAYLAND_EVENT_POINTER_MOTION = 14,
  LATTICE_WAYLAND_EVENT_POINTER_BUTTON = 15,
  LATTICE_WAYLAND_EVENT_POINTER_AXIS = 16,
  LATTICE_WAYLAND_EVENT_KEYBOARD_REPEAT_INFO = 17,
  LATTICE_WAYLAND_EVENT_WINDOW_FRAME_READY = 18,
};

enum lattice_wayland_event_flags_v1 {
  LATTICE_WAYLAND_EVENT_FLAG_PRESSED = 1u << 0,
  LATTICE_WAYLAND_EVENT_FLAG_RELEASED = 1u << 1,
  LATTICE_WAYLAND_EVENT_FLAG_HORIZONTAL = 1u << 2,
  LATTICE_WAYLAND_EVENT_FLAG_VERTICAL = 1u << 3,
};

enum lattice_wayland_modifier_v1 {
  LATTICE_WAYLAND_MODIFIER_SHIFT = 1u << 0,
  LATTICE_WAYLAND_MODIFIER_CONTROL = 1u << 1,
  LATTICE_WAYLAND_MODIFIER_ALT = 1u << 2,
  LATTICE_WAYLAND_MODIFIER_SUPER = 1u << 3,
  LATTICE_WAYLAND_MODIFIER_CAPS_LOCK = 1u << 4,
  LATTICE_WAYLAND_MODIFIER_NUM_LOCK = 1u << 5,
};

typedef struct lattice_wayland_event_v1 {
  uint32_t struct_size;
  uint32_t type;
  /* Type-specific event flags, e.g. pressed/released or scroll axis. */
  uint32_t flags;
  uint32_t time_milliseconds;
  uint64_t window_id;
  uint64_t output_id;
  /* Linux evdev key/button code. For keys, keysym is an XKB keysym. */
  uint32_t code;
  uint32_t keysym;
  uint32_t modifiers;
  /* Configure dimensions and keyboard repeat rate/delay use these fields. */
  int32_t width;
  int32_t height;
  /* Configure scale; pointer position and axis values are logical units. */
  float scale;
  float x;
  float y;
  float delta_x;
  float delta_y;
} lattice_wayland_event_v1;

typedef struct lattice_wayland_window_state_v1 {
  uint32_t struct_size;
  uint32_t flags;
  uint64_t window_id;
  uint64_t generation;
  uint32_t width;
  uint32_t height;
  float scale;
} lattice_wayland_window_state_v1;

enum lattice_wayland_window_state_flags_v1 {
  LATTICE_WAYLAND_WINDOW_CONFIGURED = 1u << 0,
  LATTICE_WAYLAND_WINDOW_CLOSE_REQUESTED = 1u << 1,
  LATTICE_WAYLAND_WINDOW_KEYBOARD_FOCUSED = 1u << 2,
  LATTICE_WAYLAND_WINDOW_POINTER_ENTERED = 1u << 3,
};

LATTICE_WAYLAND_API uint32_t lattice_wayland_abi_version(void);

/* The display owns its connection, event queue, outputs, and windows. All API
 * calls for a display must be made from the thread that created it. Dispatch
 * receives protocol events into the queue; applications retrieve them with
 * next_event() so rendering never runs inside a Wayland protocol callback. */
LATTICE_WAYLAND_API int lattice_wayland_display_create(
    const lattice_wayland_display_options_v1 *options,
    lattice_wayland_display **display, char *error_buffer,
    size_t error_buffer_size);
LATTICE_WAYLAND_API void lattice_wayland_display_destroy(
    lattice_wayland_display *display);
/* Borrowed connection descriptor for external event-loop polling. Do not read
 * from or close it. Call dispatch() after it becomes readable. */
LATTICE_WAYLAND_API int lattice_wayland_display_file_descriptor(
    lattice_wayland_display *display);
/* timeout -1 waits indefinitely; zero polls without waiting. Nonzero means the
 * dispatch succeeded, including when it timed out without receiving events. */
LATTICE_WAYLAND_API int lattice_wayland_display_dispatch(
    lattice_wayland_display *display, int timeout_milliseconds,
    char *error_buffer, size_t error_buffer_size);
/* Returns one when an event was copied, zero when the queue is empty or the
 * arguments are invalid. Event coordinates are logical surface units. Key and
 * button codes are Linux evdev codes; keysyms use XKB values. Repeat-info
 * events store rate/delay in width/height. */
LATTICE_WAYLAND_API int lattice_wayland_display_next_event(
    lattice_wayland_display *display, lattice_wayland_event_v1 *event);
LATTICE_WAYLAND_API size_t lattice_wayland_display_output_count(
    const lattice_wayland_display *display);
LATTICE_WAYLAND_API int lattice_wayland_display_get_output(
    const lattice_wayland_display *display, size_t index,
    lattice_wayland_output_v1 *output);

LATTICE_WAYLAND_API int lattice_wayland_window_create(
    lattice_wayland_display *display,
    const lattice_wayland_window_options_v1 *options,
    lattice_wayland_window **window, char *error_buffer,
    size_t error_buffer_size);
/* Creates a layer-shell surface using the same opaque lifecycle handle as a
 * toplevel window. Requires zwlr_layer_shell_v1 from the compositor. */
LATTICE_WAYLAND_API int lattice_wayland_layer_surface_create_v1(
    lattice_wayland_display *display,
    const lattice_wayland_layer_surface_options_v1 *options,
    lattice_wayland_window **surface, char *error_buffer,
    size_t error_buffer_size);
LATTICE_WAYLAND_API void lattice_wayland_window_destroy(
    lattice_wayland_window *window);
LATTICE_WAYLAND_API int lattice_wayland_window_get_state(
    const lattice_wayland_window *window,
    lattice_wayland_window_state_v1 *state);
LATTICE_WAYLAND_API uint64_t lattice_wayland_window_id(
    const lattice_wayland_window *window);
LATTICE_WAYLAND_API int lattice_wayland_window_set_title(
    lattice_wayland_window *window, const char *title);
LATTICE_WAYLAND_API int lattice_wayland_window_set_minimum_size(
    lattice_wayland_window *window, uint32_t width, uint32_t height);
/* Request one compositor paced frame. The matching
 * WINDOW_FRAME_READY event is queued by display dispatch, never delivered
 * from inside the Wayland callback. Only one request may be outstanding. */
LATTICE_WAYLAND_API int lattice_wayland_window_request_frame(
    lattice_wayland_window *window);

/* Borrowed integration handles for graphics backends such as Vulkan. They are
 * valid only while their owning display/window is alive and must not be
 * destroyed or used from another thread. Destroy graphics surfaces and stop
 * rendering before destroying their window. The ABI deliberately exposes
 * void* instead of protocol headers. */
LATTICE_WAYLAND_API void *lattice_wayland_display_native_handle(
    lattice_wayland_display *display);
LATTICE_WAYLAND_API void *lattice_wayland_window_native_surface(
    lattice_wayland_window *window);

#ifdef __cplusplus
}
#endif

#endif
