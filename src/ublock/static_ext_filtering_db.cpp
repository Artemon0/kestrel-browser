#include "static_ext_filtering_db.h"

#include <algorithm>
#include <regex>

namespace kestrel {
namespace ublock {

void StaticExtFilteringHostnameDB::clear() {
  map_.clear();
  generics_.clear();
}

size_t StaticExtFilteringHostnameDB::size() const {
  return map_.size() + generics_.size();
}

void StaticExtFilteringHostnameDB::store(std::string_view hostname,
                                          std::string_view value) {
  if (hostname == "*") {
    generics_.emplace_back(value);
    return;
  }
  map_[std::string(hostname)] = std::string(value);
}

void StaticExtFilteringHostnameDB::retrieveSpecifics(
    std::vector<std::string>& out, std::string_view hostname) const {
  // Try exact match first
  auto it = map_.find(std::string(hostname));
  if (it != map_.end()) {
    out.push_back(it->second);
  }
  // Try parent domains (wildcard subdomain matching)
  std::string h(hostname);
  size_t pos = 0;
  while ((pos = h.find('.', pos)) != std::string::npos) {
    std::string parent = h.substr(pos + 1);
    auto it2 = map_.find(parent);
    if (it2 != map_.end()) {
      out.push_back(it2->second);
    }
    pos += 1;
  }
}

void StaticExtFilteringHostnameDB::retrieveGenerics(
    std::vector<std::string>& out) const {
  for (const auto& v : generics_) {
    out.push_back(v);
  }
}

void StaticExtFilteringHostnameDB::retrieveSpecificsByRegex(
    std::vector<std::string>& /*out*/, std::string_view /*hostname*/,
    std::string_view /*url*/) const {
  // Not implemented in this port - regex hostnames are rare in default lists
}

void StaticExtFilteringHostnameDB::collectGarbage() {
  // No-op in this simple implementation
}

}  // namespace ublock
}  // namespace kestrel
