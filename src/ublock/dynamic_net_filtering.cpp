#include "dynamic_net_filtering.h"

#include <algorithm>

#include "uri_utils.h"

namespace kestrel {
namespace ublock {

void DynamicNetFiltering::reset() {
  src_rules_.clear();
  des_rules_.clear();
  global_rules_.clear();
  blocked_count_.store(0, std::memory_order_relaxed);
}

void DynamicNetFiltering::addRule(const FilterRule& rule) {
  NetRule nr;
  nr.rule = rule;

  // Pre-compute type bit for fast matching
  switch (rule.option) {
    case FilterOption::kScript: nr.type_bit = 1u << 0; break;
    case FilterOption::kImage: nr.type_bit = 1u << 1; break;
    case FilterOption::kStylesheet: nr.type_bit = 1u << 2; break;
    case FilterOption::kFont: nr.type_bit = 1u << 3; break;
    case FilterOption::kXhr: nr.type_bit = 1u << 4; break;
    case FilterOption::kThirdParty: nr.type_bit = 1u << 5; break;
    default: nr.type_bit = 0; break;
  }

  // Determine where to store this rule based on domain options
  if (!rule.domain_allow.empty() || !rule.domain_deny.empty()) {
    // Domain-specific rules are stored per-hostname
    for (const auto& d : rule.domain_allow) {
      src_rules_.store(d, rule.pattern);
    }
    for (const auto& d : rule.domain_deny) {
      des_rules_.store(d, rule.pattern);
    }
  } else {
    global_rules_.push_back(std::move(nr));
  }
}

bool DynamicNetFiltering::matchRule(const NetRule& nr,
                                     std::string_view src_hostname,
                                     std::string_view des_hostname,
                                     std::string_view type) const {
  const FilterRule& r = nr.rule;

  // Type filtering
  if (!type.empty() && nr.type_bit != 0) {
    bool type_match = false;
    if (r.option == FilterOption::kScript && type == "script") type_match = true;
    if (r.option == FilterOption::kImage && type == "image") type_match = true;
    if (r.option == FilterOption::kStylesheet && type == "stylesheet")
      type_match = true;
    if (r.option == FilterOption::kFont && type == "font") type_match = true;
    if (r.option == FilterOption::kXhr && type == "xhr") type_match = true;
    if (r.option == FilterOption::kThirdParty) {
      // Third-party: src and des domains differ
      std::string src_dom = uri::domainFromHostname(src_hostname);
      std::string des_dom = uri::domainFromHostname(des_hostname);
      type_match = (src_dom != des_dom);
    }
    if (!type_match) return false;
  }

  // Pattern matching
  const std::string& pattern = r.pattern;
  if (r.left_anchored) {
    // ||host^ or |url^ - anchor to start
    if (!uri::isDomainOf(des_hostname, pattern)) return false;
    // Check path part if present
    const size_t slash = pattern.find('/');
    if (slash != std::string::npos) {
      // Path-anchored: would need full URL, not just hostname
      // For now, hostname match is sufficient for ||host^
    }
    return true;
  }

  if (r.right_anchored) {
    // URL ends with pattern
    // Match against hostname + path (we only have hostname here)
    if (des_hostname.size() >= pattern.size() &&
        des_hostname.compare(des_hostname.size() - pattern.size(),
                             pattern.size(), pattern) == 0) {
      return true;
    }
    return false;
  }

  // Substring match
  if (des_hostname.find(pattern) != std::string::npos) return true;

  return false;
}

bool DynamicNetFiltering::shouldBlock(std::string_view src_hostname,
                                       std::string_view des_hostname,
                                       std::string_view type) const {
  // Check global rules first (fastest)
  for (const auto& nr : global_rules_) {
    if (matchRule(nr, src_hostname, des_hostname, type)) {
      blocked_count_.fetch_add(1, std::memory_order_relaxed);
      return true;
    }
  }

  // Check destination-specific rules
  std::vector<std::string> des_matches;
  des_rules_.retrieveSpecifics(des_matches, std::string(des_hostname));
  // Also try parent domains
  std::string h(des_hostname);
  size_t pos = 0;
  while ((pos = h.find('.', pos)) != std::string::npos) {
    std::string parent = h.substr(pos + 1);
    des_rules_.retrieveSpecifics(des_matches, parent);
    pos += 1;
  }
  // Check generics
  des_rules_.retrieveGenerics(des_matches);

  for (const auto& m : des_matches) {
    // Reconstruct a rule from stored pattern
    FilterRule r;
    r.type = FilterType::kNetwork;
    r.pattern = m;
    NetRule nr;
    nr.rule = r;
    nr.type_bit = 0;
    if (matchRule(nr, src_hostname, des_hostname, type)) {
      blocked_count_.fetch_add(1, std::memory_order_relaxed);
      return true;
    }
  }

  return false;
}

}  // namespace ublock
}  // namespace kestrel
