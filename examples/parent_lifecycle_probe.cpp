#include <plainroot/wayland/wayland.h>
#include <wayland-client.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

namespace {

using Clock = std::chrono::steady_clock;
constexpr auto kDeadline = std::chrono::seconds(5);

struct ShmDiscovery {
  uint32_t shm_name = 0;
};

struct ShmClient {
  wl_display *display = nullptr;
  wl_registry *registry = nullptr;
  wl_shm *shm = nullptr;
  wl_buffer *buffer = nullptr;

  void release() {
    if (buffer != nullptr) wl_buffer_destroy(buffer);
    if (shm != nullptr) wl_shm_destroy(shm);
    if (registry != nullptr) wl_registry_destroy(registry);
    buffer = nullptr;
    shm = nullptr;
    registry = nullptr;
    display = nullptr;
  }

  bool initialize(plainroot_wayland_display *wayland_display) {
    display = static_cast<wl_display *>(
        plainroot_wayland_display_native_handle(wayland_display));
    if (display == nullptr) return false;
    registry = wl_display_get_registry(display);
    if (registry == nullptr) return false;

    static const wl_registry_listener listener = {
        [](void *data, wl_registry *, uint32_t name, const char *interface,
           uint32_t) {
          auto *discovery = static_cast<ShmDiscovery *>(data);
          if (std::strcmp(interface, wl_shm_interface.name) == 0)
            discovery->shm_name = name;
        },
        [](void *, wl_registry *, uint32_t) {},
    };
    ShmDiscovery discovery;
    if (wl_registry_add_listener(registry, &listener, &discovery) != 0 ||
        wl_display_roundtrip(display) < 0 ||
        discovery.shm_name == 0)
      return false;
    shm = static_cast<wl_shm *>(wl_registry_bind(
        registry, discovery.shm_name, &wl_shm_interface, 1));
    return shm != nullptr;
  }

  bool attach_buffer(plainroot_wayland_window *window) {
    plainroot_wayland_window_state_v1 state{};
    state.struct_size = sizeof(state);
    if (plainroot_wayland_window_get_state(window, &state) == 0) return false;
    const uint32_t width = state.width == 0 ? 1U : state.width;
    const uint32_t height = state.height == 0 ? 1U : state.height;
    if (width > static_cast<uint32_t>(INT32_MAX / 4) ||
        height > static_cast<uint32_t>(INT32_MAX) / (width * 4U))
      return false;
    const auto stride = static_cast<int32_t>(width * 4U);
    const auto byte_count = static_cast<off_t>(stride) * height;
    const std::string name = "/plainroot-wayland-parent-probe-" +
                             std::to_string(getpid()) + "-" +
                             std::to_string(reinterpret_cast<uintptr_t>(this));
    const int fd = shm_open(name.c_str(), O_CREAT | O_EXCL | O_RDWR | O_CLOEXEC,
                            0600);
    if (fd < 0) return false;
    shm_unlink(name.c_str());
    if (ftruncate(fd, byte_count) != 0) {
      close(fd);
      return false;
    }
    void *pixels = mmap(nullptr, static_cast<size_t>(byte_count),
                        PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (pixels == MAP_FAILED) {
      close(fd);
      return false;
    }
    auto *pixel = static_cast<uint32_t *>(pixels);
    const size_t pixel_count = static_cast<size_t>(width) * height;
    for (size_t index = 0; index < pixel_count; ++index)
      pixel[index] = 0xff536575U;

    auto *pool = wl_shm_create_pool(shm, fd, static_cast<int32_t>(byte_count));
    if (pool != nullptr)
      buffer = wl_shm_pool_create_buffer(
          pool, 0, static_cast<int32_t>(width), static_cast<int32_t>(height),
          stride, WL_SHM_FORMAT_ARGB8888);
    if (pool != nullptr) wl_shm_pool_destroy(pool);
    munmap(pixels, static_cast<size_t>(byte_count));
    close(fd);
    if (buffer == nullptr) return false;

    auto *surface = static_cast<wl_surface *>(
        plainroot_wayland_window_native_surface(window));
    if (surface == nullptr) return false;
    wl_surface_attach(surface, buffer, 0, 0);
    wl_surface_damage(surface, 0, 0, static_cast<int32_t>(width),
                      static_cast<int32_t>(height));
    wl_surface_commit(surface);
    return true;
  }
};

bool dispatch(plainroot_wayland_display *display, int timeout_ms,
              char *error, size_t error_size) {
  if (plainroot_wayland_display_dispatch(display, timeout_ms, error,
                                         error_size) != 0)
    return true;
  std::fprintf(stderr, "Wayland dispatch failed: %s\n", error);
  return false;
}

bool configured(plainroot_wayland_window *window) {
  plainroot_wayland_window_state_v1 state{};
  state.struct_size = sizeof(state);
  return plainroot_wayland_window_get_state(window, &state) != 0 &&
         (state.flags & PLAINROOT_WAYLAND_WINDOW_CONFIGURED) != 0;
}

void discard_events(plainroot_wayland_display *display) {
  plainroot_wayland_event_v1 event{};
  event.struct_size = sizeof(event);
  while (plainroot_wayland_display_next_event(display, &event) != 0) {}
}

bool wait_for_configure(plainroot_wayland_display *display,
                        plainroot_wayland_window *window, char *error,
                        size_t error_size) {
  const auto deadline = Clock::now() + kDeadline;
  while (!configured(window) && Clock::now() < deadline) {
    if (!dispatch(display, 25, error, error_size)) return false;
    discard_events(display);
  }
  if (configured(window)) return true;
  std::fprintf(stderr, "window did not configure within five seconds\n");
  return false;
}

bool wait_for_exported_handle(plainroot_wayland_display *display,
                              plainroot_wayland_window *window,
                              std::array<char, 4097> &handle, char *error,
                              size_t error_size) {
  const auto deadline = Clock::now() + kDeadline;
  while (Clock::now() < deadline) {
    size_t required = 0;
    if (plainroot_wayland_window_get_exported_handle_v1(
            window, handle.data(), handle.size(), &required) != 0)
      return true;
    if (!dispatch(display, 25, error, error_size)) return false;
    discard_events(display);
  }
  std::fprintf(stderr,
               "compositor did not export a mapped parent handle within five seconds\n");
  return false;
}

bool wait_for_child_close(plainroot_wayland_display *display,
                          uint64_t child_id, char *error,
                          size_t error_size) {
  const auto deadline = Clock::now() + kDeadline;
  while (Clock::now() < deadline) {
    if (!dispatch(display, 50, error, error_size)) return false;
    plainroot_wayland_event_v1 event{};
    event.struct_size = sizeof(event);
    while (plainroot_wayland_display_next_event(display, &event) != 0) {
      if (event.type == PLAINROOT_WAYLAND_EVENT_WINDOW_CLOSE_REQUESTED &&
          event.window_id == child_id)
        return true;
    }
  }
  std::fprintf(stderr,
               "destroying the parent did not close the imported child\n");
  return false;
}

}  // namespace

int main() {
  char error[512]{};
  plainroot_wayland_display *parent_display = nullptr;
  plainroot_wayland_display *child_display = nullptr;
  plainroot_wayland_window *parent = nullptr;
  plainroot_wayland_window *child = nullptr;
  ShmClient parent_shm;
  ShmClient child_shm;

  plainroot_wayland_display_options_v1 display_options{};
  display_options.struct_size = sizeof(display_options);
  if (plainroot_wayland_display_create(&display_options, &parent_display,
                                       error, sizeof(error)) == 0) {
    std::fprintf(stderr, "unable to connect parent Wayland client: %s\n",
                 error);
    return 1;
  }
  if (plainroot_wayland_display_create(&display_options, &child_display,
                                       error, sizeof(error)) == 0) {
    std::fprintf(stderr, "unable to connect child Wayland client: %s\n",
                 error);
    plainroot_wayland_display_destroy(parent_display);
    return 1;
  }

  bool ok = parent_shm.initialize(parent_display) &&
            child_shm.initialize(child_display);
  discard_events(parent_display);
  discard_events(child_display);
  if (!ok) std::fprintf(stderr, "compositor does not expose usable wl_shm\n");

  plainroot_wayland_window_options_v1 parent_options{};
  parent_options.struct_size = sizeof(parent_options);
  parent_options.title = "Plainroot parent lifecycle probe";
  parent_options.app_id = "org.plainroot.WaylandParentLifecycleProbe";
  parent_options.initial_width = 320;
  parent_options.initial_height = 180;
  if (ok && plainroot_wayland_window_create(parent_display, &parent_options,
                                            &parent, error,
                                            sizeof(error)) == 0) {
    std::fprintf(stderr, "unable to create parent window: %s\n", error);
    ok = false;
  }
  if (ok) ok = wait_for_configure(parent_display, parent, error, sizeof(error));
  if (ok && !parent_shm.attach_buffer(parent)) {
    std::fprintf(stderr, "unable to map parent test window with wl_shm\n");
    ok = false;
  }

  std::array<char, 4097> handle{};
  if (ok)
    ok = wait_for_exported_handle(parent_display, parent, handle, error,
                                  sizeof(error));

  if (ok) {
    plainroot_wayland_window_options_v1 child_options{};
    child_options.struct_size = sizeof(child_options);
    child_options.title = "Plainroot modal child lifecycle probe";
    child_options.app_id = "org.plainroot.WaylandParentLifecycleProbe.Child";
    child_options.initial_width = 240;
    child_options.initial_height = 120;
    child_options.parent_window_handle = handle.data();
    child_options.modal = 1;
    if (plainroot_wayland_window_create(child_display, &child_options, &child,
                                        error, sizeof(error)) == 0) {
      std::fprintf(stderr, "unable to create imported modal child: %s\n",
                   error);
      ok = false;
    }
  }
  if (ok) ok = wait_for_configure(child_display, child, error, sizeof(error));
  if (ok && !child_shm.attach_buffer(child)) {
    std::fprintf(stderr, "unable to map child test window with wl_shm\n");
    ok = false;
  }
  if (ok) {
    ok = dispatch(child_display, 25, error, sizeof(error));
    discard_events(child_display);
  }

  if (ok) {
    const uint64_t child_id = plainroot_wayland_window_id(child);
    plainroot_wayland_window_destroy(parent);
    parent = nullptr;
    // Flush the exporter destruction before waiting for the compositor's
    // imported-handle invalidation event on the child connection.
    ok = dispatch(parent_display, 0, error, sizeof(error)) &&
         wait_for_child_close(child_display, child_id, error, sizeof(error));
  }

  if (child != nullptr) plainroot_wayland_window_destroy(child);
  if (parent != nullptr) plainroot_wayland_window_destroy(parent);
  child_shm.release();
  parent_shm.release();
  plainroot_wayland_display_destroy(child_display);
  plainroot_wayland_display_destroy(parent_display);

  if (!ok) return 1;
  std::puts("PASS: imported-parent destruction queued a child close request");
  return 0;
}
