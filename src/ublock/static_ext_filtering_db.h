#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace kestrel {
namespace ublock {

// StaticExtFilteringHostnameDB - a hostname-based filter database.
// Maps hostnames to filter values. Supports wildcard subdomain matching.
class StaticExtFilteringHostnameDB {
 public:
  using Callback = void (*)(std::string_view hostname,
                            std::string_view value,
                            void* user_data);

  StaticExtFilteringHostnameDB() = default;

  void clear();
  size_t size() const;

  void store(std::string_view hostname, std::string_view value);

  // Retrieve all values matching the hostname (including wildcard parents).
  void retrieveSpecifics(std::vector<std::string>& out,
                         std::string_view hostname) const;

  // Retrieve generic (hostname "*") values.
  void retrieveGenerics(std::vector<std::string>& out) const;

  // Retrieve values matching regex-based hostnames.
  void retrieveSpecificsByRegex(std::vector<std::string>& out,
                                std::string_view hostname,
                                std::string_view url) const;

  void collectGarbage();

 private:
  // hostname -> value
  std::unordered_map<std::string, std::string> map_;
  // "*" -> list of generic values
  std::vector<std::string> generics_;
};

}  // namespace ublock
}  // namespace kestrel
