#include "cosmetic_filtering.h"

#include <unordered_set>

namespace kestrel {
namespace ublock {

void CosmeticFiltering::reset() {
  specific_filters_.clear();
  generic_filters_.clear();
  accepted_count_.store(0, std::memory_order_relaxed);
}

void CosmeticFiltering::addRule(const FilterRule& rule) {
  if (rule.type != FilterType::kCosmetic) return;

  std::string entry = rule.selector;
  if (rule.cosmetic_domain.empty()) {
    // Generic filter - applies to all hostnames
    generic_filters_.push_back(std::move(entry));
  } else {
    // Specific hostname filter
    specific_filters_.store(rule.cosmetic_domain, std::move(entry));
  }
  accepted_count_.fetch_add(1, std::memory_order_relaxed);
}

std::vector<std::string> CosmeticFiltering::collectSelectors(
    std::string_view hostname) const {
  std::vector<std::string> result;

  // Add generic selectors
  for (const auto& s : generic_filters_) {
    result.push_back(s);
  }

  // Add specific hostname selectors (exact match)
  specific_filters_.retrieveSpecifics(result, std::string(hostname));

  // Add parent domain selectors
  std::string h(hostname);
  size_t pos = 0;
  while ((pos = h.find('.', pos)) != std::string::npos) {
    std::string parent = h.substr(pos + 1);
    specific_filters_.retrieveSpecifics(result, parent);
    pos += 1;
  }

  return result;
}

std::string CosmeticFiltering::getCssForHostname(
    std::string_view hostname) const {
  auto selectors = collectSelectors(hostname);
  if (selectors.empty()) return {};

  std::string css;
  css.reserve(selectors.size() * 32);
  for (const auto& s : selectors) {
    css += s;
    css += "{display:none!important;}";
  }
  return css;
}

std::vector<std::string> CosmeticFiltering::getSelectorsForHostname(
    std::string_view hostname) const {
  return collectSelectors(hostname);
}

}  // namespace ublock
}  // namespace kestrel
