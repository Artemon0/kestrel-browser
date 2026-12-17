#include "history_store.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <utility>

#include "platform/platform.h"

namespace kestrel {
namespace {

std::string ToLower(std::string_view s) {
  std::string out(s);
  std::transform(out.begin(), out.end(), out.begin(),
                 [](unsigned char c) {
                   return static_cast<char>(std::tolower(c));
                 });
  return out;
}

std::string StripSchemeForMatch(std::string_view url) {
  if (url.starts_with("https://")) url.remove_prefix(8);
  else if (url.starts_with("http://")) url.remove_prefix(7);
  if (url.starts_with("www.")) url.remove_prefix(4);
  return std::string(url);
}

const std::vector<std::pair<const char*, const char*>>& PopularSites() {
  static const std::vector<std::pair<const char*, const char*>> kSites = {
      {"https://www.google.com/", "Google"},
      {"https://www.youtube.com/", "YouTube"},
      {"https://github.com/", "GitHub"},
      {"https://www.wikipedia.org/", "Wikipedia"},
      {"https://duckduckgo.com/", "DuckDuckGo"},
      {"https://www.reddit.com/", "Reddit"},
      {"https://stackoverflow.com/", "Stack Overflow"},
      {"https://www.twitch.tv/", "Twitch"},
      {"https://example.com/", "Example Domain"},
  };
  return kSites;
}

}  // namespace

void HistoryStore::Load() {
  entries_.clear();
  std::ifstream in(platform::HistoryFilePath());
  if (!in.is_open()) return;

  std::string line;
  while (std::getline(in, line)) {
    const size_t t1 = line.find('\t');
    if (t1 == std::string::npos) continue;
    const size_t t2 = line.find('\t', t1 + 1);
    std::string url = line.substr(0, t1);
    std::string title = (t2 == std::string::npos)
                            ? line.substr(t1 + 1)
                            : line.substr(t1 + 1, t2 - t1 - 1);
    int visits = 1;
    if (t2 != std::string::npos) {
      visits = std::max(1, std::atoi(line.substr(t2 + 1).c_str()));
    }
    if (!url.empty()) {
      entries_.push_back({std::move(url), std::move(title), visits});
    }
  }
}

void HistoryStore::Save() const {
  std::ofstream out(platform::HistoryFilePath(), std::ios::trunc);
  if (!out.is_open()) return;
  const size_t limit = std::min<size_t>(entries_.size(), 300);
  for (size_t i = 0; i < limit; ++i) {
    const auto& e = entries_[i];
    out << e.url << '\t' << e.title << '\t' << e.visits << '\n';
  }
}

void HistoryStore::RecordVisit(const std::string& url, const std::string& title) {
  if (url.empty() || url.starts_with("about:") || url.starts_with("data:")) return;
  for (auto& e : entries_) {
    if (e.url == url) {
      ++e.visits;
      if (!title.empty()) e.title = title;
      return;
    }
  }
  entries_.push_back({url, title.empty() ? url : title, 1});
}

std::string HistoryStore::InlineMatch(const std::string& prefix) const {
  if (prefix.size() < 2 || prefix.find(' ') != std::string::npos) return {};
  const std::string q = ToLower(StripSchemeForMatch(prefix));
  if (q.empty()) return {};

  int best_visits = -1;
  std::string best_host;

  auto check_candidate = [&](const std::string& url, int visits) {
    std::string clean = StripSchemeForMatch(url);
    if (ToLower(clean).starts_with(q) && visits > best_visits) {
      best_visits = visits;
      // Trim trailing '/' if the user did not type one.
      if (!clean.empty() && clean.back() == '/' &&
          prefix.find('/') == std::string::npos) {
        clean.pop_back();
      }
      best_host = std::move(clean);
    }
  };

  for (const auto& e : entries_) check_candidate(e.url, e.visits);
  for (const auto& [url, _] : PopularSites()) check_candidate(url, 0);

  return best_host;
}

std::vector<SuggestionItem> HistoryStore::Query(const std::string& input,
                                                size_t max_results) const {
  std::vector<SuggestionItem> results;
  const std::string q = ToLower(input);
  if (q.empty()) return results;

  struct Scored {
    int score;
    SuggestionItem item;
  };
  std::vector<Scored> scored;

  auto consider = [&](const std::string& url, const std::string& title,
                      int base_weight) {
    const std::string clean = ToLower(StripSchemeForMatch(url));
    const std::string title_l = ToLower(title);
    int score = 0;
    if (clean.starts_with(q)) score = 1000 + base_weight;
    else if (clean.find(q) != std::string::npos) score = 500 + base_weight;
    else if (title_l.find(q) != std::string::npos) score = 300 + base_weight;

    if (score > 0) {
      for (const auto& s : scored) {
        if (s.item.url == url) return;
      }
      scored.push_back({score, SuggestionItem{url, title, false}});
    }
  };

  for (const auto& e : entries_) consider(e.url, e.title, e.visits * 10);
  for (const auto& [url, title] : PopularSites()) consider(url, title, 5);

  std::sort(scored.begin(), scored.end(),
            [](const Scored& a, const Scored& b) { return a.score > b.score; });

  for (size_t i = 0; i < scored.size() && results.size() + 1 < max_results; ++i) {
    results.push_back(std::move(scored[i].item));
  }

  // Always offer a DuckDuckGo search row as a Chrome-like fallback.
  std::string encoded;
  for (char ch : input) encoded.push_back(ch == ' ' ? '+' : ch);
  results.push_back(
      {"https://duckduckgo.com/?q=" + encoded,
       "Search DuckDuckGo for \"" + input + "\"", true});

  return results;
}

}  // namespace kestrel
