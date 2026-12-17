#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace kestrel {

struct SuggestionItem {
  std::string url;
  std::string title;
  bool is_search = false;
};

// Persisted browsing history plus omnibox suggestion logic.
// Uses UTF-8 strings so it works on every platform.
class HistoryStore {
 public:
  void Load();
  void Save() const;
  void RecordVisit(const std::string& url, const std::string& title);

  std::vector<SuggestionItem> Query(const std::string& input,
                                    size_t max_results = 6) const;
  std::string InlineMatch(const std::string& prefix) const;

 private:
  struct Entry {
    std::string url;
    std::string title;
    int visits = 1;
  };

  std::vector<Entry> entries_;
};

}  // namespace kestrel
