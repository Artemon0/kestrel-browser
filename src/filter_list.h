#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace kestrel {

enum class FilterType {
  kNetwork,
  kCosmetic,
};

struct NetworkOptions {
  bool script = false;
  bool image = false;
  bool stylesheet = false;
  bool font = false;
  bool xhr = false;
  bool third_party = false;
  // $domain=foo|bar  -> only these domains (allow list)
  // $domain=~foo|~bar -> not these domains (deny list)
  std::vector<std::string> domain_allow;
  std::vector<std::string> domain_deny;
};

struct FilterRule {
  FilterType type = FilterType::kNetwork;

  // Network fields
  std::string pattern;        // match pattern (host, path, or substring)
  bool left_anchored = false; // pattern starts with '|'
  bool right_anchored = false;// pattern ends with '|'
  NetworkOptions options;

  // Cosmetic fields
  std::string selector;       // CSS selector
  std::string cosmetic_domain;// domain scope (empty = all domains)
};

// Parses Adblock Plus filter list text into rules.
// Comments ('!' lines) and blank lines are skipped.
std::vector<FilterRule> ParseFilterList(std::string_view list_text);

}  // namespace kestrel
