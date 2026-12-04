#include "internal.hpp"
#include "clipboard_mime.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <limits>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <string>
#include <sys/stat.h>
#include <time.h>
#include <thread>
#include <unistd.h>

namespace plainroot::wayland::internal {
namespace {

constexpr size_t kMaximumClipboardBytes = 64u * 1024u * 1024u;

class SigpipeBlock final {
 public:
  SigpipeBlock() {
    active_ = sigemptyset(&blocked_) == 0 &&
              sigaddset(&blocked_, SIGPIPE) == 0 &&
              pthread_sigmask(SIG_BLOCK, &blocked_, &previous_) == 0;
  }

  ~SigpipeBlock() {
    if (!active_) return;
    if (broken_pipe_) {
      const timespec no_wait{};
      (void)sigtimedwait(&blocked_, nullptr, &no_wait);
    }
    (void)pthread_sigmask(SIG_SETMASK, &previous_, nullptr);
  }

  ssize_t write(int fd, const void *data, size_t size) {
    const ssize_t result = ::write(fd, data, size);
    if (result < 0 && errno == EPIPE) broken_pipe_ = true;
    return result;
  }

  bool active() const { return active_; }

 private:
  sigset_t blocked_{};
  sigset_t previous_{};
  bool active_ = false;
  bool broken_pipe_ = false;
};

void destroy_offer(plainroot_wayland_display *display, wl_data_offer *offer) {
  if (display == nullptr || offer == nullptr) return;
  display->data_offers.erase(offer);
  wl_data_offer_destroy(offer);
}

void offer_mime_type(void *data, wl_data_offer *offer, const char *mime_type) {
  auto *display = static_cast<plainroot_wayland_display *>(data);
  if (display == nullptr || offer == nullptr || mime_type == nullptr) return;
  try {
    display->data_offers[offer].emplace_back(mime_type);
  } catch (...) {
    display->event_allocation_failed = true;
  }
}

void offer_source_actions(void *, wl_data_offer *, uint32_t) {}
void offer_action(void *, wl_data_offer *, uint32_t) {}

const wl_data_offer_listener &data_offer_listener() {
  static const wl_data_offer_listener listener = {
      offer_mime_type,
      offer_source_actions,
      offer_action,
  };
  return listener;
}

void data_device_offer(void *data, wl_data_device *, wl_data_offer *offer) {
  auto *display = static_cast<plainroot_wayland_display *>(data);
  if (display == nullptr || offer == nullptr) return;
  try {
    display->data_offers.try_emplace(offer);
    if (wl_data_offer_add_listener(offer, &data_offer_listener(), display) != 0)
      destroy_offer(display, offer);
  } catch (...) {
    display->event_allocation_failed = true;
    wl_data_offer_destroy(offer);
  }
}

void data_device_enter(void *, wl_data_device *, uint32_t, wl_surface *,
                       wl_fixed_t, wl_fixed_t, wl_data_offer *) {}
void data_device_leave(void *, wl_data_device *) {}
void data_device_motion(void *, wl_data_device *, uint32_t, wl_fixed_t,
                        wl_fixed_t) {}
void data_device_drop(void *, wl_data_device *) {}

void data_device_selection(void *data, wl_data_device *, wl_data_offer *offer) {
  auto *display = static_cast<plainroot_wayland_display *>(data);
  if (display == nullptr || display->selection_offer == offer) return;
  auto *previous = display->selection_offer;
  display->selection_offer = offer;
  if (previous != nullptr) destroy_offer(display, previous);
}

const wl_data_device_listener &data_device_listener() {
  static const wl_data_device_listener listener = {
      data_device_offer,
      data_device_enter,
      data_device_leave,
      data_device_motion,
      data_device_drop,
      data_device_selection,
  };
  return listener;
}

bool supported_text_mime(const char *mime_type) {
  return mime_type != nullptr &&
      (std::strcmp(mime_type, "text/plain;charset=utf-8") == 0 ||
       std::strcmp(mime_type, "text/plain; charset=utf-8") == 0 ||
       std::strcmp(mime_type, "text/plain") == 0 ||
       std::strcmp(mime_type, "UTF8_STRING") == 0);
}

const char *select_text_mime(const plainroot_wayland_display *display, bool uri_list) {
  if (display == nullptr || display->selection_offer == nullptr) return nullptr;
  const auto found = display->data_offers.find(display->selection_offer);
  if (found == display->data_offers.end()) return nullptr;
  return clipboard_offer_mime(found->second, uri_list);
}

void source_target(void *, wl_data_source *, const char *) {}
void source_dnd_drop_performed(void *, wl_data_source *) {}
void source_dnd_finished(void *, wl_data_source *) {}
void source_action(void *, wl_data_source *, uint32_t) {}

void source_send(void *data, wl_data_source *, const char *mime_type, int32_t fd) {
  auto *source = static_cast<plainroot_wayland_clipboard_source *>(data);
  if (source == nullptr || fd < 0) {
    if (fd >= 0) close(fd);
    return;
  }
  if (!supported_text_mime(mime_type) &&
      !(source->uri_list && mime_type && std::strcmp(mime_type, "text/uri-list") == 0)) {
    close(fd);
    return;
  }
  if (source->file_fd >= 0) {
    const int source_fd = fcntl(source->file_fd, F_DUPFD_CLOEXEC, 0);
    if (source_fd < 0) {
      close(fd);
      return;
    }
    const uint64_t file_size = source->file_size;
    try {
      std::thread([source_fd, fd, file_size] {
        SigpipeBlock sigpipe_block;
        if (!sigpipe_block.active()) {
          close(source_fd);
          close(fd);
          return;
        }
        char buffer[64 * 1024];
        uint64_t offset = 0;
        while (offset < file_size) {
          const size_t requested = static_cast<size_t>(
              std::min<uint64_t>(sizeof(buffer), file_size - offset));
          const ssize_t read_count =
              pread(source_fd, buffer, requested, static_cast<off_t>(offset));
          if (read_count > 0) {
            size_t written = 0;
            while (written < static_cast<size_t>(read_count)) {
              const ssize_t write_count = sigpipe_block.write(
                  fd, buffer + written,
                  static_cast<size_t>(read_count) - written);
              if (write_count > 0) {
                written += static_cast<size_t>(write_count);
              } else if (write_count < 0 && errno == EINTR) {
                continue;
              } else if (write_count < 0 &&
                         (errno == EAGAIN || errno == EWOULDBLOCK)) {
                pollfd writable{fd, POLLOUT, 0};
                int ready;
                do {
                  ready = poll(&writable, 1, -1);
                } while (ready < 0 && errno == EINTR);
                if (ready > 0 && (writable.revents & POLLOUT) != 0) continue;
                close(source_fd);
                close(fd);
                return;
              } else {
                close(source_fd);
                close(fd);
                return;
              }
            }
            offset += static_cast<uint64_t>(read_count);
          } else if (read_count < 0 && errno == EINTR) {
            continue;
          } else {
            break;
          }
        }
        close(source_fd);
        close(fd);
      }).detach();
    } catch (...) {
      close(source_fd);
      close(fd);
    }
    return;
  }
  size_t offset = 0;
  while (offset < source->text.size()) {
    const auto written = write(fd, source->text.data() + offset,
                               source->text.size() - offset);
    if (written > 0) {
      offset += static_cast<size_t>(written);
    } else if (written < 0 && errno == EINTR) {
      continue;
    } else {
      break;
    }
  }
  close(fd);
}

void source_cancelled(void *data, wl_data_source *object) {
  auto *source = static_cast<plainroot_wayland_clipboard_source *>(data);
  if (source == nullptr || source->display == nullptr) return;
  auto *display = source->display;
  if (display->current_clipboard_source == object)
    display->current_clipboard_source = nullptr;
  const auto found = display->clipboard_sources.find(object);
  if (found == display->clipboard_sources.end()) return;
  wl_data_source_destroy(found->second->object);
  found->second->object = nullptr;
  display->clipboard_sources.erase(found);
}

const wl_data_source_listener &data_source_listener() {
  static const wl_data_source_listener listener = {
      source_target,
      source_send,
      source_cancelled,
      source_dnd_drop_performed,
      source_dnd_finished,
      source_action,
  };
  return listener;
}

void sync_done(void *data, wl_callback *, uint32_t) {
  auto *done = static_cast<bool *>(data);
  if (done != nullptr) *done = true;
}

const wl_callback_listener &sync_listener() {
  static const wl_callback_listener listener = {sync_done};
  return listener;
}

int remaining_timeout_ms(
    const std::chrono::steady_clock::time_point &deadline) {
  const auto now = std::chrono::steady_clock::now();
  if (now >= deadline) return 0;
  const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
      deadline - now).count();
  return static_cast<int>(std::min<int64_t>(remaining + 1, INT32_MAX));
}

bool roundtrip_until(plainroot_wayland_display *display,
                     const std::chrono::steady_clock::time_point &deadline,
                     char *error_buffer, size_t error_buffer_size) {
  bool done = false;
  wl_callback *callback = wl_display_sync(display->connection);
  if (callback == nullptr ||
      wl_callback_add_listener(callback, &sync_listener(), &done) != 0) {
    if (callback != nullptr) wl_callback_destroy(callback);
    set_error(error_buffer, error_buffer_size,
              "unable to synchronize clipboard selection");
    return false;
  }

  bool success = true;
  while (!done) {
    while (wl_display_prepare_read(display->connection) != 0) {
      if (wl_display_dispatch_pending(display->connection) < 0) {
        set_error(error_buffer, error_buffer_size,
                  std::string("clipboard event dispatch failed: ") +
                      std::strerror(errno));
        success = false;
        break;
      }
      if (done) break;
    }
    if (!success || done) break;

    bool needs_flush = false;
    if (wl_display_flush(display->connection) < 0) {
      if (errno == EAGAIN) needs_flush = true;
      else {
        wl_display_cancel_read(display->connection);
        set_error(error_buffer, error_buffer_size,
                  std::string("clipboard sync flush failed: ") +
                      std::strerror(errno));
        success = false;
        break;
      }
    }
    pollfd descriptor{};
    descriptor.fd = wl_display_get_fd(display->connection);
    descriptor.events = POLLIN | (needs_flush ? POLLOUT : 0);
    const int ready = poll(&descriptor, 1, remaining_timeout_ms(deadline));
    if (ready < 0 && errno == EINTR) {
      wl_display_cancel_read(display->connection);
      continue;
    }
    if (ready <= 0) {
      wl_display_cancel_read(display->connection);
      if (ready == 0)
        set_error(error_buffer, error_buffer_size,
                  "clipboard selection query timed out");
      else
        set_error(error_buffer, error_buffer_size,
                  std::string("clipboard sync poll failed: ") +
                      std::strerror(errno));
      success = false;
      break;
    }
    if ((descriptor.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
      wl_display_cancel_read(display->connection);
      set_error(error_buffer, error_buffer_size,
                "Wayland connection failed while querying clipboard");
      success = false;
      break;
    }
    if ((descriptor.revents & POLLIN) != 0) {
      if (wl_display_read_events(display->connection) < 0) {
        set_error(error_buffer, error_buffer_size,
                  std::string("clipboard sync read failed: ") +
                      std::strerror(errno));
        success = false;
        break;
      }
    } else {
      wl_display_cancel_read(display->connection);
    }
    if (needs_flush && (descriptor.revents & POLLOUT) != 0 &&
        wl_display_flush(display->connection) < 0 && errno != EAGAIN) {
      set_error(error_buffer, error_buffer_size,
                std::string("clipboard sync flush failed: ") +
                    std::strerror(errno));
      success = false;
      break;
    }
    if (wl_display_dispatch_pending(display->connection) < 0) {
      set_error(error_buffer, error_buffer_size,
                std::string("clipboard event dispatch failed: ") +
                    std::strerror(errno));
      success = false;
      break;
    }
  }
  wl_callback_destroy(callback);
  return success && done;
}

bool wait_for_data(wl_display *connection, int read_fd, int display_fd,
                   bool *needs_flush,
                   const std::chrono::steady_clock::time_point &deadline,
                   std::string *text,
                   char *error_buffer, size_t error_buffer_size) {
  char chunk[8192];
  for (;;) {
    const int remaining = remaining_timeout_ms(deadline);
    if (remaining == 0) {
      set_error(error_buffer, error_buffer_size,
                "clipboard text transfer timed out");
      return false;
    }
    pollfd descriptors[2]{};
    descriptors[0].fd = read_fd;
    descriptors[0].events = POLLIN | POLLHUP;
    descriptors[1].fd = display_fd;
    descriptors[1].events = *needs_flush ? POLLOUT : 0;
    const int ready = poll(descriptors, 2, remaining);
    if (ready < 0 && errno == EINTR) continue;
    if (ready < 0) {
      set_error(error_buffer, error_buffer_size,
                std::string("clipboard poll failed: ") + std::strerror(errno));
      return false;
    }
    if (ready == 0) continue;
    if (*needs_flush && (descriptors[1].revents & POLLOUT) != 0) {
      if (wl_display_flush(connection) >= 0) {
        *needs_flush = false;
      } else if (errno != EAGAIN) {
        set_error(error_buffer, error_buffer_size,
                  std::string("unable to flush clipboard request: ") +
                      std::strerror(errno));
        return false;
      }
    }
    if ((descriptors[0].revents & (POLLIN | POLLHUP | POLLERR)) != 0) {
      for (;;) {
        const auto count = read(read_fd, chunk, sizeof(chunk));
        if (count > 0) {
          if (text->size() + static_cast<size_t>(count) > kMaximumClipboardBytes) {
            set_error(error_buffer, error_buffer_size,
                      "clipboard text exceeds the 64 MiB limit");
            return false;
          }
          text->append(chunk, static_cast<size_t>(count));
        } else if (count == 0) {
          return true;
        } else if (errno == EINTR) {
          continue;
        } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
          break;
        } else {
          set_error(error_buffer, error_buffer_size,
                    std::string("clipboard read failed: ") +
                        std::strerror(errno));
          return false;
        }
      }
    }
  }
}

}  // namespace

void update_data_device(plainroot_wayland_display *display) {
  if (display == nullptr || display->seat == nullptr ||
      display->data_device_manager == nullptr || display->data_device != nullptr)
    return;
  display->data_device = wl_data_device_manager_get_data_device(
      display->data_device_manager, display->seat);
  if (display->data_device != nullptr &&
      wl_data_device_add_listener(display->data_device, &data_device_listener(),
                                  display) != 0) {
    wl_data_device_destroy(display->data_device);
    display->data_device = nullptr;
  }
}

void destroy_clipboard(plainroot_wayland_display *display) noexcept {
  if (display == nullptr) return;
  for (auto &[object, source] : display->clipboard_sources) {
    (void)object;
    if (source != nullptr && source->object != nullptr)
      wl_data_source_destroy(source->object);
    if (source != nullptr) source->object = nullptr;
  }
  display->clipboard_sources.clear();
  display->current_clipboard_source = nullptr;
  for (auto &[offer, mime_types] : display->data_offers) {
    (void)mime_types;
    if (offer != nullptr) wl_data_offer_destroy(offer);
  }
  display->data_offers.clear();
  display->selection_offer = nullptr;
  if (display->data_device != nullptr) wl_data_device_destroy(display->data_device);
  display->data_device = nullptr;
}

}  // namespace plainroot::wayland::internal

plainroot_wayland_clipboard_source::~plainroot_wayland_clipboard_source() {
  if (object != nullptr) wl_data_source_destroy(object);
  if (file_fd >= 0) close(file_fd);
}

static int set_clipboard_data(bool uri_list,
    plainroot_wayland_display *display, const char *utf8, size_t utf8_length,
    char *error_buffer, size_t error_buffer_size) {
  using namespace plainroot::wayland::internal;
  if (!owner_thread(display) || (utf8_length != 0 && utf8 == nullptr) ||
      utf8_length > kMaximumClipboardBytes) {
    set_error(error_buffer, error_buffer_size,
              "invalid clipboard text or display thread");
    return 0;
  }
  if (display->data_device == nullptr || display->data_device_manager == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "the compositor does not provide the Wayland clipboard");
    return 0;
  }
  if (display->last_input_serial == 0) {
    set_error(error_buffer, error_buffer_size,
              "clipboard ownership requires a recent user input serial");
    return 0;
  }
  try {
    auto source = std::make_unique<plainroot_wayland_clipboard_source>();
    source->display = display;
    source->uri_list = uri_list;
    source->text.assign(utf8 == nullptr ? "" : utf8, utf8_length);
    source->object = wl_data_device_manager_create_data_source(
        display->data_device_manager);
    if (source->object == nullptr ||
        wl_data_source_add_listener(source->object, &data_source_listener(),
                                    source.get()) != 0) {
      if (source->object != nullptr) {
        wl_data_source_destroy(source->object);
        source->object = nullptr;
      }
      set_error(error_buffer, error_buffer_size,
                "unable to create a Wayland clipboard source");
      return 0;
    }
    if (uri_list) wl_data_source_offer(source->object, "text/uri-list");
    wl_data_source_offer(source->object, "text/plain;charset=utf-8");
    wl_data_source_offer(source->object, "text/plain; charset=utf-8");
    wl_data_source_offer(source->object, "text/plain");
    wl_data_source_offer(source->object, "UTF8_STRING");
    auto *object = source->object;
    display->clipboard_sources.emplace(object, std::move(source));
    display->current_clipboard_source = object;
    wl_data_device_set_selection(display->data_device, object,
                                 display->last_input_serial);
    if (wl_display_flush(display->connection) < 0 && errno != EAGAIN) {
      set_error(error_buffer, error_buffer_size,
                std::string("unable to set clipboard selection: ") +
                    std::strerror(errno));
      return 0;
    }
    return 1;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unable to allocate clipboard data");
    return 0;
  }
}

extern "C" int plainroot_wayland_display_set_clipboard_file_v1(
    plainroot_wayland_display *display, int input_fd, uint64_t byte_length,
    char *error_buffer, size_t error_buffer_size) {
  using namespace plainroot::wayland::internal;
  if (!owner_thread(display) || input_fd < 0 ||
      byte_length >
          static_cast<uint64_t>(std::numeric_limits<off_t>::max())) {
    set_error(error_buffer, error_buffer_size,
              "invalid clipboard file or display thread");
    return 0;
  }
  if (display->data_device == nullptr || display->data_device_manager == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "the compositor does not provide the Wayland clipboard");
    return 0;
  }
  if (display->last_input_serial == 0) {
    set_error(error_buffer, error_buffer_size,
              "clipboard ownership requires a recent user input serial");
    return 0;
  }

  struct stat info {};
  if (fstat(input_fd, &info) < 0 || !S_ISREG(info.st_mode) ||
      info.st_size < 0 || static_cast<uint64_t>(info.st_size) < byte_length) {
    set_error(error_buffer, error_buffer_size,
              "clipboard source must be a regular file containing the requested bytes");
    return 0;
  }
  int duplicate = fcntl(input_fd, F_DUPFD_CLOEXEC, 0);
  if (duplicate < 0) {
    set_error(error_buffer, error_buffer_size,
              std::string("unable to duplicate clipboard source: ") +
                  std::strerror(errno));
    return 0;
  }

  try {
    auto source = std::make_unique<plainroot_wayland_clipboard_source>();
    source->display = display;
    source->file_fd = duplicate;
    duplicate = -1;
    source->file_size = byte_length;
    source->object = wl_data_device_manager_create_data_source(
        display->data_device_manager);
    if (source->object == nullptr ||
        wl_data_source_add_listener(source->object, &data_source_listener(),
                                    source.get()) != 0) {
      if (source->object != nullptr) {
        wl_data_source_destroy(source->object);
        source->object = nullptr;
      }
      set_error(error_buffer, error_buffer_size,
                "unable to create a Wayland clipboard source");
      return 0;
    }
    wl_data_source_offer(source->object, "text/plain;charset=utf-8");
    wl_data_source_offer(source->object, "text/plain; charset=utf-8");
    wl_data_source_offer(source->object, "text/plain");
    wl_data_source_offer(source->object, "UTF8_STRING");
    auto *object = source->object;
    display->clipboard_sources.emplace(object, std::move(source));
    display->current_clipboard_source = object;
    wl_data_device_set_selection(display->data_device, object,
                                 display->last_input_serial);
    if (wl_display_flush(display->connection) < 0 && errno != EAGAIN) {
      set_error(error_buffer, error_buffer_size,
                std::string("unable to set clipboard selection: ") +
                    std::strerror(errno));
      return 0;
    }
    return 1;
  } catch (...) {
    if (duplicate >= 0) close(duplicate);
    set_error(error_buffer, error_buffer_size,
              "unable to allocate clipboard source");
    return 0;
  }
}

static int get_clipboard_data(bool uri_list,
    plainroot_wayland_display *display, uint32_t timeout_milliseconds,
    const char **utf8, size_t *utf8_length, char *error_buffer,
    size_t error_buffer_size) {
  using namespace plainroot::wayland::internal;
  if (!owner_thread(display) || timeout_milliseconds == 0 || utf8 == nullptr ||
      utf8_length == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "invalid clipboard read arguments or display thread");
    return 0;
  }
  *utf8 = "";
  *utf8_length = 0;
  if (display->data_device == nullptr) {
    set_error(error_buffer, error_buffer_size,
              "the compositor does not provide the Wayland clipboard");
    return 0;
  }
  try {
    display->received_clipboard_text.clear();
    const auto deadline = std::chrono::steady_clock::now() +
        std::chrono::milliseconds(timeout_milliseconds);
    if (!roundtrip_until(display, deadline, error_buffer, error_buffer_size))
      return 0;
    if (display->event_allocation_failed) {
      set_error(error_buffer, error_buffer_size,
                "unable to queue Wayland events while reading clipboard");
      return 0;
    }
    if (display->current_clipboard_source != nullptr) {
      const auto source = display->clipboard_sources.find(
          display->current_clipboard_source);
      if (source != display->clipboard_sources.end()) {
        const auto &clipboard_source = *source->second;
        if (!clipboard_source_supports(clipboard_source.uri_list, uri_list)) return 1;
        if (clipboard_source.file_fd >= 0) {
          if (clipboard_source.file_size > kMaximumClipboardBytes) {
            set_error(error_buffer, error_buffer_size,
                      "clipboard text exceeds the bounded text-read limit");
            return 0;
          }
          display->received_clipboard_text.resize(
              static_cast<size_t>(clipboard_source.file_size));
          size_t offset = 0;
          while (offset < display->received_clipboard_text.size()) {
            const ssize_t count = pread(
                clipboard_source.file_fd,
                display->received_clipboard_text.data() + offset,
                display->received_clipboard_text.size() - offset,
                static_cast<off_t>(offset));
            if (count > 0) {
              offset += static_cast<size_t>(count);
            } else if (count < 0 && errno == EINTR) {
              continue;
            } else {
              set_error(error_buffer, error_buffer_size,
                        "unable to read the clipboard source file");
              return 0;
            }
          }
          *utf8 = display->received_clipboard_text.c_str();
          *utf8_length = display->received_clipboard_text.size();
          return 1;
        }
        *utf8 = clipboard_source.text.c_str();
        *utf8_length = clipboard_source.text.size();
        return 1;
      }
    }
    const char *mime_type = select_text_mime(display, uri_list);
    if (mime_type == nullptr || display->selection_offer == nullptr) {
      *utf8 = display->received_clipboard_text.c_str();
      return 1;
    }

    int pipe_fds[2]{};
    if (pipe2(pipe_fds, O_CLOEXEC | O_NONBLOCK) < 0) {
      set_error(error_buffer, error_buffer_size,
                std::string("unable to create clipboard pipe: ") +
                    std::strerror(errno));
      return 0;
    }
    wl_data_offer_receive(display->selection_offer, mime_type, pipe_fds[1]);
    close(pipe_fds[1]);
    bool needs_flush = false;
    if (wl_display_flush(display->connection) < 0) {
      if (errno == EAGAIN) needs_flush = true;
      else {
        close(pipe_fds[0]);
        set_error(error_buffer, error_buffer_size,
                  std::string("unable to request clipboard text: ") +
                      std::strerror(errno));
        return 0;
      }
    }
    const bool read = wait_for_data(
        display->connection, pipe_fds[0],
        wl_display_get_fd(display->connection), &needs_flush,
        deadline, &display->received_clipboard_text, error_buffer,
        error_buffer_size);
    close(pipe_fds[0]);
    if (!read) return 0;
    *utf8 = display->received_clipboard_text.c_str();
    *utf8_length = display->received_clipboard_text.size();
    return 1;
  } catch (...) {
    set_error(error_buffer, error_buffer_size,
              "unable to allocate received clipboard text");
    return 0;
  }
}

extern "C" int plainroot_wayland_display_get_clipboard_text_v1(
    plainroot_wayland_display *display, uint32_t timeout_milliseconds,
    const char **utf8, size_t *utf8_length, char *error_buffer,
    size_t error_buffer_size) {
  return get_clipboard_data(false, display, timeout_milliseconds, utf8, utf8_length, error_buffer, error_buffer_size);
}

extern "C" int plainroot_wayland_display_get_clipboard_uri_list_v1(
    plainroot_wayland_display *display, uint32_t timeout_milliseconds,
    const char **utf8, size_t *utf8_length, char *error_buffer,
    size_t error_buffer_size) {
  return get_clipboard_data(true, display, timeout_milliseconds, utf8, utf8_length, error_buffer, error_buffer_size);
}

extern "C" int plainroot_wayland_display_set_clipboard_text_v1(
    plainroot_wayland_display *display, const char *utf8, size_t utf8_length,
    char *error_buffer, size_t error_buffer_size) {
  return set_clipboard_data(false, display, utf8, utf8_length, error_buffer, error_buffer_size);
}

extern "C" int plainroot_wayland_display_set_clipboard_uri_list_v1(
    plainroot_wayland_display *display, const char *utf8, size_t utf8_length,
    char *error_buffer, size_t error_buffer_size) {
  return set_clipboard_data(true, display, utf8, utf8_length, error_buffer, error_buffer_size);
}
