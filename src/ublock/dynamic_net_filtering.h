#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "filter_parser.h"
#include "static_ext_filtering_db.h"

namespace kestrel {
namespace ublock {

// DynamicNetFiltering - network request filtering engine.
// Port of uBlock Origin's dynamic-net-filtering.js to C++.
class DynamicNetFiltering {
 public:
  DynamicNetFiltering() = default;

  void reset();

  // Add a network filter rule.
  void addRule(const FilterRule& rule);

  // Check if a URL should be blocked.
  // src_hostname - the page's hostname (first party)
  // des_hostname - the resource's hostname
  // type - resource type: "", "script", "image", "stylesheet", "font", "xhr"
  bool shouldBlock(std::string_view src_hostname,
                   std::string_view des_hostname,
                   std::string_view type) const;

  size_t ruleCount() const { return global_rules_.size(); }

 private:
  struct NetRule {
    FilterRule rule;
    // Pre-computed bit for type matching
    uint32_t type_bit = 0;
  };

  // Hostname -> list of rules where this hostname is the source (first party)
  StaticExtFilteringHostnameDB src_rules_;
  // Hostname -> list of rules where this hostname is the destination
  StaticExtFilteringHostnameDB des_rules_;
  // Global rules (apply to all)
  std::vector<NetRule> global_rules_;
  mutable std::atomic<uint64_t> blocked_count_{0};

  bool matchRule(const NetRule& nr, std::string_view src_hostname,
                 std::string_view des_hostname, std::string_view type) const;
};

}  // namespace ublock
}  // namespace kestrel
