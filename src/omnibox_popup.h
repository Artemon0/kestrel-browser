#pragma once

#include <windows.h>

#include <functional>
#include <string>
#include <vector>

#include "history_store.h"

namespace kestrel {

// Win32 omnibox suggestion dropdown. Linux uses GtkEntryCompletion instead.
class OmniboxPopup {
 public:
  using SelectCallback = std::function<void(const std::string& url)>;

  OmniboxPopup(HINSTANCE instance, HWND parent_hwnd, SelectCallback on_select);
  ~OmniboxPopup();

  void Show(const RECT& anchor_screen_rect,
            const std::vector<SuggestionItem>& items);
  void Hide();
  bool IsVisible() const;

  void MoveSelection(int delta);
  bool HasSelection() const { return selected_index_ >= 0; }
  std::string SelectedUrl() const;

 private:
  static LRESULT CALLBACK WndProc(HWND hwnd,
                                  UINT msg,
                                  WPARAM wparam,
                                  LPARAM lparam);
  void OnPaint();
  void OnMouseMove(int y);
  void OnMouseDown(int y);

  HINSTANCE instance_;
  HWND parent_hwnd_;
  HWND hwnd_ = nullptr;
  HFONT font_ = nullptr;
  HFONT sub_font_ = nullptr;
  SelectCallback on_select_;

  std::vector<SuggestionItem> items_;
  int selected_index_ = -1;
  int hover_index_ = -1;
  int width_ = 400;

  static constexpr int kRowHeight = 36;
  static constexpr int kPadY = 6;
};

}  // namespace kestrel
