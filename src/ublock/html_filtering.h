#pragma once

#include <set>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>
#include "filter_parser.h"
#include "static_ext_filtering_db.h"

namespace kestrel {
namespace ublock {

// HtmlFiltering - DOM element removal engine.
// Port of uBlock Origin's html-filtering.js to C++.
// Removes DOM nodes matching cosmetic selectors from HTML before rendering.
class HtmlFiltering {
 public:
  HtmlFiltering() = default;

  void reset();

  // Add an HTML filter rule (same syntax as cosmetic ## filters).
  void addRule(const FilterRule& rule);

  // Get selectors to remove from DOM for a page hostname.
  std::vector<std::string> getSelectorsForHostname(
      std::string_view hostname) const;

 private:
  StaticExtFilteringHostnameDB filter_db_;
};

}  // namespace ublock
}  // namespace kestrel
