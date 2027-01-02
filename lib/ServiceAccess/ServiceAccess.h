#pragma once

#include <string>
#include <string_view>

// Makes "https://host[:port][/path]" from what was typed, or "" if it cannot be
// used. Plain http is refused unless `allowHttp`: it would show the token to the network.
std::string normalizeServiceUrl(std::string_view typed, bool allowHttp);
// Drops surrounding spaces. "" if what is left cannot go in a request header.
std::string normalizeToken(std::string_view typed);

// Address and token of one of the owner's own services.
class ServiceAccess {
 public:
  const std::string& getUrl() const { return url; }
  const std::string& getToken() const { return token; }
  bool isSet() const { return !url.empty() && !token.empty(); }

  // Empty turns the service off. False, and nothing changes, if the address cannot be used.
  // A new address also drops the token, so that nobody on the network can have it
  // sent to themselves by changing the address in the web settings.
  bool setUrl(const std::string& typed);
  static bool isUsableUrl(const std::string& typed);
  // False, and nothing changes, if the token cannot be used.
  bool setToken(const std::string& typed);
  static bool isUsableToken(const std::string& typed);

 private:
  std::string url;
  std::string token;
};
