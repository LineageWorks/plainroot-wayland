#include "internal.hpp"

namespace {

void done(void *data, xdg_activation_token_v1 *, const char *token) {
  const auto &request = *static_cast<plainroot_wayland_activation_request *>(data);
  const auto callback = request.callback;
  auto *user_data = request.user_data;
  request.display->activation_requests.erase(request.id);
  callback(user_data, token);
}

constexpr xdg_activation_token_v1_listener listener{done};

}  // namespace

extern "C" uint64_t plainroot_wayland_window_request_activation_token_v1(
    plainroot_wayland_window *window, uint32_t input_serial,
    plainroot_wayland_activation_token_fn callback, void *user_data) {
  auto *display = window == nullptr ? nullptr : window->display;
  if (!plainroot::wayland::internal::owner_thread(display) || callback == nullptr ||
      input_serial == 0 || display->activation == nullptr || display->seat == nullptr ||
      window->surface == nullptr || display->delivered_input_window_id != window->id ||
      display->delivered_input_serial != input_serial || display->next_activation_request == 0)
    return 0;

  try {
    const uint64_t id = display->next_activation_request++;
    auto request = std::make_unique<plainroot_wayland_activation_request>();
    request->display = display;
    request->id = id;
    request->callback = callback;
    request->user_data = user_data;
    request->proxy = xdg_activation_v1_get_activation_token(display->activation);
    if (request->proxy == nullptr) return 0;
    auto *proxy = request->proxy;
    if (xdg_activation_token_v1_add_listener(proxy, &listener, request.get()) != 0)
      return 0;
    display->activation_requests.emplace(id, std::move(request));
    xdg_activation_token_v1_set_serial(proxy, input_serial, display->seat);
    xdg_activation_token_v1_set_surface(proxy, window->surface);
    xdg_activation_token_v1_commit(proxy);
    return id;
  } catch (...) {
    return 0;
  }
}

extern "C" void plainroot_wayland_display_cancel_activation_token_v1(
    plainroot_wayland_display *display, uint64_t request_id) {
  if (plainroot::wayland::internal::owner_thread(display))
    display->activation_requests.erase(request_id);
}

extern "C" int plainroot_wayland_window_activate_v1(
    plainroot_wayland_window *window, const char *token) {
  auto *display = window ? window->display : nullptr;
  if (!plainroot::wayland::internal::owner_thread(display) || !token || !*token ||
      !display->activation || !window->surface) return 0;
  xdg_activation_v1_activate(display->activation, token, window->surface);
  return 1;
}
