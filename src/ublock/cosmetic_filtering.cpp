#include "cosmetic_filtering.h"

#include <unordered_set>
#include <sstream>

namespace kestrel {
namespace ublock {

void CosmeticFiltering::reset() {
  specific_filters_.clear();
  generic_filters_.clear();
  specific_scriptlets_.clear();
  generic_scriptlets_.clear();
  accepted_count_.store(0, std::memory_order_relaxed);
}

void CosmeticFiltering::addRule(const FilterRule& rule) {
  if (rule.type != FilterType::kCosmetic && rule.type != FilterType::kScriptlet) return;

  if (rule.type == FilterType::kScriptlet) {
    // Scriptlet filter
    ScriptletEntry entry;
    entry.name = rule.scriptlet_name;
    entry.args = rule.scriptlet_args;
    entry.is_exception = rule.is_exception;

    if (rule.cosmetic_domain.empty()) {
      // Generic scriptlet - applies to all hostnames
      generic_scriptlets_.push_back(std::move(entry));
    } else {
      // Specific hostname scriptlet
      // We need to serialize the scriptlet to store in the DB
      std::stringstream ss;
      ss << rule.scriptlet_name;
      for (const auto& arg : rule.scriptlet_args) {
        ss << "|" << arg;
      }
      ss << "|" << (rule.is_exception ? "1" : "0");
      specific_scriptlets_.store(rule.cosmetic_domain, ss.str());
    }
  } else {
    // Regular cosmetic filter
    std::string entry = rule.selector;
    if (rule.is_exception) {
      entry = "@@" + entry;
    }

    if (rule.cosmetic_domain.empty()) {
      // Generic filter - applies to all hostnames
      generic_filters_.push_back(std::move(entry));
    } else {
      // Specific hostname filter
      specific_filters_.store(rule.cosmetic_domain, std::move(entry));
    }
  }
  accepted_count_.fetch_add(1, std::memory_order_relaxed);
}

std::vector<std::string> CosmeticFiltering::collectSelectors(std::string_view hostname) const {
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

std::string CosmeticFiltering::getCssForHostname(std::string_view hostname) const {
  auto selectors = collectSelectors(hostname);
  if (selectors.empty()) return {};

  std::string css;
  css.reserve(selectors.size() * 32);
  for (const auto& s : selectors) {
    // Skip exception filters in CSS output
    if (s.starts_with("@@")) continue;
    css += s;
    css += "{display:none!important;}";
  }
  return css;
}

std::vector<std::string> CosmeticFiltering::getSelectorsForHostname(
    std::string_view hostname) const {
  return collectSelectors(hostname);
}

std::vector<CosmeticFiltering::ScriptletInfo> CosmeticFiltering::getScriptletsForHostname(
    std::string_view hostname) const {
  std::vector<ScriptletInfo> result;

  // Add generic scriptlets
  for (const auto& s : generic_scriptlets_) {
    ScriptletInfo info;
    info.name = s.name;
    info.args = s.args;
    info.is_exception = s.is_exception;
    info.domain = "";  // Generic
    result.push_back(std::move(info));
  }

  // Add specific hostname scriptlets (exact match)
  std::vector<std::string> scriptlet_strings;
  specific_scriptlets_.retrieveSpecifics(scriptlet_strings, std::string(hostname));

  // Add parent domain scriptlets
  std::string h(hostname);
  size_t pos = 0;
  while ((pos = h.find('.', pos)) != std::string::npos) {
    std::string parent = h.substr(pos + 1);
    specific_scriptlets_.retrieveSpecifics(scriptlet_strings, parent);
    pos += 1;
  }

  // Parse stored scriptlet strings
  for (const auto& str : scriptlet_strings) {
    // Format: name|arg1|arg2|...|is_exception
    std::stringstream ss(str);
    std::string part;
    ScriptletInfo info;
    bool first = true;
    while (std::getline(ss, part, '|')) {
      if (first) {
        info.name = part;
        first = false;
      } else if (part == "0" || part == "1") {
        info.is_exception = (part == "1");
      } else {
        info.args.push_back(part);
      }
    }
    info.domain = std::string(hostname);
    result.push_back(std::move(info));
  }

  return result;
}

}  // namespace ublock
}  // namespace kestrel