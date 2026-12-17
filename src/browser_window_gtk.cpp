#include "browser_window.h"

#include <gdk/gdkx.h>
#include <X11/Xlib.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "include/cef_app.h"

namespace kestrel {
namespace {

constexpr int kTabStripHeight = 38;

std::string MakeTabLabel(const TabInfo& tab) {
  std::string label = tab.title.empty() ? tab.url : tab.title;
  if (tab.suspended) label = "[Zzz] " + label;
  if (label.empty()) label = "New Tab";
  return label;
}

}  // namespace

// GTK signal callbacks. Nested in BrowserWindow so they can access its
// private state directly.
struct BrowserWindow::GtkCallbacks {
  static void OnBackClicked(GtkButton*, gpointer data) {
    static_cast<BrowserWindow*>(data)->GoBack();
  }
  static void OnForwardClicked(GtkButton*, gpointer data) {
    static_cast<BrowserWindow*>(data)->GoForward();
  }
  static void OnReloadClicked(GtkButton*, gpointer data) {
    static_cast<BrowserWindow*>(data)->Reload();
  }
  static void OnShieldClicked(GtkButton*, gpointer data) {
    static_cast<BrowserWindow*>(data)->ToggleShield();
  }
  static void OnNewTabClicked(GtkButton*, gpointer data) {
    static_cast<BrowserWindow*>(data)->NewTab();
  }
  static void OnTabClicked(GtkButton* button, gpointer data) {
    auto* self = static_cast<BrowserWindow*>(data);
    const int id = GPOINTER_TO_INT(
        g_object_get_data(G_OBJECT(button), "kestrel-tab-id"));
    self->ActivateTab(id);
  }
  static void OnTabCloseClicked(GtkButton* button, gpointer data) {
    auto* self = static_cast<BrowserWindow*>(data);
    const int id = GPOINTER_TO_INT(
        g_object_get_data(G_OBJECT(button), "kestrel-tab-id"));
    self->CloseTab(id);
  }
  static gboolean OnTabButtonPress(GtkWidget* widget,
                                   GdkEventButton* event,
                                   gpointer data) {
    if (event->type == GDK_BUTTON_PRESS && event->button == 2) {
      auto* self = static_cast<BrowserWindow*>(data);
      const int id = GPOINTER_TO_INT(
          g_object_get_data(G_OBJECT(widget), "kestrel-tab-id"));
      self->CloseTab(id);
      return TRUE;
    }
    return FALSE;
  }
  static void OnOmniboxActivate(GtkEntry* entry, gpointer data) {
    auto* self = static_cast<BrowserWindow*>(data);
    const char* raw = gtk_entry_get_text(entry);
    if (raw == nullptr || raw[0] == '\0') return;
    self->NavigateActive(raw);
  }
  static void OnOmniboxChanged(GtkEditable* editable, gpointer data) {
    auto* self = static_cast<BrowserWindow*>(data);
    if (self->syncing_omnibox_ || !self->completion_store_) return;
    const char* raw = gtk_entry_get_text(GTK_ENTRY(editable));
    const std::string text = raw ? raw : "";
    gtk_list_store_clear(self->completion_store_);
    if (text.empty()) return;
    for (const auto& item : self->history_.Query(text, 6)) {
      GtkTreeIter iter;
      gtk_list_store_append(self->completion_store_, &iter);
      gtk_list_store_set(self->completion_store_, &iter, 0, item.url.c_str(), 1,
                         item.title.c_str(), -1);
    }
  }
  static gboolean OnCompletionMatch(GtkEntryCompletion* /*completion*/,
                                    GtkTreeModel* model,
                                    GtkTreeIter* iter,
                                    gpointer data) {
    auto* self = static_cast<BrowserWindow*>(data);
    gchar* url = nullptr;
    gtk_tree_model_get(model, iter, 0, &url, -1);
    if (url != nullptr) {
      const std::string target(url);
      g_free(url);
      self->syncing_omnibox_ = true;
      gtk_entry_set_text(GTK_ENTRY(self->omnibox_), target.c_str());
      self->syncing_omnibox_ = false;
      self->NavigateActive(target);
    }
    return TRUE;
  }
  static gboolean MatchEverything(GtkEntryCompletion* /*completion*/,
                                  const gchar* /*key*/,
                                  GtkTreeIter* /*iter*/,
                                  gpointer /*data*/) {
    return TRUE;
  }
  static gboolean OnWindowKeyPress(GtkWidget* /*widget*/,
                                   GdkEventKey* event,
                                   gpointer data) {
    auto* self = static_cast<BrowserWindow*>(data);
    const GdkModifierType mods = static_cast<GdkModifierType>(
        event->state & gtk_accelerator_get_default_mod_mask());
    if (mods == GDK_CONTROL_MASK) {
      switch (event->keyval) {
        case GDK_KEY_t:
        case GDK_KEY_T:
          self->NewTab();
          return TRUE;
        case GDK_KEY_w:
        case GDK_KEY_W:
          if (self->tab_engine_) self->CloseTab(self->tab_engine_->ActiveTabId());
          return TRUE;
        case GDK_KEY_l:
        case GDK_KEY_L:
          gtk_widget_grab_focus(self->omnibox_);
          return TRUE;
        case GDK_KEY_r:
        case GDK_KEY_R:
          self->Reload();
          return TRUE;
        default:
          break;
      }
    } else if (mods == GDK_MOD1_MASK) {
      if (event->keyval == GDK_KEY_Left) {
        self->GoBack();
        return TRUE;
      }
      if (event->keyval == GDK_KEY_Right) {
        self->GoForward();
        return TRUE;
      }
    } else if (event->keyval == GDK_KEY_F5) {
      self->Reload();
      return TRUE;
    }
    return FALSE;
  }
  static gboolean OnWindowDelete(GtkWidget* /*widget*/,
                                 GdkEvent* /*event*/,
                                 gpointer data) {
    auto* self = static_cast<BrowserWindow*>(data);
    if (self->tab_engine_ && self->tab_engine_->HasOpenBrowsers() &&
        !self->closing_) {
      self->closing_ = true;
      self->tab_engine_->CloseAllBrowsers(true);
      return TRUE;  // Wait for all browsers to close, then destroy the window.
    }
    return FALSE;
  }
  static void OnWindowDestroy(GtkWidget* /*widget*/, gpointer data) {
    auto* self = static_cast<BrowserWindow*>(data);
    if (self->stats_timer_) {
      g_source_remove(self->stats_timer_);
      self->stats_timer_ = 0;
    }
    if (self->hibernate_timer_) {
      g_source_remove(self->hibernate_timer_);
      self->hibernate_timer_ = 0;
    }
    if (self->cef_timer_) {
      g_source_remove(self->cef_timer_);
      self->cef_timer_ = 0;
    }
    if (self->rebuild_idle_) {
      g_source_remove(self->rebuild_idle_);
      self->rebuild_idle_ = 0;
    }
    self->window_ = nullptr;
    gtk_main_quit();
  }
  static gboolean OnStatsTimer(gpointer data) {
    auto* self = static_cast<BrowserWindow*>(data);
    if (!self->window_) return G_SOURCE_REMOVE;
    self->UpdateRamMetrics();
    if (self->ram_label_) {
      gtk_label_set_text(GTK_LABEL(self->ram_label_), self->ram_text_.c_str());
    }
    return G_SOURCE_CONTINUE;
  }
  static gboolean OnHibernateTimer(gpointer data) {
    auto* self = static_cast<BrowserWindow*>(data);
    if (self->tab_engine_) self->tab_engine_->SuspendIdleTabs(60000);
    return G_SOURCE_CONTINUE;
  }
  static gboolean OnCefTimer(gpointer /*data*/) {
    CefDoMessageLoopWork();
    return G_SOURCE_CONTINUE;
  }
  static gboolean RebuildTabsIdle(gpointer data) {
    auto* self = static_cast<BrowserWindow*>(data);
    self->rebuild_idle_ = 0;
    self->rebuild_tabs_ = true;
    self->RebuildTabStrip();
    self->rebuild_tabs_ = false;
    return G_SOURCE_REMOVE;
  }
};

void BrowserWindow::RebuildTabStrip() {
  if (!tab_strip_) return;

  GList* children = gtk_container_get_children(GTK_CONTAINER(tab_strip_));
  for (GList* l = children; l != nullptr; l = l->next) {
    gtk_widget_destroy(GTK_WIDGET(l->data));
  }
  g_list_free(children);

  if (tab_engine_) {
    const int active_id = tab_engine_->ActiveTabId();
    for (const auto& tab : tab_engine_->Tabs()) {
      const std::string label = MakeTabLabel(tab);

      GtkWidget* tab_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);

      GtkWidget* tab_btn = gtk_button_new();
      GtkWidget* label_widget = gtk_label_new(label.c_str());
      gtk_label_set_ellipsize(GTK_LABEL(label_widget), PANGO_ELLIPSIZE_END);
      gtk_label_set_max_width_chars(GTK_LABEL(label_widget), 26);
      gtk_container_add(GTK_CONTAINER(tab_btn), label_widget);
      GtkStyleContext* ctx = gtk_widget_get_style_context(tab_btn);
      gtk_style_context_add_class(ctx, "kestrel-tab");
      if (tab.id == active_id) {
        gtk_style_context_add_class(ctx, "active");
      }
      gtk_widget_set_tooltip_text(tab_btn, label.c_str());
      g_object_set_data(G_OBJECT(tab_btn), "kestrel-tab-id",
                        GINT_TO_POINTER(tab.id));
      g_signal_connect(tab_btn, "clicked",
                       G_CALLBACK(&GtkCallbacks::OnTabClicked), this);
      g_signal_connect(tab_btn, "button-press-event",
                       G_CALLBACK(&GtkCallbacks::OnTabButtonPress), this);
      gtk_box_pack_start(GTK_BOX(tab_box), tab_btn, TRUE, TRUE, 0);

      GtkWidget* close_btn = gtk_button_new_with_label("\u00D7");
      gtk_style_context_add_class(gtk_widget_get_style_context(close_btn),
                                  "kestrel-tab-close");
      g_object_set_data(G_OBJECT(close_btn), "kestrel-tab-id",
                        GINT_TO_POINTER(tab.id));
      g_signal_connect(close_btn, "clicked",
                       G_CALLBACK(&GtkCallbacks::OnTabCloseClicked), this);
      gtk_box_pack_start(GTK_BOX(tab_box), close_btn, FALSE, FALSE, 0);

      gtk_box_pack_start(GTK_BOX(tab_strip_), tab_box, FALSE, FALSE, 0);
    }
  }

  GtkWidget* new_tab_btn = gtk_button_new_with_label("+");
  gtk_style_context_add_class(gtk_widget_get_style_context(new_tab_btn),
                              "kestrel-new-tab");
  gtk_widget_set_tooltip_text(new_tab_btn, "New tab (Ctrl+T)");
  g_signal_connect(new_tab_btn, "clicked",
                   G_CALLBACK(&GtkCallbacks::OnNewTabClicked), this);
  gtk_box_pack_start(GTK_BOX(tab_strip_), new_tab_btn, FALSE, FALSE, 0);

  gtk_widget_show_all(tab_strip_);
}

bool BrowserWindow::Create(int width, int height) {
  width_ = width;
  height_ = height;
  history_.Load();

  g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme",
               TRUE, nullptr);

  // Minimal dark theme to match the Windows shell.
  GtkCssProvider* css = gtk_css_provider_new();
  gtk_css_provider_load_from_data(
      css,
      "window { background-color: #202124; color: #e8eaed; }"
      ".kestrel-tabbar { background-color: #202124; padding: 4px 6px; }"
      ".kestrel-toolbar { background-color: #35363a; padding: 6px 8px; }"
      "button.kestrel-tab { padding: 4px 10px; border-radius: 10px;"
      " border: none; background: transparent; color: #9aa0a6; }"
      "button.kestrel-tab.active { background-color: #35363a; color: #e8eaed; }"
      "button.kestrel-tab-close, button.kestrel-new-tab { padding: 2px 8px;"
      " border-radius: 10px; }"
      "entry.kestrel-omnibox { border-radius: 14px; }",
      -1, nullptr);
  gtk_style_context_add_provider_for_screen(
      gdk_screen_get_default(), GTK_STYLE_PROVIDER(css),
      GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  g_object_unref(css);

  window_ = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(window_), "Kestrel");
  gtk_window_set_default_size(GTK_WINDOW(window_), width, height);

  const char* icon_candidates[] = {
      "resources/kestrel.png",
      "../resources/kestrel.png",
      "../share/icons/hicolor/256x256/apps/kestrel.png",
      "/usr/share/icons/hicolor/256x256/apps/kestrel.png",
  };
  for (const char* path : icon_candidates) {
    if (g_file_test(path, G_FILE_TEST_EXISTS)) {
      gtk_window_set_icon_from_file(GTK_WINDOW(window_), path, nullptr);
      break;
    }
  }

  GtkWidget* root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_container_add(GTK_CONTAINER(window_), root);

  tab_strip_ = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
  gtk_style_context_add_class(gtk_widget_get_style_context(tab_strip_),
                              "kestrel-tabbar");
  gtk_box_pack_start(GTK_BOX(root), tab_strip_, FALSE, FALSE, 0);

  GtkWidget* toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_style_context_add_class(gtk_widget_get_style_context(toolbar),
                              "kestrel-toolbar");
  gtk_box_pack_start(GTK_BOX(root), toolbar, FALSE, FALSE, 0);

  auto make_nav_button = [&](const char* label, const char* tooltip,
                             void (*callback)(GtkButton*, gpointer)) {
    GtkWidget* btn = gtk_button_new_with_label(label);
    gtk_widget_set_tooltip_text(btn, tooltip);
    g_signal_connect(btn, "clicked", G_CALLBACK(callback), this);
    gtk_box_pack_start(GTK_BOX(toolbar), btn, FALSE, FALSE, 0);
    return btn;
  };

  back_btn_ = make_nav_button("\u2190", "Back (Alt+Left)",
                              &GtkCallbacks::OnBackClicked);
  forward_btn_ = make_nav_button("\u2192", "Forward (Alt+Right)",
                                 &GtkCallbacks::OnForwardClicked);
  reload_btn_ = make_nav_button("\u21BB", "Reload (F5)",
                                &GtkCallbacks::OnReloadClicked);

  omnibox_ = gtk_entry_new();
  gtk_widget_set_hexpand(omnibox_, TRUE);
  gtk_entry_set_placeholder_text(GTK_ENTRY(omnibox_),
                                 "Search or type URL");
  gtk_style_context_add_class(gtk_widget_get_style_context(omnibox_),
                              "kestrel-omnibox");
  g_signal_connect(omnibox_, "activate",
                   G_CALLBACK(&GtkCallbacks::OnOmniboxActivate), this);
  g_signal_connect(omnibox_, "changed",
                   G_CALLBACK(&GtkCallbacks::OnOmniboxChanged), this);
  gtk_box_pack_start(GTK_BOX(toolbar), omnibox_, TRUE, TRUE, 0);

  completion_store_ =
      gtk_list_store_new(2, G_TYPE_STRING, G_TYPE_STRING);
  completion_ = gtk_entry_completion_new();
  gtk_entry_completion_set_model(completion_,
                                 GTK_TREE_MODEL(completion_store_));
  gtk_entry_completion_set_text_column(completion_, 0);
  gtk_entry_completion_set_minimum_key_length(completion_, 1);
  gtk_entry_completion_set_inline_completion(completion_, FALSE);
  gtk_entry_completion_set_popup_completion(completion_, TRUE);
  gtk_entry_completion_set_match_func(
      completion_, &GtkCallbacks::MatchEverything, nullptr);
  g_signal_connect(completion_, "match-selected",
                   G_CALLBACK(&GtkCallbacks::OnCompletionMatch), this);
  gtk_entry_set_completion(GTK_ENTRY(omnibox_), completion_);

  shield_btn_ = gtk_button_new_with_label("Shield: ON (0)");
  gtk_widget_set_tooltip_text(shield_btn_, "Toggle ad blocker");
  g_signal_connect(shield_btn_, "clicked",
                   G_CALLBACK(&GtkCallbacks::OnShieldClicked), this);
  gtk_box_pack_start(GTK_BOX(toolbar), shield_btn_, FALSE, FALSE, 0);

  ram_label_ = gtk_label_new("-- MB");
  gtk_box_pack_start(GTK_BOX(toolbar), ram_label_, FALSE, FALSE, 0);

  content_ = gtk_fixed_new();
  gtk_widget_set_hexpand(content_, TRUE);
  gtk_widget_set_vexpand(content_, TRUE);
  gtk_widget_set_size_request(content_, 1, 1);
  gtk_box_pack_start(GTK_BOX(root), content_, TRUE, TRUE, 0);

  g_signal_connect(window_, "key-press-event",
                   G_CALLBACK(&GtkCallbacks::OnWindowKeyPress), this);
  g_signal_connect(window_, "delete-event",
                   G_CALLBACK(&GtkCallbacks::OnWindowDelete), this);
  g_signal_connect(window_, "destroy",
                   G_CALLBACK(&GtkCallbacks::OnWindowDestroy), this);

  gtk_widget_show_all(window_);
  // Make sure the content widget is realized before CEF embeds into it.
  while (gtk_events_pending()) gtk_main_iteration();

  InitTabEngine();

  stats_timer_ =
      g_timeout_add(2000, &GtkCallbacks::OnStatsTimer, this);
  hibernate_timer_ =
      g_timeout_add(60000, &GtkCallbacks::OnHibernateTimer, this);
  cef_timer_ = g_timeout_add(10, &GtkCallbacks::OnCefTimer, this);

  if (tab_engine_) tab_engine_->CreateTab(kHomeUrl);
  UpdateRamMetrics();
  NotifyUiChanged();
  return true;
}

void BrowserWindow::DestroyPlatformUi() {
  if (stats_timer_) {
    g_source_remove(stats_timer_);
    stats_timer_ = 0;
  }
  if (hibernate_timer_) {
    g_source_remove(hibernate_timer_);
    hibernate_timer_ = 0;
  }
  if (cef_timer_) {
    g_source_remove(cef_timer_);
    cef_timer_ = 0;
  }
  if (rebuild_idle_) {
    g_source_remove(rebuild_idle_);
    rebuild_idle_ = 0;
  }
  if (completion_) {
    g_object_unref(completion_);
    completion_ = nullptr;
  }
  if (completion_store_) {
    g_object_unref(completion_store_);
    completion_store_ = nullptr;
  }
  if (window_) {
    GtkWidget* window = window_;
    window_ = nullptr;
    gtk_widget_destroy(window);
  }
  tab_strip_ = nullptr;
  back_btn_ = nullptr;
  forward_btn_ = nullptr;
  reload_btn_ = nullptr;
  omnibox_ = nullptr;
  shield_btn_ = nullptr;
  ram_label_ = nullptr;
  content_ = nullptr;
}

void BrowserWindow::NotifyUiChanged() {
  if (!window_) return;
  const TabInfo* active = tab_engine_ ? tab_engine_->ActiveTab() : nullptr;

  if (back_btn_) {
    gtk_widget_set_sensitive(back_btn_, active && active->can_go_back);
  }
  if (forward_btn_) {
    gtk_widget_set_sensitive(forward_btn_,
                             active && active->can_go_forward);
  }
  if (reload_btn_) {
    gtk_button_set_label(GTK_BUTTON(reload_btn_),
                         (active && active->is_loading) ? "\u2715" : "\u21BB");
  }
  if (shield_btn_) {
    char buf[64];
    if (shield_on()) {
      std::snprintf(buf, sizeof(buf), "Shield: ON (%llu)",
                    static_cast<unsigned long long>(blocked_count()));
    } else {
      std::snprintf(buf, sizeof(buf), "Shield: OFF");
    }
    gtk_button_set_label(GTK_BUTTON(shield_btn_), buf);
  }
  if (ram_label_) {
    gtk_label_set_text(GTK_LABEL(ram_label_), ram_text_.c_str());
  }

  std::string title = "Kestrel";
  if (active) {
    const std::string& tab_title =
        active->title.empty() ? active->url : active->title;
    if (!tab_title.empty()) title = tab_title + " - Kestrel";
  }
  gtk_window_set_title(GTK_WINDOW(window_), title.c_str());

  if (!rebuild_idle_ && !rebuilding_tabs_ && tab_strip_) {
    rebuild_idle_ = g_idle_add(&GtkCallbacks::RebuildTabsIdle, this);
  }
}

void BrowserWindow::SyncOmniboxWithActiveTab() {
  if (!omnibox_ || !tab_engine_) return;
  if (gtk_widget_has_focus(omnibox_)) return;
  if (const TabInfo* active = tab_engine_->ActiveTab()) {
    syncing_omnibox_ = true;
    gtk_entry_set_text(GTK_ENTRY(omnibox_), active->url.c_str());
    syncing_omnibox_ = false;
  }
}

void BrowserWindow::LayoutContent() {
  if (tab_engine_) tab_engine_->LayoutActiveTab();
}

void BrowserWindow::RequestClose() {
  closing_ = true;
  if (window_) gtk_widget_destroy(window_);
}

platform::ContentArea BrowserWindow::GetContentArea() const {
  platform::ContentArea area;
  if (!content_) return area;
  GdkWindow* gw = gtk_widget_get_window(content_);
  if (gw == nullptr) return area;

  area.parent = static_cast<platform::NativeHandle>(GDK_WINDOW_XID(gw));
  GtkAllocation alloc;
  gtk_widget_get_allocation(content_, &alloc);
  area.x = 0;
  area.y = 0;
  area.width = std::max(1, alloc.width);
  area.height = std::max(1, alloc.height);
  return area;
}

}  // namespace kestrel
