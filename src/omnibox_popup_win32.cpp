#include "omnibox_popup.h"

#include <windowsx.h>

#include <algorithm>

#include "platform/platform.h"

namespace kestrel {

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
      L"KestrelOmniboxPopupClass", L"", WS_POPUP, 0, 0, 400, 100, parent_hwnd_,
      nullptr, instance_, this);

  font_ = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                      CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
  sub_font_ = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                          CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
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
    selected_index_ =
        (delta > 0) ? 0 : static_cast<int>(items_.size()) - 1;
  } else {
    const int n = static_cast<int>(items_.size());
    selected_index_ = (selected_index_ + delta + n) % n;
  }
  InvalidateRect(hwnd_, nullptr, FALSE);
}

std::string OmniboxPopup::SelectedUrl() const {
  if (selected_index_ >= 0 &&
      selected_index_ < static_cast<int>(items_.size())) {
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
    self = reinterpret_cast<OmniboxPopup*>(
        GetWindowLongPtrW(hwnd, GWLP_USERDATA));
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
      const std::wstring title = platform::Widen(item.title);
      DrawTextW(mem_dc, title.c_str(), -1, &text_rc,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS |
                    DT_NOPREFIX);
    } else {
      SelectObject(mem_dc, font_);
      SetTextColor(mem_dc, RGB(138, 180, 248));
      const std::wstring line =
          platform::Widen(item.url + "  \u2014  " + item.title);
      DrawTextW(mem_dc, line.c_str(), -1, &text_rc,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS |
                    DT_NOPREFIX);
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
  const int next =
      (idx >= 0 && idx < static_cast<int>(items_.size())) ? idx : -1;
  if (next != hover_index_) {
    hover_index_ = next;
    InvalidateRect(hwnd_, nullptr, FALSE);
  }
}

void OmniboxPopup::OnMouseDown(int y) {
  const int idx = (y - kPadY) / kRowHeight;
  if (idx >= 0 && idx < static_cast<int>(items_.size())) {
    const std::string url = items_[static_cast<size_t>(idx)].url;
    Hide();
    if (on_select_) on_select_(url);
  }
}

}  // namespace kestrel
