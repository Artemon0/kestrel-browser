#include "omnibox_popup.h"

#include <shlobj.h>
#include <windowsx.h>

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <fstream>

namespace kestrel {
namespace {

std::wstring ToLowerW(std::wstring_view s) {
  std::wstring out(s);
  std::transform(out.begin(), out.end(), out.begin(),
                 [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
  return out;
}

std::wstring StripSchemeForMatch(std::wstring_view url) {
  if (url.starts_with(L"https://")) url.remove_prefix(8);
  else if (url.starts_with(L"http://")) url.remove_prefix(7);
  if (url.starts_with(L"www.")) url.remove_prefix(4);
  return std::wstring(url);
}

const std::vector<std::pair<const wchar_t*, const wchar_t*>>& PopularSites() {
  static const std::vector<std::pair<const wchar_t*, const wchar_t*>> kSites = {
      {L"https://www.google.com/", L"Google"},
      {L"https://www.youtube.com/", L"YouTube"},
      {L"https://github.com/", L"GitHub"},
      {L"https://www.wikipedia.org/", L"Wikipedia"},
      {L"https://duckduckgo.com/", L"DuckDuckGo"},
      {L"https://www.reddit.com/", L"Reddit"},
      {L"https://stackoverflow.com/", L"Stack Overflow"},
      {L"https://www.twitch.tv/", L"Twitch"},
      {L"https://example.com/", L"Example Domain"},
  };
  return kSites;
}

}  // namespace

std::wstring HistoryStore::HistoryFilePath() {
  PWSTR local_app_data = nullptr;
  std::wstring base = L".";
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local_app_data)) &&
      local_app_data != nullptr) {
    base = local_app_data;
    CoTaskMemFree(local_app_data);
  }
  std::filesystem::path dir = std::filesystem::path(base) / L"KestrelBrowser";
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  return (dir / L"history.tsv").wstring();
}

void HistoryStore::Load() {
  entries_.clear();
  std::wifstream in(HistoryFilePath());
  if (!in.is_open()) return;

  std::wstring line;
  while (std::getline(in, line)) {
    const size_t t1 = line.find(L'\t');
    if (t1 == std::wstring::npos) continue;
    const size_t t2 = line.find(L'\t', t1 + 1);
    std::wstring url = line.substr(0, t1);
    std::wstring title = (t2 == std::wstring::npos) ? line.substr(t1 + 1)
                                                    : line.substr(t1 + 1, t2 - t1 - 1);
    int visits = 1;
    if (t2 != std::wstring::npos) {
      visits = std::max(1, _wtoi(line.substr(t2 + 1).c_str()));
    }
    if (!url.empty()) {
      entries_.push_back({std::move(url), std::move(title), visits});
    }
  }
}

void HistoryStore::Save() const {
  std::wofstream out(HistoryFilePath(), std::ios::trunc);
  if (!out.is_open()) return;
  const size_t limit = std::min<size_t>(entries_.size(), 300);
  for (size_t i = 0; i < limit; ++i) {
    const auto& e = entries_[i];
    out << e.url << L'\t' << e.title << L'\t' << e.visits << L'\n';
  }
}

void HistoryStore::RecordVisit(const std::wstring& url, const std::wstring& title) {
  if (url.empty() || url.starts_with(L"about:") || url.starts_with(L"data:")) return;
  for (auto& e : entries_) {
    if (e.url == url) {
      ++e.visits;
      if (!title.empty()) e.title = title;
      return;
    }
  }
  entries_.push_back({url, title.empty() ? url : title, 1});
}

std::wstring HistoryStore::InlineMatch(const std::wstring& prefix) const {
  if (prefix.size() < 2 || prefix.find(L' ') != std::wstring::npos) return {};
  const std::wstring q = ToLowerW(StripSchemeForMatch(prefix));
  if (q.empty()) return {};

  int best_visits = -1;
  std::wstring best_host;

  auto check_candidate = [&](const std::wstring& url, int visits) {
    std::wstring clean = StripSchemeForMatch(url);
    if (ToLowerW(clean).starts_with(q) && visits > best_visits) {
      best_visits = visits;
      // Trim trailing '/' if user didn't type one
      if (clean.back() == L'/' && prefix.find(L'/') == std::wstring::npos) {
        clean.pop_back();
      }
      best_host = std::move(clean);
    }
  };

  for (const auto& e : entries_) check_candidate(e.url, e.visits);
  for (const auto& [url, _] : PopularSites()) check_candidate(url, 0);

  return best_host;
}

std::vector<SuggestionItem> HistoryStore::Query(const std::wstring& input,
                                                size_t max_results) const {
  std::vector<SuggestionItem> results;
  const std::wstring q = ToLowerW(input);
  if (q.empty()) return results;

  struct Scored {
    int score;
    SuggestionItem item;
  };
  std::vector<Scored> scored;

  auto consider = [&](const std::wstring& url, const std::wstring& title, int base_weight) {
    const std::wstring clean = ToLowerW(StripSchemeForMatch(url));
    const std::wstring title_l = ToLowerW(title);
    int score = 0;
    if (clean.starts_with(q)) score = 1000 + base_weight;
    else if (clean.find(q) != std::wstring::npos) score = 500 + base_weight;
    else if (title_l.find(q) != std::wstring::npos) score = 300 + base_weight;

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

  // Always offer DuckDuckGo search or direct navigation as a Chrome-like fallback row
  std::wstring encoded;
  for (wchar_t ch : input) encoded.push_back(ch == L' ' ? L'+' : ch);
  results.push_back(
      {L"https://duckduckgo.com/?q=" + encoded, L"Search DuckDuckGo for \"" + input + L"\"", true});

  return results;
}

// --- OmniboxPopup ---

OmniboxPopup::OmniboxPopup(HINSTANCE instance,
                           HWND parent_hwnd,
                           SelectCallback on_select)
    : instance_(instance),
      parent_hwnd_(parent_hwnd),
      on_select_(std::move(on_select)) {
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = &OmniboxPopup::WndProc;
  wc.hInstance = instance_;
  wc.hCursor = LoadCursor(nullptr, IDC_HAND);
  wc.lpszClassName = L"KestrelOmniboxPopupClass";
  RegisterClassExW(&wc);

  hwnd_ = CreateWindowExW(
      WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
      L"KestrelOmniboxPopupClass", L"", WS_POPUP, 0, 0, 400, 100,
      parent_hwnd_, nullptr, instance_, this);

  font_ = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                      CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
  sub_font_ = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                          CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
}

OmniboxPopup::~OmniboxPopup() {
  if (hwnd_) DestroyWindow(hwnd_);
  if (font_) DeleteObject(font_);
  if (sub_font_) DeleteObject(sub_font_);
}

void OmniboxPopup::Show(const RECT& anchor_screen_rect,
                        const std::vector<SuggestionItem>& items) {
  if (!hwnd_ || items.empty()) {
    Hide();
    return;
  }
  items_ = items;
  selected_index_ = -1;
  hover_index_ = -1;
  width_ = std::max<int>(240, anchor_screen_rect.right - anchor_screen_rect.left);
  const int height = static_cast<int>(items_.size()) * kRowHeight + kPadY * 2;

  SetWindowPos(hwnd_, HWND_TOPMOST, anchor_screen_rect.left,
               anchor_screen_rect.bottom + 2, width_, height,
               SWP_NOACTIVATE | SWP_SHOWWINDOW);
  InvalidateRect(hwnd_, nullptr, FALSE);
}

void OmniboxPopup::Hide() {
  if (hwnd_ && IsWindowVisible(hwnd_)) {
    ShowWindow(hwnd_, SW_HIDE);
  }
  items_.clear();
  selected_index_ = -1;
  hover_index_ = -1;
}

bool OmniboxPopup::IsVisible() const {
  return hwnd_ && IsWindowVisible(hwnd_);
}

void OmniboxPopup::MoveSelection(int delta) {
  if (items_.empty()) return;
  if (selected_index_ < 0) {
    selected_index_ = (delta > 0) ? 0 : static_cast<int>(items_.size()) - 1;
  } else {
    const int n = static_cast<int>(items_.size());
    selected_index_ = (selected_index_ + delta + n) % n;
  }
  InvalidateRect(hwnd_, nullptr, FALSE);
}

std::wstring OmniboxPopup::SelectedUrl() const {
  if (selected_index_ >= 0 && selected_index_ < static_cast<int>(items_.size())) {
    return items_[static_cast<size_t>(selected_index_)].url;
  }
  return {};
}

LRESULT CALLBACK OmniboxPopup::WndProc(HWND hwnd,
                                       UINT msg,
                                       WPARAM wparam,
                                       LPARAM lparam) {
  OmniboxPopup* self = nullptr;
  if (msg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lparam);
    self = static_cast<OmniboxPopup*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    self->hwnd_ = hwnd;
  } else {
    self = reinterpret_cast<OmniboxPopup*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }

  if (self) {
    switch (msg) {
      case WM_PAINT:
        self->OnPaint();
        return 0;
      case WM_MOUSEMOVE:
        self->OnMouseMove(GET_Y_LPARAM(lparam));
        return 0;
      case WM_LBUTTONDOWN:
        self->OnMouseDown(GET_Y_LPARAM(lparam));
        return 0;
      case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
      default:
        break;
    }
  }
  return DefWindowProcW(hwnd, msg, wparam, lparam);
}

void OmniboxPopup::OnPaint() {
  PAINTSTRUCT ps{};
  HDC hdc = BeginPaint(hwnd_, &ps);

  RECT rc{};
  GetClientRect(hwnd_, &rc);

  HDC mem_dc = CreateCompatibleDC(hdc);
  HBITMAP bmp = CreateCompatibleBitmap(hdc, std::max<LONG>(1, rc.right),
                                       std::max<LONG>(1, rc.bottom));
  HGDIOBJ old_bmp = SelectObject(mem_dc, bmp);

  HBRUSH bg_brush = CreateSolidBrush(RGB(41, 42, 45));
  HPEN border_pen = CreatePen(PS_SOLID, 1, RGB(60, 64, 67));
  HGDIOBJ old_brush = SelectObject(mem_dc, bg_brush);
  HGDIOBJ old_pen = SelectObject(mem_dc, border_pen);
  Rectangle(mem_dc, 0, 0, rc.right, rc.bottom);
  SelectObject(mem_dc, old_brush);
  SelectObject(mem_dc, old_pen);
  DeleteObject(bg_brush);
  DeleteObject(border_pen);

  SetBkMode(mem_dc, TRANSPARENT);
  HGDIOBJ old_font = SelectObject(mem_dc, font_);

  for (size_t i = 0; i < items_.size(); ++i) {
    const int idx = static_cast<int>(i);
    const int y = kPadY + idx * kRowHeight;
    RECT row_rc{4, y, rc.right - 4, y + kRowHeight};

    if (idx == selected_index_ || idx == hover_index_) {
      HBRUSH hl = CreateSolidBrush(RGB(60, 64, 67));
      FillRect(mem_dc, &row_rc, hl);
      DeleteObject(hl);
    }

    const auto& item = items_[i];
    RECT icon_rc{12, y, 32, y + kRowHeight};
    SetTextColor(mem_dc, RGB(154, 160, 166));
    DrawTextW(mem_dc, item.is_search ? L"🔍" : L"🌐", -1, &icon_rc,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    RECT text_rc{38, y, rc.right - 12, y + kRowHeight};
    if (item.is_search) {
      SelectObject(mem_dc, font_);
      SetTextColor(mem_dc, RGB(232, 234, 237));
      DrawTextW(mem_dc, item.title.c_str(), -1, &text_rc,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    } else {
      SelectObject(mem_dc, font_);
      SetTextColor(mem_dc, RGB(138, 180, 248));
      std::wstring line = item.url + L"  —  " + item.title;
      DrawTextW(mem_dc, line.c_str(), -1, &text_rc,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
  }

  SelectObject(mem_dc, old_font);
  BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem_dc, 0, 0, SRCCOPY);
  SelectObject(mem_dc, old_bmp);
  DeleteObject(bmp);
  DeleteDC(mem_dc);
  EndPaint(hwnd_, &ps);
}

void OmniboxPopup::OnMouseMove(int y) {
  const int idx = (y - kPadY) / kRowHeight;
  const int next = (idx >= 0 && idx < static_cast<int>(items_.size())) ? idx : -1;
  if (next != hover_index_) {
    hover_index_ = next;
    InvalidateRect(hwnd_, nullptr, FALSE);
  }
}

void OmniboxPopup::OnMouseDown(int y) {
  const int idx = (y - kPadY) / kRowHeight;
  if (idx >= 0 && idx < static_cast<int>(items_.size())) {
    const std::wstring url = items_[static_cast<size_t>(idx)].url;
    Hide();
    if (on_select_) on_select_(url);
  }
}

}  // namespace kestrel
