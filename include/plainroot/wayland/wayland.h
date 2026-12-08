/**
 * @file
 * @brief Compositor connection dispatch, output snapshots, surfaces, keyboard, pointer, and gesture input.
 *
 * Create one connection for its outputs, input seats, and surfaces. Inspect
 * capabilities before using optional protocols. Combine its descriptor with
 * the application's event loop and follow the prepare-read and cancellation
 * contract.
 */

#ifndef PLAINROOT_WAYLAND_WAYLAND_H
#define PLAINROOT_WAYLAND_WAYLAND_H

#include <stddef.h>
#include <stdint.h>

#if defined _WIN32 || defined __CYGWIN__
#  ifdef PLAINROOT_WAYLAND_BUILD
#    define PLAINROOT_WAYLAND_API __declspec(dllexport)
#  else
#    define PLAINROOT_WAYLAND_API __declspec(dllimport)
#  endif
#elif defined __GNUC__
#  define PLAINROOT_WAYLAND_API __attribute__((visibility("default")))
#else
#  define PLAINROOT_WAYLAND_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define PLAINROOT_WAYLAND_ABI_VERSION 1u

typedef struct plainroot_wayland_display plainroot_wayland_display;
typedef struct plainroot_wayland_window plainroot_wayland_window;

enum plainroot_wayland_layer_v1 {
  PLAINROOT_WAYLAND_LAYER_BACKGROUND = 0,
  PLAINROOT_WAYLAND_LAYER_BOTTOM = 1,
  PLAINROOT_WAYLAND_LAYER_TOP = 2,
  PLAINROOT_WAYLAND_LAYER_OVERLAY = 3,
};

enum plainroot_wayland_layer_anchor_v1 {
  PLAINROOT_WAYLAND_LAYER_ANCHOR_TOP = 1u << 0,
  PLAINROOT_WAYLAND_LAYER_ANCHOR_BOTTOM = 1u << 1,
  PLAINROOT_WAYLAND_LAYER_ANCHOR_LEFT = 1u << 2,
  PLAINROOT_WAYLAND_LAYER_ANCHOR_RIGHT = 1u << 3,
};

enum plainroot_wayland_layer_keyboard_interactivity_v1 {
  PLAINROOT_WAYLAND_LAYER_KEYBOARD_NONE = 0,
  PLAINROOT_WAYLAND_LAYER_KEYBOARD_EXCLUSIVE = 1,
  PLAINROOT_WAYLAND_LAYER_KEYBOARD_ON_DEMAND = 2,
};

typedef struct plainroot_wayland_display_options_v1 {
  uint32_t struct_size;
  /** Null uses the display selected by WAYLAND_DISPLAY and XDG_RUNTIME_DIR. */
  const char *display_name;
  /** Optional. Nonzero enables compositor fractional scaling for surfaces on
   * this connection. Size attached buffers with get_buffer_size_v1, and
   * leave the surface's buffer scale and viewport under library control. */
  uint32_t enable_fractional_scale;
} plainroot_wayland_display_options_v1;

typedef struct plainroot_wayland_window_options_v1 {
  uint32_t struct_size;
  const char *title;
  const char *app_id;
  uint32_t initial_width;
  uint32_t initial_height;
  uint32_t minimum_width;
  uint32_t minimum_height;
  /** Optional logical-unit limits; zero means unbounded. Older callers may
   * omit both fields by passing the original structure size. */
  uint32_t maximum_width;
  uint32_t maximum_height;
  /** Optional raw xdg-foreign v2 handle of a parent toplevel. If present and
   * the compositor supports xdg-foreign v2, this window is parented to it.
   * Older callers may omit this appended field. */
  const char *parent_window_handle;
  /** Optional modal hint for a parented dialog. When both modal and a parent
   * handle are supplied, creation fails if the parent cannot be imported or
   * xdg-dialog-v1 is unavailable. The protocol still leaves parent input
   * filtering to compositor policy. */
  uint32_t modal;
} plainroot_wayland_window_options_v1;

/** Layer surfaces are optional compositor capabilities. A zero width or
 * height asks the compositor to size that dimension from opposing anchors.
 * output_id zero lets the compositor choose an output. */
typedef struct plainroot_wayland_layer_surface_options_v1 {
  uint32_t struct_size;
  uint64_t output_id;
  const char *namespace_name;
  uint32_t layer;
  uint32_t anchors;
  uint32_t width;
  uint32_t height;
  int32_t exclusive_zone;
  uint32_t keyboard_interactivity;
  /** Optional logical-unit margins ordered top, right, bottom, left. Older
   * v1 callers may omit this appended field. */
  int32_t margins[4];
} plainroot_wayland_layer_surface_options_v1;

typedef struct plainroot_wayland_output_v1 {
  uint32_t struct_size;
  uint64_t output_id;
  /** Position is in compositor surface coordinates; modes are physical px. */
  int32_t x;
  int32_t y;
  uint32_t width_pixels;
  uint32_t height_pixels;
  uint32_t width_logical;
  uint32_t height_logical;
  /** wl_output integer scale and transform values. */
  uint32_t scale;
  int32_t refresh_millihertz;
  int32_t transform;
  char name[128];
  char description[256];
  char make[128];
  char model[128];
} plainroot_wayland_output_v1;

/** Additional descriptors that an embedding event loop needs to wait on while
 * the Wayland connection is prepared for reading. */
typedef struct plainroot_wayland_poll_fd_v1 {
  uint32_t struct_size;
  int32_t fd;
  uint32_t events;
  uint32_t revents;
} plainroot_wayland_poll_fd_v1;

enum plainroot_wayland_poll_flags_v1 {
  PLAINROOT_WAYLAND_POLL_READABLE = 1u << 0,
  PLAINROOT_WAYLAND_POLL_WRITABLE = 1u << 1,
  PLAINROOT_WAYLAND_POLL_PRIORITY = 1u << 2,
  PLAINROOT_WAYLAND_POLL_ERROR = 1u << 3,
  PLAINROOT_WAYLAND_POLL_HANGUP = 1u << 4,
  PLAINROOT_WAYLAND_POLL_INVALID = 1u << 5,
};

enum plainroot_wayland_output_transform_v1 {
  PLAINROOT_WAYLAND_OUTPUT_TRANSFORM_NORMAL = 0,
  PLAINROOT_WAYLAND_OUTPUT_TRANSFORM_90 = 1,
  PLAINROOT_WAYLAND_OUTPUT_TRANSFORM_180 = 2,
  PLAINROOT_WAYLAND_OUTPUT_TRANSFORM_270 = 3,
  PLAINROOT_WAYLAND_OUTPUT_TRANSFORM_FLIPPED = 4,
  PLAINROOT_WAYLAND_OUTPUT_TRANSFORM_FLIPPED_90 = 5,
  PLAINROOT_WAYLAND_OUTPUT_TRANSFORM_FLIPPED_180 = 6,
  PLAINROOT_WAYLAND_OUTPUT_TRANSFORM_FLIPPED_270 = 7,
};

enum plainroot_wayland_event_type_v1 {
  PLAINROOT_WAYLAND_EVENT_OUTPUT_ADDED = 1,
  PLAINROOT_WAYLAND_EVENT_OUTPUT_CHANGED = 2,
  PLAINROOT_WAYLAND_EVENT_OUTPUT_REMOVED = 3,
  PLAINROOT_WAYLAND_EVENT_WINDOW_CONFIGURED = 4,
  /** Also queued when an imported transient parent is destroyed or invalidated. */
  PLAINROOT_WAYLAND_EVENT_WINDOW_CLOSE_REQUESTED = 5,
  PLAINROOT_WAYLAND_EVENT_WINDOW_OUTPUT_ENTER = 6,
  PLAINROOT_WAYLAND_EVENT_WINDOW_OUTPUT_LEAVE = 7,
  PLAINROOT_WAYLAND_EVENT_WINDOW_SCALE_CHANGED = 8,
  PLAINROOT_WAYLAND_EVENT_KEYBOARD_FOCUS_IN = 9,
  PLAINROOT_WAYLAND_EVENT_KEYBOARD_FOCUS_OUT = 10,
  PLAINROOT_WAYLAND_EVENT_KEY = 11,
  PLAINROOT_WAYLAND_EVENT_POINTER_ENTER = 12,
  PLAINROOT_WAYLAND_EVENT_POINTER_LEAVE = 13,
  PLAINROOT_WAYLAND_EVENT_POINTER_MOTION = 14,
  PLAINROOT_WAYLAND_EVENT_POINTER_BUTTON = 15,
  PLAINROOT_WAYLAND_EVENT_POINTER_AXIS = 16,
  PLAINROOT_WAYLAND_EVENT_KEYBOARD_REPEAT_INFO = 17,
  PLAINROOT_WAYLAND_EVENT_WINDOW_FRAME_READY = 18,
  PLAINROOT_WAYLAND_EVENT_TEXT_INPUT_ENTER = 19,
  PLAINROOT_WAYLAND_EVENT_TEXT_INPUT_LEAVE = 20,
  PLAINROOT_WAYLAND_EVENT_TEXT_INPUT_DONE = 21,
  PLAINROOT_WAYLAND_EVENT_POINTER_SWIPE = 22,
  PLAINROOT_WAYLAND_EVENT_POINTER_PINCH = 23,
};

enum plainroot_wayland_event_flags_v1 {
  PLAINROOT_WAYLAND_EVENT_FLAG_PRESSED = 1u << 0,
  PLAINROOT_WAYLAND_EVENT_FLAG_RELEASED = 1u << 1,
  PLAINROOT_WAYLAND_EVENT_FLAG_HORIZONTAL = 1u << 2,
  PLAINROOT_WAYLAND_EVENT_FLAG_VERTICAL = 1u << 3,
  /** The active XKB keymap permits this key to repeat. */
  PLAINROOT_WAYLAND_EVENT_FLAG_REPEATABLE = 1u << 4,
  /** A compositor-generated repetition of an already-held key, also PRESSED. */
  PLAINROOT_WAYLAND_EVENT_FLAG_REPEATED = 1u << 5,
};

enum plainroot_wayland_gesture_phase_v1 {
  PLAINROOT_WAYLAND_GESTURE_BEGIN = 1,
  PLAINROOT_WAYLAND_GESTURE_UPDATE = 2,
  PLAINROOT_WAYLAND_GESTURE_END = 3,
  PLAINROOT_WAYLAND_GESTURE_CANCEL = 4,
};

enum plainroot_wayland_modifier_v1 {
  PLAINROOT_WAYLAND_MODIFIER_SHIFT = 1u << 0,
  PLAINROOT_WAYLAND_MODIFIER_CONTROL = 1u << 1,
  PLAINROOT_WAYLAND_MODIFIER_ALT = 1u << 2,
  PLAINROOT_WAYLAND_MODIFIER_SUPER = 1u << 3,
  PLAINROOT_WAYLAND_MODIFIER_CAPS_LOCK = 1u << 4,
  PLAINROOT_WAYLAND_MODIFIER_NUM_LOCK = 1u << 5,
};

typedef struct plainroot_wayland_event_v1 {
  uint32_t struct_size;
  uint32_t type;
  /** Type-specific event flags, e.g. pressed/released or scroll axis. */
  uint32_t flags;
  uint32_t time_milliseconds;
  uint64_t window_id;
  uint64_t output_id;
  /** Linux evdev key/button code. For keys, keysym is an XKB keysym. */
  uint32_t code;
  uint32_t keysym;
  uint32_t modifiers;
  /** Configure dimensions and keyboard repeat rate/delay use these fields. */
  int32_t width;
  int32_t height;
  /** Configure scale; pointer position and axis values are logical units. */
  float scale;
  float x;
  float y;
  float delta_x;
  float delta_y;
  /** Keyboard and pointer press serial, also carried by its matching release.
   * Zero when the event cannot authorize a popup grab. */
  uint32_t input_serial;
  /** POINTER_SWIPE and POINTER_PINCH append these fields. delta_x/y give
   * surface-local translation since the previous update. Pinch scale is
   * relative to begin (1 initially) and rotation is clockwise degrees since
   * the previous update. End/cancel preserve the last scale and finger count
   * and carry zero translation and rotation. */
  uint32_t gesture_phase, gesture_fingers;
  float gesture_rotation_degrees;
} plainroot_wayland_event_v1;

enum plainroot_wayland_presentation_outcome_v1 {
  PLAINROOT_WAYLAND_PRESENTATION_PRESENTED = 1,
  PLAINROOT_WAYLAND_PRESENTATION_DISCARDED = 2,
};

/** Actual compositor presentation feedback for one surface commit. The clock
 * identifier is a POSIX clockid_t value when available; timestamps are in
 * that clock domain. A discarded frame has outcome DISCARDED and zero timing
 * fields. */
typedef struct plainroot_wayland_presentation_feedback_v1 {
  uint32_t struct_size;
  uint32_t outcome;
  uint64_t window_id;
  uint64_t frame_sequence;
  uint32_t clock_id;
  uint32_t seconds_high;
  uint32_t seconds_low;
  uint32_t nanoseconds;
  uint32_t refresh_nanoseconds;
  uint32_t sequence_high;
  uint32_t sequence_low;
  uint32_t flags;
} plainroot_wayland_presentation_feedback_v1;

typedef struct plainroot_wayland_window_state_v1 {
  uint32_t struct_size;
  uint32_t flags;
  uint64_t window_id;
  uint64_t generation;
  uint32_t width;
  uint32_t height;
  float scale;
} plainroot_wayland_window_state_v1;

enum plainroot_wayland_window_state_flags_v1 {
  PLAINROOT_WAYLAND_WINDOW_CONFIGURED = 1u << 0,
  PLAINROOT_WAYLAND_WINDOW_CLOSE_REQUESTED = 1u << 1,
  PLAINROOT_WAYLAND_WINDOW_KEYBOARD_FOCUSED = 1u << 2,
  PLAINROOT_WAYLAND_WINDOW_POINTER_ENTERED = 1u << 3,
  /** xdg-shell v6+ compositor hint that the toplevel is not being repainted.
   * Published with surface configure. Older compositors leave this bit clear. */
  PLAINROOT_WAYLAND_WINDOW_SUSPENDED = 1u << 4,
};

PLAINROOT_WAYLAND_API uint32_t plainroot_wayland_abi_version(void);

/** The display owns its connection, event queue, outputs, and windows. All API
 * calls for a display must be made from the thread that created it. Dispatch
 * receives protocol events into the queue; applications retrieve them with
 * next_event() so rendering never runs inside a Wayland protocol callback. */
PLAINROOT_WAYLAND_API int plainroot_wayland_display_create(
    const plainroot_wayland_display_options_v1 *options,
    plainroot_wayland_display **display, char *error_buffer,
    size_t error_buffer_size);
PLAINROOT_WAYLAND_API void plainroot_wayland_display_destroy(
    plainroot_wayland_display *display);
/** Borrowed connection descriptor for external event-loop polling. Do not read
 * from or close it. Call dispatch() after it becomes readable. */
PLAINROOT_WAYLAND_API int plainroot_wayland_display_file_descriptor(
    plainroot_wayland_display *display);
/** timeout -1 waits indefinitely; zero polls without waiting. Nonzero means the
 * dispatch succeeded, including when it timed out without receiving events. */
PLAINROOT_WAYLAND_API int plainroot_wayland_display_dispatch(
    plainroot_wayland_display *display, int timeout_milliseconds,
    char *error_buffer, size_t error_buffer_size);
/** Waits for Wayland events or any additional descriptor, while preserving
 * libwayland's prepare-read/read/cancel protocol. Additional descriptors are
 * borrowed and their revents fields are cleared then filled on return. A
 * timeout is successful and returns zeroed revents. */
PLAINROOT_WAYLAND_API int plainroot_wayland_display_dispatch_with_fds_v1(
    plainroot_wayland_display *display,
    plainroot_wayland_poll_fd_v1 *additional_fds,
    size_t additional_fd_count, int timeout_milliseconds,
    char *error_buffer, size_t error_buffer_size);
/** Nonzero when the current seat can receive compositor swipe and pinch
 * events. The result can change as seat capabilities and globals change. */
PLAINROOT_WAYLAND_API int plainroot_wayland_display_has_pointer_gestures_v1(
    const plainroot_wayland_display *display);

/** Resolve an evdev key for a client-scheduled repeat using current XKB state.
 * Returns zero when the window no longer has keyboard focus or the key no
 * longer repeats in the current keymap. The caller tracks held key releases. */
PLAINROOT_WAYLAND_API int plainroot_wayland_window_resolve_key_repeat_v1(
    const plainroot_wayland_window *window, uint32_t code,
    uint32_t *keysym, uint32_t *modifiers);

/** A nonzero field_id identifies a focused editable control. Surrounding text
 * is optional, at most 4000 UTF-8 bytes, with cursor and anchor byte offsets.
 * Supply a null state to disable input. Coordinates are surface-local. */
typedef struct plainroot_wayland_text_input_state_v1 {
  uint32_t struct_size;
  uint64_t field_id;
  const char *surrounding;
  int32_t cursor, anchor;
  int32_t x, y, width, height;
  uint8_t password, multiline, input_method_change;
} plainroot_wayland_text_input_state_v1;
typedef struct plainroot_wayland_text_edit_v1 {
  uint32_t struct_size;
  uint64_t field_id;
  const char *preedit, *commit;
  int32_t cursor_begin, cursor_end;
  uint32_t delete_before, delete_after;
} plainroot_wayland_text_edit_v1;
PLAINROOT_WAYLAND_API int plainroot_wayland_window_set_text_input_v1(
    plainroot_wayland_window *window, const plainroot_wayland_text_input_state_v1 *state);
/** Returns the batch for the most recently dequeued TEXT_INPUT_DONE. Strings
 * are borrowed until the next successful next_event call. */
PLAINROOT_WAYLAND_API int plainroot_wayland_display_get_text_edit_v1(
    const plainroot_wayland_display *display, plainroot_wayland_text_edit_v1 *edit);

/** Returns one when an event was copied, zero when the queue is empty or the
 * arguments are invalid. Event coordinates are logical surface units. Key and
 * button codes are Linux evdev codes; keysyms use XKB values. Repeat-info
 * events store rate/delay in width/height. */
PLAINROOT_WAYLAND_API int plainroot_wayland_display_next_event(
    plainroot_wayland_display *display, plainroot_wayland_event_v1 *event);
/** Presentation feedback is optional. The query becomes true after the
 * compositor advertises wp_presentation and supplies its clock identifier.
 * next_presentation_feedback returns one queued presented/discarded result,
 * or zero when none is queued. */
PLAINROOT_WAYLAND_API int
plainroot_wayland_display_has_presentation_feedback_v1(
    const plainroot_wayland_display *display);
PLAINROOT_WAYLAND_API int
plainroot_wayland_display_next_presentation_feedback_v1(
    plainroot_wayland_display *display,
    plainroot_wayland_presentation_feedback_v1 *feedback);
PLAINROOT_WAYLAND_API size_t plainroot_wayland_display_output_count(
    const plainroot_wayland_display *display);
PLAINROOT_WAYLAND_API int plainroot_wayland_display_get_output(
    const plainroot_wayland_display *display, size_t index,
    plainroot_wayland_output_v1 *output);

/** Clipboard text uses the Wayland data-device text MIME types. Get returns a
 * borrowed NUL-terminated UTF-8 buffer, valid until the next clipboard read or
 * display destruction. It may wait up to timeout_milliseconds for the owner
 * to provide the requested data; timeout must be greater than zero. An empty
 * clipboard or a selection without a supported text MIME type succeeds with
 * an empty string. */
PLAINROOT_WAYLAND_API int plainroot_wayland_display_get_clipboard_text_v1(
    plainroot_wayland_display *display, uint32_t timeout_milliseconds,
    const char **utf8, size_t *utf8_length, char *error_buffer,
    size_t error_buffer_size);
/** Set uses the most recent keyboard or pointer input serial. Call from the
 * display's owner thread while handling a user input event. */
PLAINROOT_WAYLAND_API int plainroot_wayland_display_set_clipboard_text_v1(
    plainroot_wayland_display *display, const char *utf8, size_t utf8_length,
    char *error_buffer, size_t error_buffer_size);
/** Transfer text/uri-list bytes, using the same ownership and timeout
 * rules as the text calls. Reads require an actual URI-list offer; an absent
 * URI-list offer succeeds with an empty result. URI-list sources also offer
 * their bytes as plain text for interoperability. */
PLAINROOT_WAYLAND_API int plainroot_wayland_display_get_clipboard_uri_list_v1(
    plainroot_wayland_display *display, uint32_t timeout_milliseconds,
    const char **utf8, size_t *utf8_length, char *error_buffer,
    size_t error_buffer_size);
PLAINROOT_WAYLAND_API int plainroot_wayland_display_set_clipboard_uri_list_v1(
    plainroot_wayland_display *display, const char *utf8, size_t utf8_length,
    char *error_buffer, size_t error_buffer_size);
/** Set text from a completed regular file without loading it into memory. The
 * Wayland client duplicates input_fd; callers retain ownership and must keep
 * the file contents unchanged while this source owns the selection. Call from
 * the display's owner thread after user input. Transfers run on a worker. */
PLAINROOT_WAYLAND_API int plainroot_wayland_display_set_clipboard_file_v1(
    plainroot_wayland_display *display, int input_fd, uint64_t byte_length,
    char *error_buffer, size_t error_buffer_size);

PLAINROOT_WAYLAND_API int plainroot_wayland_window_create(
    plainroot_wayland_display *display,
    const plainroot_wayland_window_options_v1 *options,
    plainroot_wayland_window **window, char *error_buffer,
    size_t error_buffer_size);
/** Create a local xdg-shell toplevel and set its parent before its first
 * surface commit. Supply a live toplevel and leave parent_window_handle
 * empty. A modal request adds xdg-dialog's hint when available. The caller
 * owns the child lifetime and enforces input modality. */
PLAINROOT_WAYLAND_API int plainroot_wayland_window_create_transient_v1(
    plainroot_wayland_window *parent,
    const plainroot_wayland_window_options_v1 *options,
    plainroot_wayland_window **result, char *error_buffer, size_t error_buffer_size);

/** Creates a layer-shell surface using the same opaque lifecycle handle as a
 * toplevel window. Requires zwlr_layer_shell_v1 from the compositor. */
PLAINROOT_WAYLAND_API int plainroot_wayland_layer_surface_create_v1(
    plainroot_wayland_display *display,
    const plainroot_wayland_layer_surface_options_v1 *options,
    plainroot_wayland_window **surface, char *error_buffer,
    size_t error_buffer_size);
/** One anchored xdg popup may be open per display. The anchor is a logical
 * rectangle within the mapped parent layer surface. align_right aligns the
 * popup's right edge to the anchor's right edge instead of aligning left
 * edges. The compositor may flip, slide, or resize the popup to fit.
 * A nonzero input_serial requests a grab and must come from an input event
 * delivered to the parent. Zero creates an ungrabbed popup. */
typedef struct plainroot_wayland_layer_popup_options_v1 {
  uint32_t struct_size;
  int32_t anchor_x;
  int32_t anchor_y;
  uint32_t anchor_width;
  uint32_t anchor_height;
  uint32_t width;
  uint32_t height;
  uint32_t align_right;
  uint32_t input_serial;
} plainroot_wayland_layer_popup_options_v1;

PLAINROOT_WAYLAND_API int plainroot_wayland_layer_popup_create_v1(
    plainroot_wayland_window *parent,
    const plainroot_wayland_layer_popup_options_v1 *options,
    plainroot_wayland_window **result, char *error_buffer,
    size_t error_buffer_size);
/** Reposition a mapped popup. Returns zero if the compositor lacks popup
 * reposition support or if the parent or anchor is no longer valid. */
PLAINROOT_WAYLAND_API int plainroot_wayland_layer_popup_reposition_v1(
    plainroot_wayland_window *window,
    const plainroot_wayland_layer_popup_options_v1 *options);
/** Update the logical size and top/right/bottom/left margins of a mapped layer
 * surface in place. Dimensions must be positive. The compositor reports the
 * accepted size with WINDOW_CONFIGURED. */
PLAINROOT_WAYLAND_API int plainroot_wayland_layer_surface_set_bounds_v1(
    plainroot_wayland_window *window, uint32_t width, uint32_t height,
    const int32_t margins[4]);
/** Commit a keyboard-interactivity change on a mapped layer surface. This
 * requests a compositor policy change. Keyboard focus events remain the
 * source of truth for actual focus. Call on the display owner thread. */
PLAINROOT_WAYLAND_API int
plainroot_wayland_layer_surface_set_keyboard_interactivity_v1(
    plainroot_wayland_window *window, uint32_t interactivity);
PLAINROOT_WAYLAND_API void plainroot_wayland_window_destroy(
    plainroot_wayland_window *window);
PLAINROOT_WAYLAND_API int plainroot_wayland_window_get_state(
    const plainroot_wayland_window *window,
    plainroot_wayland_window_state_v1 *state);
/** Returns the configured physical buffer extent on the display owner thread.
 * State and input coordinates remain logical. Half pixels round up. */
PLAINROOT_WAYLAND_API int plainroot_wayland_window_get_buffer_size_v1(
    const plainroot_wayland_window *window, uint32_t *width, uint32_t *height);
PLAINROOT_WAYLAND_API uint64_t plainroot_wayland_window_id(
    const plainroot_wayland_window *window);
PLAINROOT_WAYLAND_API int plainroot_wayland_window_set_title(
    plainroot_wayland_window *window, const char *title);
PLAINROOT_WAYLAND_API int plainroot_wayland_window_set_minimum_size(
    plainroot_wayland_window *window, uint32_t width, uint32_t height);
/** Copies the optional xdg-foreign v2 handle for this xdg toplevel. Returns
 * one when the handle is ready and copied, or zero when the compositor does
 * not support xdg-foreign, the handle is not ready yet, or the buffer is too
 * small. handle_length receives the required length excluding NUL when known.
 * The handle is intended for parented desktop-portal requests as
 * "wayland:<handle>". */
PLAINROOT_WAYLAND_API int plainroot_wayland_window_get_exported_handle_v1(
    const plainroot_wayland_window *window, char *handle_buffer,
    size_t handle_buffer_size, size_t *handle_length);
/** Request one compositor paced frame. The matching
 * WINDOW_FRAME_READY event is queued by display dispatch, never delivered
 * from inside the Wayland callback. Only one request may be outstanding. */
PLAINROOT_WAYLAND_API int plainroot_wayland_window_request_frame(
    plainroot_wayland_window *window);
/** Request presentation feedback for the next surface commit without
 * requesting another wl_surface.frame callback. This lets interactive clients
 * submit a changed frame while an earlier pacing callback is still pending.
 * If a prior feedback request has not yet been associated with a committed
 * frame, the request is reused and its sequence is returned. After the
 * renderer accepts a commit, call mark_frame_committed_v1 to allow a distinct
 * request for the following commit. Returns one when feedback is queued or
 * reused, and zero when the window, thread, or optional capability is
 * unavailable. */
PLAINROOT_WAYLAND_API int
plainroot_wayland_window_request_presentation_feedback_v1(
    plainroot_wayland_window *window, uint64_t *frame_sequence);
/** Confirm that the renderer submitted the surface commit associated with a
 * requested sequence. This releases the single pending-feedback slot so the
 * next frame can request independent feedback. A sequence without feedback
 * (for example when the optional protocol is unavailable) is accepted as a
 * no-op. */
PLAINROOT_WAYLAND_API int
plainroot_wayland_window_mark_frame_committed_v1(
    plainroot_wayland_window *window, uint64_t frame_sequence);
/** Returns the sequence assigned to the most recent successful presentation
 * feedback or frame request, or zero before the first request. Use it to
 * correlate later presentation feedback with work submitted after a known
 * point. */
PLAINROOT_WAYLAND_API uint64_t
plainroot_wayland_window_last_frame_sequence_v1(
    const plainroot_wayland_window *window);

/** Borrowed integration handles for graphics backends such as Vulkan. They are
 * valid only while their owning display/window is alive and must not be
 * destroyed or used from another thread. Destroy graphics surfaces and stop
 * rendering before destroying their window. The ABI deliberately exposes
 * void* instead of protocol headers. */
PLAINROOT_WAYLAND_API void *plainroot_wayland_display_native_handle(
    plainroot_wayland_display *display);
PLAINROOT_WAYLAND_API void *plainroot_wayland_window_native_surface(
    plainroot_wayland_window *window);

typedef void (*plainroot_wayland_activation_token_fn)(void *user_data, const char *token);

/** Submit a launcher-supplied xdg-activation token for this window. */
PLAINROOT_WAYLAND_API int plainroot_wayland_window_activate_v1(
    plainroot_wayland_window *window, const char *token);

/** Uses the client serial from the window's most recently delivered input.
 * Returns zero when no request was made. The token is borrowed for the
 * duration of the callback. Cancelling a pending ID suppresses the callback.
 * Request and cancel on the display owner thread. */
PLAINROOT_WAYLAND_API uint64_t plainroot_wayland_window_request_activation_token_v1(
    plainroot_wayland_window *window, uint32_t input_serial,
    plainroot_wayland_activation_token_fn callback, void *user_data);
PLAINROOT_WAYLAND_API void plainroot_wayland_display_cancel_activation_token_v1(
    plainroot_wayland_display *display, uint64_t request_id);

#ifdef __cplusplus
}
#endif

#endif
