#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace kestrel {
namespace ublock {

enum class FilterType {
  kNetwork,
  kCosmetic,
  kHtml,
};

enum class FilterOption {
  kNone,
  kScript,
  kImage,
  kStylesheet,
  kFont,
  kXhr,
  kThirdParty,
};

struct FilterRule {
  FilterType type = FilterType::kNetwork;

  // Network fields
  std::string pattern;          // match pattern
  bool left_anchored = false;   // pattern starts with '|'
  bool right_anchored = false;  // pattern ends with '|'
  bool is_regex = false;        // pattern is /regex/
  FilterOption option = FilterOption::kNone;

  // Domain scope ($domain=...)
  std::vector<std::string> domain_allow;
  std::vector<std::string> domain_deny;

  // Cosmetic/HTML fields
  std::string selector;         // CSS selector
  std::string cosmetic_domain;  // domain scope (empty = all domains)
};

// Parses Adblock Plus / uBlock Origin filter list text into rules.
std::vector<FilterRule> ParseFilterList(std::string_view list_text);

}  // namespace ublock
}  // namespace kestrel
