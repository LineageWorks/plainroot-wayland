#include "clipboard_mime.hpp"

#include <cstdio>
#include <cstring>
#include <vector>

#define CHECK(value) do { if (!(value)) { \
  std::fprintf(stderr, "line %d: %s\n", __LINE__, #value); return 1; \
} } while (false)

int main() {
  using namespace plainroot::wayland::internal;
  const std::vector<std::string> plain{"text/plain", "UTF8_STRING"};
  const std::vector<std::string> files{"text/plain", "text/uri-list"};
  const std::vector<std::string> uri_only{"text/uri-list"};
  CHECK(clipboard_offer_mime(plain, true) == nullptr);
  CHECK(std::strcmp(clipboard_offer_mime(files, true), "text/uri-list") == 0);
  CHECK(std::strcmp(clipboard_offer_mime(files, false), "text/plain") == 0);
  CHECK(clipboard_offer_mime(uri_only, false) == nullptr);
  CHECK(!clipboard_source_supports(false, true));
  CHECK(clipboard_source_supports(true, true));
  CHECK(clipboard_source_supports(true, false));
  CHECK(clipboard_source_supports(false, false));
}
