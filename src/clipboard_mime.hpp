#pragma once

#include <algorithm>
#include <string>
#include <vector>

namespace plainroot::wayland::internal {

inline const char *clipboard_offer_mime(const std::vector<std::string> &types,
                                        bool uri_list) {
  if (uri_list)
    return std::find(types.begin(), types.end(), "text/uri-list") != types.end()
        ? "text/uri-list" : nullptr;
  constexpr const char *preferred[] = {
      "text/plain;charset=utf-8", "text/plain; charset=utf-8",
      "text/plain", "UTF8_STRING"};
  for (const char *candidate : preferred)
    if (std::find(types.begin(), types.end(), candidate) != types.end())
      return candidate;
  return nullptr;
}

inline bool clipboard_source_supports(bool source_is_uri_list,
                                      bool request_is_uri_list) {
  return !request_is_uri_list || source_is_uri_list;
}

}  // namespace plainroot::wayland::internal
