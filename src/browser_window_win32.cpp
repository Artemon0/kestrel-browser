#include "browser_window.h"

#include <commctrl.h>
#include <dwmapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cstdio>

#include "include/cef_app.h"
#include "omnibox_popup.h"
#include "platform/platform.h"

namespace kestrel {
namespace {

constexpr wchar_t kWindowClassName[] = L"KestrelBrowserWindowClass";
constexpr UINT_PTR kTimerStats = 1;
constexpr UINT_PTR kTimerHibernate = 2;
constexpr int kOmniboxCtrlId = 1001;
constexpr int kIconResourceId = 1;

enum ActionId {
  kActNone = 0,
  kActNewTab = -1,
  kActBack = -2,
  kActForward = -3,
  kActReload = -4,
  kActToggleShield = -5,
  kActActivateTab = -10,
  kActCloseTab = -11,
};

void FillSolidRect(HDC hdc, const RECT& rc, COLORREF color) {
  HBRUSH brush = CreateSolidBrush(color);
  FillRect(hdc, &rc, brush);
  DeleteObject(brush);
}

void DrawRoundedBox(HDC hdc,
                    const RECT& rc,
                    COLORREF fill,
                    COLORREF border,
                    int radius = 14) {
  HBRUSH brush = CreateSolidBrush(fill);
  HPEN pen = CreatePen(PS_SOLID, 1, border);
  HGDIOBJ old_brush = SelectObject(hdc, brush);
  HGDIOBJ old_pen = SelectObject(hdc, pen);
  RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, radius, radius);
  SelectObject(hdc, old_brush);
  SelectObject(hdc, old_pen);
  DeleteObject(brush);
  DeleteObject(pen);
}

}  // namespace

bool BrowserWindow::Create(int width, int height) {
  width_ = width;
  height_ = height;
  history_.Load();

  instance_ = GetModuleHandleW(nullptr);

  HICON icon_big = static_cast<HICON>(LoadImageW(
      instance_, MAKEINTRESOURCEW(kIconResourceId), IMAGE_ICON,
      GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));
  HICON icon_small = static_cast<HICON>(LoadImageW(
      instance_, MAKEINTRESOURCEW(kIconResourceId), IMAGE_ICON,
      GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
      LR_DEFAULTCOLOR));

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.style = CS_HREDRAW | CS_VREDRAW;
  wc.lpfnWndProc = &BrowserWindow::WndProc;
  wc.hInstance = instance_;
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.hIcon = icon_big;
  wc.hIconSm = icon_small;
  wc.lpszClassName = kWindowClassName;
  RegisterClassExW(&wc);

  hwnd_ = CreateWindowExW(
      0, kWindowClassName, L"Kestrel", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
      CW_USEDEFAULT, CW_USEDEFAULT, width, height, nullptr, nullptr, instance_,
      this);
  if (!hwnd_) return false;

  if (icon_big) {
    SendMessageW(hwnd_, WM_SETICON, ICON_BIG,
                 reinterpret_cast<LPARAM>(icon_big));
  }
  if (icon_small) {
    SendMessageW(hwnd_, WM_SETICON, ICON_SMALL,
                 reinterpret_cast<LPARAM>(icon_small));
  }

  BOOL dark_mode = TRUE;
  DwmSetWindowAttribute(hwnd_, 20, &dark_mode, sizeof(dark_mode));

  ShowWindow(hwnd_, SW_SHOW);
  UpdateWindow(hwnd_);

  if (tab_engine_) {
    tab_engine_->CreateTab(kHomeUrl);
    UpdateRamMetrics();
  }
  return true;
}

void BrowserWindow::DestroyPlatformUi() {
  if (popup_) {
    popup_->Hide();
    popup_.reset();
  }
  if (omnibox_bg_brush_) {
    DeleteObject(omnibox_bg_brush_);
    omnibox_bg_brush_ = nullptr;
  }
  if (ui_font_) {
    DeleteObject(ui_font_);
    ui_font_ = nullptr;
  }
  if (mono_font_) {
    DeleteObject(mono_font_);
    mono_font_ = nullptr;
  }
  if (hwnd_ && IsWindow(hwnd_)) {
    DestroyWindow(hwnd_);
  }
  hwnd_ = nullptr;
  omnibox_ = nullptr;
}

void BrowserWindow::NotifyUiChanged() {
  if (!hwnd_) return;
  RECT top{0, 0, width_, kChromeHeight};
  InvalidateRect(hwnd_, &top, FALSE);
}

void BrowserWindow::LayoutContent() {
  if (tab_engine_) tab_engine_->LayoutActiveTab();
}

platform::ContentArea BrowserWindow::GetContentArea() const {
  platform::ContentArea area;
  if (!hwnd_) return area;
  RECT rc{};
  GetClientRect(hwnd_, &rc);
  const int top = std::min<LONG>(rc.bottom, kChromeHeight);
  area.parent = hwnd_;
  area.x = rc.left;
  area.y = top;
  area.width = std::max<LONG>(1, rc.right - rc.left);
  area.height = std::max<LONG>(1, rc.bottom - top);
  return area;
}

void BrowserWindow::RequestClose() {
  if (hwnd_) PostMessageW(hwnd_, WM_CLOSE, 0, 0);
}

void BrowserWindow::SyncOmniboxWithActiveTab() {
  if (!omnibox_ || !tab_engine_ || GetFocus() == omnibox_) return;
  if (const TabInfo* active = tab_engine_->ActiveTab()) {
    suppress_omnibox_change_ = true;
    const std::wstring wide = platform::Widen(active->url);
    SetWindowTextW(omnibox_, wide.c_str());
    suppress_omnibox_change_ = false;
  }
}

LRESULT CALLBACK BrowserWindow::WndProc(HWND hwnd,
                                        UINT msg,
                                        WPARAM wparam,
                                        LPARAM lparam) {
  BrowserWindow* self = nullptr;
  if (msg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lparam);
    self = static_cast<BrowserWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                      reinterpret_cast<LONG_PTR>(self));
    self->hwnd_ = hwnd;
  } else {
    self = reinterpret_cast<BrowserWindow*>(
        GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }

  if (self) {
    return self->HandleMessage(msg, wparam, lparam);
  }
  return DefWindowProcW(hwnd, msg, wparam, lparam);
}

LRESULT CALLBACK BrowserWindow::OmniboxProc(HWND hwnd,
                                            UINT msg,
                                            WPARAM wparam,
                                            LPARAM lparam,
                                            UINT_PTR /*subclass_id*/,
                                            DWORD_PTR ref_data) {
  auto* self = reinterpret_cast<BrowserWindow*>(ref_data);
  if (!self) return DefSubclassProc(hwnd, msg, wparam, lparam);

  if (msg == WM_SETFOCUS) {
    self->omnibox_focused_ = true;
    SendMessageW(hwnd, EM_SETSEL, 0, -1);
    RECT top{0, 0, self->width_, kChromeHeight};
    InvalidateRect(self->hwnd_, &top, FALSE);
  } else if (msg == WM_KILLFOCUS) {
    self->omnibox_focused_ = false;
    if (self->popup_) self->popup_->Hide();
    RECT top{0, 0, self->width_, kChromeHeight};
    InvalidateRect(self->hwnd_, &top, FALSE);
  } else if (msg == WM_KEYDOWN) {
    self->last_key_backspace_ = (wparam == VK_BACK || wparam == VK_DELETE);

    const bool popup_visible = self->popup_ && self->popup_->IsVisible();
    auto select_suggestion = [&]() {
      const std::string url = self->popup_->SelectedUrl();
      if (url.empty()) return;
      self->suppress_omnibox_change_ = true;
      const std::wstring wide = platform::Widen(url);
      SetWindowTextW(hwnd, wide.c_str());
      SendMessageW(hwnd, EM_SETSEL, static_cast<WPARAM>(wide.size()),
                   static_cast<LPARAM>(wide.size()));
      self->suppress_omnibox_change_ = false;
    };

    if (wparam == VK_DOWN && popup_visible) {
      self->popup_->MoveSelection(1);
      select_suggestion();
      return 0;
    }
    if (wparam == VK_UP && popup_visible) {
      self->popup_->MoveSelection(-1);
      select_suggestion();
      return 0;
    }
    if (wparam == VK_ESCAPE && popup_visible) {
      self->popup_->Hide();
      return 0;
    }
    if (wparam == VK_RETURN) {
      std::string target;
      if (popup_visible && self->popup_->HasSelection()) {
        target = self->popup_->SelectedUrl();
      } else {
        const int len = GetWindowTextLengthW(hwnd);
        std::wstring wide(static_cast<size_t>(len), L'\0');
        if (len > 0) {
          GetWindowTextW(hwnd, wide.data(), len + 1);
          target = platform::Narrow(wide);
        }
      }
      if (self->popup_) self->popup_->Hide();
      if (self->tab_engine_ && !target.empty()) {
        self->tab_engine_->NavigateActive(target);
        SetFocus(self->hwnd_);
      }
      return 0;
    }
  } else if (msg == WM_CHAR && wparam == VK_RETURN) {
    return 0;
  }

  return DefSubclassProc(hwnd, msg, wparam, lparam);
}

LRESULT BrowserWindow::HandleMessage(UINT msg, WPARAM wparam, LPARAM lparam) {
  switch (msg) {
    case WM_CREATE:
      OnCreate();
      return 0;

    case WM_SIZE:
      if (popup_) popup_->Hide();
      OnSize(LOWORD(lparam), HIWORD(lparam));
      return 0;

    case WM_MOVE:
      if (popup_) popup_->Hide();
      return 0;

    case WM_PAINT:
      OnPaint();
      return 0;

    case WM_MOUSEMOVE:
      OnMouseMove(GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam));
      return 0;

    case WM_MOUSELEAVE:
      tracking_mouse_ = false;
      hover_pt_ = {-1, -1};
      InvalidateRect(hwnd_, nullptr, FALSE);
      return 0;

    case WM_LBUTTONDOWN:
      if (popup_) popup_->Hide();
      OnMouseDown(GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam), false);
      return 0;

    case WM_MBUTTONDOWN:
      OnMouseDown(GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam), true);
      return 0;

    case WM_COMMAND:
      if (LOWORD(wparam) == kOmniboxCtrlId && HIWORD(wparam) == EN_CHANGE &&
          !suppress_omnibox_change_) {
        OnOmniboxTextChanged(!last_key_backspace_);
      }
      return 0;

    case WM_KEYDOWN: {
      const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
      const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
      if (ctrl && wparam == 'T' && tab_engine_) {
        NewTab();
        return 0;
      }
      if (ctrl && wparam == 'W' && tab_engine_) {
        CloseTab(tab_engine_->ActiveTabId());
        return 0;
      }
      if ((ctrl && wparam == 'L') || (alt && wparam == 'D')) {
        if (omnibox_) SetFocus(omnibox_);
        return 0;
      }
      if (wparam == VK_F5 || (ctrl && wparam == 'R')) {
        Reload();
        return 0;
      }
      if (alt && wparam == VK_LEFT) {
        GoBack();
        return 0;
      }
      if (alt && wparam == VK_RIGHT) {
        GoForward();
        return 0;
      }
      break;
    }

    case WM_TIMER:
      OnTimer(wparam);
      return 0;

    case WM_CTLCOLOREDIT: {
      HDC hdc = reinterpret_cast<HDC>(wparam);
      SetTextColor(hdc, RGB(232, 234, 237));
      SetBkColor(hdc, RGB(32, 33, 36));
      return reinterpret_cast<LRESULT>(omnibox_bg_brush_);
    }

    case WM_CLOSE:
      if (popup_) popup_->Hide();
      if (tab_engine_ && tab_engine_->HasOpenBrowsers() && !destroying_) {
        tab_engine_->CloseAllBrowsers(false);
        return 0;
      }
      DestroyWindow(hwnd_);
      return 0;

    case WM_DESTROY:
      destroying_ = true;
      KillTimer(hwnd_, kTimerStats);
      KillTimer(hwnd_, kTimerHibernate);
      CefQuitMessageLoop();
      PostQuitMessage(0);
      return 0;

    default:
      break;
  }
  return DefWindowProcW(hwnd_, msg, wparam, lparam);
}

void BrowserWindow::OnCreate() {
  ui_font_ = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                         DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                         CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                         DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
  mono_font_ = CreateFontW(-11, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                           CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           FIXED_PITCH | FF_MODERN, L"Consolas");
  omnibox_bg_brush_ = CreateSolidBrush(RGB(32, 33, 36));

  omnibox_ = CreateWindowExW(
      0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | ES_LEFT, 132,
      kTabStripHeight + 11, 580, 20, hwnd_,
      reinterpret_cast<HMENU>(static_cast<INT_PTR>(kOmniboxCtrlId)), instance_,
      nullptr);
  SendMessageW(omnibox_, WM_SETFONT, reinterpret_cast<WPARAM>(ui_font_), TRUE);
  SetWindowSubclass(omnibox_, &BrowserWindow::OmniboxProc, 1,
                    reinterpret_cast<DWORD_PTR>(this));

  popup_ = std::make_unique<OmniboxPopup>(
      instance_, hwnd_, [this](const std::string& url) {
        if (tab_engine_) {
          tab_engine_->NavigateActive(url);
          SetFocus(hwnd_);
        }
      });

  InitTabEngine();

  SetTimer(hwnd_, kTimerStats, 2000, nullptr);
  SetTimer(hwnd_, kTimerHibernate, 60000, nullptr);
}

void BrowserWindow::OnSize(int width, int height) {
  width_ = width;
  height_ = height;

  const int left_controls = 132;
  const int right_controls = 252;
  const int omni_w = std::max(120, width - left_controls - right_controls);
  if (omnibox_) {
    MoveWindow(omnibox_, left_controls, kTabStripHeight + 11, omni_w, 20, TRUE);
  }
  LayoutContent();
  NotifyUiChanged();
}

void BrowserWindow::OnPaint() {
  PAINTSTRUCT ps{};
  HDC hdc = BeginPaint(hwnd_, &ps);

  RECT client{};
  GetClientRect(hwnd_, &client);

  HDC mem_dc = CreateCompatibleDC(hdc);
  HBITMAP bmp =
      CreateCompatibleBitmap(hdc, std::max<LONG>(1, client.right), kChromeHeight);
  HGDIOBJ old_bmp = SelectObject(mem_dc, bmp);

  hit_buttons_.clear();

  // Chrome Dark palette: #202124 tab strip, #35363a active tab & toolbar.
  FillSolidRect(mem_dc, RECT{0, 0, client.right, kTabStripHeight},
                RGB(32, 33, 36));
  FillSolidRect(mem_dc, RECT{0, kTabStripHeight, client.right, kChromeHeight},
                RGB(53, 54, 58));
  FillSolidRect(mem_dc, RECT{0, kChromeHeight - 1, client.right, kChromeHeight},
                RGB(60, 64, 67));

  SetBkMode(mem_dc, TRANSPARENT);
  HGDIOBJ old_font = SelectObject(mem_dc, ui_font_);

  // 1. Chrome-style tab strip (active tab merges seamlessly into toolbar).
  int tx = 8;
  const int max_tabs_right =
      std::max(100, static_cast<int>(client.right) - 44);
  if (tab_engine_) {
    const auto& tabs = tab_engine_->Tabs();
    const int active_id = tab_engine_->ActiveTabId();
    const int count = std::max(1, static_cast<int>(tabs.size()));
    const int avail = std::max(80, max_tabs_right - 8);
    const int tab_w =
        std::clamp((avail - (count - 1) * 2) / count, 90, 230);

    for (const auto& tab : tabs) {
      if (tx + tab_w > max_tabs_right) break;
      const bool active = (tab.id == active_id);
      RECT trc{tx, 6, tx + tab_w,
               active ? kTabStripHeight + 10 : kTabStripHeight - 3};
      const bool hovered = !active && PtInRect(&trc, hover_pt_);
      COLORREF bg = active ? RGB(53, 54, 58)
                           : (hovered ? RGB(47, 48, 52) : RGB(32, 33, 36));
      COLORREF fg = active ? RGB(232, 234, 237)
                           : (tab.suspended ? RGB(128, 134, 139)
                                            : RGB(154, 160, 166));
      DrawRoundedBox(mem_dc, trc, bg, bg, 14);
      if (active) {
        // Flatten bottom corners so active tab blends into toolbar.
        FillSolidRect(mem_dc,
                      RECT{trc.left, kTabStripHeight - 6, trc.right,
                           kTabStripHeight},
                      RGB(53, 54, 58));
      }

      RECT text_rc{trc.left + 12, trc.top, trc.right - 26, kTabStripHeight};
      SetTextColor(mem_dc, fg);
      std::string label = tab.title.empty() ? tab.url : tab.title;
      if (tab.suspended) label = "[Zzz] " + label;
      const std::wstring wide_label = platform::Widen(label);
      DrawTextW(mem_dc, wide_label.c_str(), -1, &text_rc,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS |
                    DT_NOPREFIX);

      RECT close_rc{trc.right - 22, trc.top + 6, trc.right - 6,
                    kTabStripHeight - 6};
      if (PtInRect(&close_rc, hover_pt_)) {
        DrawRoundedBox(mem_dc, close_rc, RGB(71, 73, 77), RGB(71, 73, 77), 16);
      }
      SetTextColor(mem_dc, RGB(154, 160, 166));
      DrawTextW(mem_dc, L"\u00D7", -1, &close_rc,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE);

      hit_buttons_.push_back({close_rc, kActCloseTab, tab.id});
      hit_buttons_.push_back({trc, kActActivateTab, tab.id});
      tx += tab_w + 2;
    }
  }

  RECT new_tab_rc{tx + 4, 8, tx + 30, kTabStripHeight - 4};
  if (PtInRect(&new_tab_rc, hover_pt_)) {
    DrawRoundedBox(mem_dc, new_tab_rc, RGB(53, 54, 58), RGB(53, 54, 58), 26);
  }
  SetTextColor(mem_dc, RGB(232, 234, 237));
  DrawTextW(mem_dc, L"+", -1, &new_tab_rc,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  hit_buttons_.push_back({new_tab_rc, kActNewTab, 0});

  // 2. Chrome-style toolbar.
  const int ty = kTabStripHeight + 6;
  const TabInfo* active_tab = tab_engine_ ? tab_engine_->ActiveTab() : nullptr;
  auto draw_nav_btn = [&](int x, int w, const wchar_t* text, int action,
                          bool enabled) {
    RECT rc{x, ty, x + w, ty + 28};
    if (enabled && PtInRect(&rc, hover_pt_)) {
      DrawRoundedBox(mem_dc, rc, RGB(71, 73, 77), RGB(71, 73, 77), 28);
    }
    SetTextColor(mem_dc, enabled ? RGB(232, 234, 237) : RGB(106, 110, 115));
    DrawTextW(mem_dc, text, -1, &rc,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    hit_buttons_.push_back({rc, action, 0});
  };

  draw_nav_btn(8, 28, L"\u2190", kActBack, active_tab && active_tab->can_go_back);
  draw_nav_btn(38, 28, L"\u2192", kActForward,
               active_tab && active_tab->can_go_forward);
  draw_nav_btn(68, 28,
               (active_tab && active_tab->is_loading) ? L"\u2715" : L"\u21BB",
               kActReload, true);

  // Pill omnibox with lock icon + Chrome focus ring.
  const int omni_left = 104;
  const int omni_right =
      std::max(omni_left + 120, static_cast<int>(client.right) - 244);
  RECT omni_box{omni_left, ty, omni_right, ty + 28};
  DrawRoundedBox(mem_dc, omni_box, RGB(32, 33, 36),
                 omnibox_focused_ ? RGB(138, 180, 248) : RGB(60, 64, 67), 28);

  const bool is_https = active_tab && active_tab->url.starts_with("https://");
  RECT lock_rc{omni_left + 8, ty, omni_left + 26, ty + 28};
  SetTextColor(mem_dc,
               is_https ? RGB(129, 201, 149) : RGB(154, 160, 166));
  DrawTextW(mem_dc, is_https ? L"🔒" : L"🌐", -1, &lock_rc,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE);

  // Shield pill.
  const bool shield_on = this->shield_on();
  const uint64_t blocked = blocked_count();
  wchar_t shield_buf[64];
  if (shield_on) {
    swprintf_s(shield_buf, L"Shield: ON (%llu)",
               static_cast<unsigned long long>(blocked));
  } else {
    swprintf_s(shield_buf, L"Shield: OFF");
  }
  const int shield_x = omni_right + 8;
  RECT shield_rc{shield_x, ty, shield_x + 112, ty + 28};
  DrawRoundedBox(mem_dc, shield_rc,
                 shield_on ? RGB(26, 115, 232) : RGB(41, 42, 45),
                 shield_on ? RGB(26, 115, 232) : RGB(60, 64, 67), 16);
  SetTextColor(mem_dc, RGB(255, 255, 255));
  DrawTextW(mem_dc, shield_buf, -1, &shield_rc,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  hit_buttons_.push_back({shield_rc, kActToggleShield, 0});

  // RAM readout.
  SelectObject(mem_dc, mono_font_);
  RECT ram_rc{shield_x + 118, ty, static_cast<int>(client.right) - 8,
              ty + 28};
  SetTextColor(mem_dc, RGB(154, 160, 166));
  const std::wstring ram_wide = platform::Widen(ram_text_);
  DrawTextW(mem_dc, ram_wide.c_str(), -1, &ram_rc,
            DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

  SelectObject(mem_dc, old_font);

  BitBlt(hdc, 0, 0, client.right, kChromeHeight, mem_dc, 0, 0, SRCCOPY);
  SelectObject(mem_dc, old_bmp);
  DeleteObject(bmp);
  DeleteDC(mem_dc);

  EndPaint(hwnd_, &ps);
}

void BrowserWindow::OnMouseMove(int x, int y) {
  if (!tracking_mouse_) {
    TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
    TrackMouseEvent(&tme);
    tracking_mouse_ = true;
  }
  hover_pt_ = {x, y};
  NotifyUiChanged();
}

void BrowserWindow::OnMouseDown(int x, int y, bool middle_button) {
  POINT pt{x, y};
  for (const auto& btn : hit_buttons_) {
    if (!PtInRect(&btn.rect, pt)) continue;

    if (middle_button) {
      if (btn.action == kActActivateTab && tab_engine_) {
        CloseTab(btn.tab_id);
      }
      return;
    }
    switch (btn.action) {
      case kActNewTab:
        NewTab();
        return;
      case kActBack:
        GoBack();
        return;
      case kActForward:
        GoForward();
        return;
      case kActReload:
        Reload();
        return;
      case kActToggleShield:
        ToggleShield();
        return;
      case kActCloseTab:
        CloseTab(btn.tab_id);
        return;
      case kActActivateTab:
        ActivateTab(btn.tab_id);
        return;
      default:
        return;
    }
  }
}

void BrowserWindow::OnTimer(UINT_PTR timer_id) {
  if (timer_id == kTimerStats) {
    UpdateRamMetrics();
    NotifyUiChanged();
  } else if (timer_id == kTimerHibernate && tab_engine_) {
    tab_engine_->SuspendIdleTabs(60000);
  }
}

RECT BrowserWindow::GetOmniboxPillScreenRect() const {
  const int omni_left = 104;
  const int omni_right = std::max(omni_left + 120, width_ - 244);
  const int ty = kTabStripHeight + 6;
  POINT tl{omni_left, ty};
  POINT br{omni_right, ty + 28};
  ClientToScreen(hwnd_, &tl);
  ClientToScreen(hwnd_, &br);
  return RECT{tl.x, tl.y, br.x, br.y};
}

void BrowserWindow::OnOmniboxTextChanged(bool allow_inline_autocomplete) {
  if (!omnibox_ || !omnibox_focused_) return;
  const int len = GetWindowTextLengthW(omnibox_);
  std::wstring wide(static_cast<size_t>(len), L'\0');
  if (len > 0) GetWindowTextW(omnibox_, wide.data(), len + 1);
  const std::string text = platform::Narrow(wide);

  if (text.empty()) {
    if (popup_) popup_->Hide();
    return;
  }

  if (allow_inline_autocomplete) {
    DWORD sel_start = 0;
    DWORD sel_end = 0;
    SendMessageW(omnibox_, EM_GETSEL, reinterpret_cast<WPARAM>(&sel_start),
                 reinterpret_cast<LPARAM>(&sel_end));
    if (sel_start == static_cast<DWORD>(len) &&
        sel_end == static_cast<DWORD>(len)) {
      const std::string match = history_.InlineMatch(text);
      if (!match.empty() && match.size() > text.size()) {
        suppress_omnibox_change_ = true;
        const std::wstring wide_match = platform::Widen(match);
        SetWindowTextW(omnibox_, wide_match.c_str());
        SendMessageW(omnibox_, EM_SETSEL,
                     static_cast<WPARAM>(text.size()),
                     static_cast<LPARAM>(wide_match.size()));
        suppress_omnibox_change_ = false;
        UpdatePopupForText(text);
        return;
      }
    }
  }

  UpdatePopupForText(text);
}

void BrowserWindow::UpdatePopupForText(const std::string& text) {
  if (!popup_) return;
  const auto items = history_.Query(text, 6);
  if (items.empty()) {
    popup_->Hide();
  } else {
    popup_->Show(GetOmniboxPillScreenRect(), items);
  }
}

}  // namespace kestrel
