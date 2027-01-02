#include "ServiceAccess.h"

#include <algorithm>
#include <utility>

namespace {

#ifdef SIMULATOR
constexpr bool ALLOW_HTTP = true;  // for a service on the same computer
#else
constexpr bool ALLOW_HTTP = false;
#endif

std::string_view trimmed(std::string_view text) {
  constexpr std::string_view SPACES = " \t\r\n";
  const size_t first = text.find_first_not_of(SPACES);
  if (first == std::string_view::npos) return {};
  return text.substr(first, text.find_last_not_of(SPACES) - first + 1);
}

bool isPrintable(const std::string_view text) {
  return std::all_of(text.begin(), text.end(), [](const char c) { return c > ' ' && c < 0x7F; });
}

}  // namespace

std::string normalizeServiceUrl(const std::string_view typed, const bool allowHttp) {
  constexpr std::string_view HTTPS = "https://";
  constexpr std::string_view HTTP = "http://";
  std::string_view url = trimmed(typed);
  std::string_view scheme = HTTPS;
  if (url.starts_with(HTTPS)) {
    url.remove_prefix(HTTPS.size());
  } else if (url.starts_with(HTTP)) {
    if (!allowHttp) return {};
    scheme = HTTP;
    url.remove_prefix(HTTP.size());
  }
  while (url.ends_with('/')) url.remove_suffix(1);
  const bool usable = !url.empty() && url.front() != '/' && isPrintable(url) &&
                      url.find_first_of("?#@") == std::string_view::npos && url.find("://") == std::string_view::npos;
  if (!usable) return {};
  std::string result(scheme);
  result += url;
  return result;
}

std::string normalizeToken(const std::string_view typed) {
  const std::string_view token = trimmed(typed);
  return isPrintable(token) ? std::string(token) : std::string();
}

bool ServiceAccess::isUsableUrl(const std::string& typed) {
  return typed.empty() || !normalizeServiceUrl(typed, ALLOW_HTTP).empty();
}

bool ServiceAccess::setUrl(const std::string& typed) {
  if (!isUsableUrl(typed)) return false;
  std::string changed = normalizeServiceUrl(typed, ALLOW_HTTP);
  if (changed == url) return true;
  url = std::move(changed);
  token.clear();
  return true;
}

bool ServiceAccess::isUsableToken(const std::string& typed) { return typed.empty() || !normalizeToken(typed).empty(); }

bool ServiceAccess::setToken(const std::string& typed) {
  if (!isUsableToken(typed)) return false;
  token = normalizeToken(typed);
  return true;
}
