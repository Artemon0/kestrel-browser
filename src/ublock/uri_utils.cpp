#include "uri_utils.h"

#include <algorithm>

namespace kestrel {
namespace ublock {
namespace uri {

std::string domainFromHostname(std::string_view hostname) {
  // Simple implementation: take last two labels for most domains.
  // A more complete version would use the Public Suffix List.
  std::string h(hostname);
  size_t last_dot = h.find_last_of('.');
  if (last_dot == std::string::npos) return h;
  size_t second_last_dot = h.find_last_of('.', last_dot - 1);
  if (second_last_dot == std::string::npos) return h;
  return std::string(h.substr(second_last_dot + 1));
}

std::string entityFromHostname(std::string_view hostname,
                               std::string_view /*domain*/) {
  return domainFromHostname(hostname);
}

void decomposeHostname(std::string_view hostname,
                       std::vector<std::string>& parts) {
  parts.clear();
  size_t pos = 0;
  while (pos <= hostname.size()) {
    size_t dot = hostname.find('.', pos);
    if (dot == std::string::npos) {
      parts.emplace_back(hostname.substr(pos));
      break;
    }
    parts.emplace_back(hostname.substr(pos, dot - pos));
    pos = dot + 1;
  }
}

bool isDomainOf(std::string_view host, std::string_view parent) {
  if (host == parent) return true;
  if (host.size() > parent.size() &&
      host[host.size() - parent.size() - 1] == '.' &&
      host.substr(host.size() - parent.size()) == parent) {
    return true;
  }
  return false;
}

}  // namespace uri
}  // namespace ublock
}  // namespace kestrel
