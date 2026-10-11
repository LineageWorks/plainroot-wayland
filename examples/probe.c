#include <plainroot/wayland/wayland.h>

#include <inttypes.h>
#include <stdio.h>

static void print_event(const plainroot_wayland_event_v1 *event) {
  switch (event->type) {
    case PLAINROOT_WAYLAND_EVENT_OUTPUT_ADDED:
      printf("output added: id=%" PRIu64 "\n", event->output_id);
      break;
    case PLAINROOT_WAYLAND_EVENT_OUTPUT_CHANGED:
      printf("output changed: id=%" PRIu64 "\n", event->output_id);
      break;
    case PLAINROOT_WAYLAND_EVENT_OUTPUT_REMOVED:
      printf("output removed: id=%" PRIu64 "\n", event->output_id);
      break;
    case PLAINROOT_WAYLAND_EVENT_WINDOW_CONFIGURED:
      printf("window configured: id=%" PRIu64 " %dx%d scale=%.2f\n",
             event->window_id, event->width, event->height, event->scale);
      break;
    case PLAINROOT_WAYLAND_EVENT_WINDOW_CLOSE_REQUESTED:
      printf("window close requested: id=%" PRIu64 "\n", event->window_id);
      break;
    case PLAINROOT_WAYLAND_EVENT_KEYBOARD_FOCUS_IN:
      printf("keyboard focus entered window=%" PRIu64 "\n", event->window_id);
      break;
    case PLAINROOT_WAYLAND_EVENT_KEYBOARD_FOCUS_OUT:
      printf("keyboard focus left window=%" PRIu64 "\n", event->window_id);
      break;
    case PLAINROOT_WAYLAND_EVENT_KEY:
      printf("key: code=%u keysym=%u modifiers=0x%x flags=0x%x\n",
             event->code, event->keysym, event->modifiers, event->flags);
      break;
    case PLAINROOT_WAYLAND_EVENT_POINTER_MOTION:
      printf("pointer: %.1f, %.1f\n", event->x, event->y);
      break;
    case PLAINROOT_WAYLAND_EVENT_POINTER_BUTTON:
      printf("pointer button: code=%u flags=0x%x at %.1f, %.1f\n",
             event->code, event->flags, event->x, event->y);
      break;
    case PLAINROOT_WAYLAND_EVENT_POINTER_AXIS:
      printf("pointer axis: %.1f, %.1f\n", event->delta_x, event->delta_y);
      break;
    default:
      break;
  }
}

int main(void) {
  char error[256] = {0};
  plainroot_wayland_display *display = NULL;
  plainroot_wayland_display_options_v1 display_options = {
      .struct_size = sizeof(display_options),
      .display_name = NULL,
  };
  if (!plainroot_wayland_display_create(&display_options, &display, error,
                                      sizeof(error))) {
    fprintf(stderr, "plainroot-wayland-probe: %s\n", error);
    return 1;
  }

  const size_t output_count = plainroot_wayland_display_output_count(display);
  for (size_t index = 0; index < output_count; ++index) {
    plainroot_wayland_output_v1 output = {
        .struct_size = sizeof(output),
    };
    if (!plainroot_wayland_display_get_output(display, index, &output)) continue;
    printf("output: id=%" PRIu64 " name=%s mode=%ux%u scale=%u at %d,%d\n",
           output.output_id, output.name, output.width_pixels,
           output.height_pixels, output.scale, output.x, output.y);
  }

  plainroot_wayland_window_options_v1 window_options = {
      .struct_size = sizeof(window_options),
      .title = "PlainrootDE Wayland Probe",
      .app_id = "org.plainroot.wayland-probe",
      .initial_width = 640,
      .initial_height = 420,
      .minimum_width = 320,
      .minimum_height = 240,
  };
  plainroot_wayland_window *window = NULL;
  if (!plainroot_wayland_window_create(display, &window_options, &window, error,
                                     sizeof(error))) {
    fprintf(stderr, "plainroot-wayland-probe: %s\n", error);
    plainroot_wayland_display_destroy(display);
    return 1;
  }

  puts("Connected. Waiting for the compositor to configure the toplevel.");
  int configured = 0;
  while (!configured) {
    if (!plainroot_wayland_display_dispatch(display, -1, error,
                                          sizeof(error))) {
      fprintf(stderr, "plainroot-wayland-probe: %s\n", error);
      break;
    }
    plainroot_wayland_event_v1 event = {
        .struct_size = sizeof(event),
    };
    while (plainroot_wayland_display_next_event(display, &event)) {
      print_event(&event);
      if (event.type == PLAINROOT_WAYLAND_EVENT_WINDOW_CONFIGURED)
        configured = 1;
    }
  }

  plainroot_wayland_window_destroy(window);
  plainroot_wayland_display_destroy(display);
  return 0;
}
