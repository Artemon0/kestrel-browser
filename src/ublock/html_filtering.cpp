#include "html_filtering.h"

#include <unordered_set>

namespace kestrel {
namespace ublock {

void HtmlFiltering::reset() {
  filter_db_.clear();
}

void HtmlFiltering::addRule(const FilterRule& rule) {
  if (rule.type != FilterType::kCosmetic && rule.type != FilterType::kHtml)
    return;

  if (rule.cosmetic_domain.empty()) {
    filter_db_.store("*", rule.selector);
  } else {
    filter_db_.store(rule.cosmetic_domain, rule.selector);
  }
}

std::vector<std::string> HtmlFiltering::getSelectorsForHostname(
    std::string_view hostname) const {
  std::vector<std::string> result;

  // Generic (*) selectors
  filter_db_.retrieveGenerics(result);

  // Hostname-specific selectors
  filter_db_.retrieveSpecifics(result, std::string(hostname));

  // Parent domain selectors
  std::string h(hostname);
  size_t pos = 0;
  while ((pos = h.find('.', pos)) != std::string::npos) {
    std::string parent = h.substr(pos + 1);
    filter_db_.retrieveSpecifics(result, parent);
    pos += 1;
  }

  // Deduplicate
  std::unordered_set<std::string> seen;
  std::vector<std::string> deduped;
  for (const auto& s : result) {
    if (seen.insert(s).second) {
      deduped.push_back(s);
    }
  }
  return deduped;
}

}  // namespace ublock
}  // namespace kestrel
