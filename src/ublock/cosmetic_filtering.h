#pragma once

#include <atomic>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "filter_parser.h"
#include "static_ext_filtering_db.h"

namespace kestrel {
namespace ublock {

// CosmeticFiltering - CSS element hiding engine.
// Port of uBlock Origin's cosmetic-filtering.js to C++.
class CosmeticFiltering {
 public:
  CosmeticFiltering() = default;

  void reset();

  // Add a cosmetic filter rule.
  void addRule(const FilterRule& rule);

  // Get CSS rules to inject for a page hostname.
  // Returns CSS text like ".adsbygoogle{display:none!important;}"
  std::string getCssForHostname(std::string_view hostname) const;

  // Get selectors to remove from DOM for a page hostname.
  std::vector<std::string> getSelectorsForHostname(
      std::string_view hostname) const;

  // Get scriptlet rules for a page hostname (procedural cosmetic filters).
  struct ScriptletInfo {
    std::string name;
    std::vector<std::string> args;
    std::string domain;
    bool is_exception = false;
  };
  std::vector<ScriptletInfo> getScriptletsForHostname(
      std::string_view hostname) const;

  size_t ruleCount() const { return specific_filters_.size() + generic_filters_.size(); }

 private:
  struct CosmeticEntry {
    std::string selector;
    bool is_exception = false;
  };

  struct ScriptletEntry {
    std::string name;
    std::vector<std::string> args;
    bool is_exception = false;
  };

  // Specific hostname -> selectors
  StaticExtFilteringHostnameDB specific_filters_;
  // Generic (all hostnames) selectors
  std::vector<std::string> generic_filters_;
  // Specific hostname -> scriptlets
  StaticExtFilteringHostnameDB specific_scriptlets_;
  // Generic (all hostnames) scriptlets
  std::vector<ScriptletEntry> generic_scriptlets_;
  std::atomic<uint64_t> accepted_count_{0};

  std::vector<std::string> collectSelectors(std::string_view hostname) const;
};

}  // namespace ublock
}  // namespace kestrel
