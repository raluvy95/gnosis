#pragma once
#include "brave/browser.hpp"
#include "ephy-engine-authentication.h"
#include "ephy-engine-client-certificate.h"
#include "ephy-engine-permission.h"
#include <adwaita.h>
#include <functional>
#include <memory>
#include <string>

class Window;

// One native tab backed by a Brave page. Always owned by std::shared_ptr.
class Browser final : public std::enable_shared_from_this<Browser> {
public:
  explicit Browser(std::string url);
  ~Browser();
  GtkWidget* widget() const { return overlay_; }
  GtkWidget* surface() const { return area_; }
  std::string url;
  std::string name;
  int native_tab_id = -1;
  bool loading = false;
  double progress = 0;
  bool closing = false;
  bool loaded = false;
  bool defer_start = false;
  bool is_extension_popup = false;
  int extension_owner_tab_id = -1;
  Window* host = nullptr;
  // Never incremented on the Brave path; kept because the engine view reads it at shutdown.
  static unsigned active_count;

  void start();
  void navigate(const std::string& address);
  void reload();
  void back();
  void forward();
  void close();
  void shutdown();
  void set_visible(bool visible);
  // Brave does not apply a per-tab user-agent override; kept for the engine view API.
  void set_user_agent_override(const char*) {}
  void detach_callbacks();
  // Brave never raises permission or authentication requests through Browser; kept for view teardown.
  void cancel_permissions() {}
  void cancel_authentication() {}
  bool can_back() const { return brave_ && brave_->can_back; }
  bool can_forward() const { return brave_ && brave_->can_forward; }
  std::shared_ptr<GnosisBrave::Page> brave_page() const { return brave_; }
  void focus_native() { if (brave_) brave_->focus(); else gtk_widget_grab_focus(area_); }
  const std::string& requested_uri() const { return main_navigation_uri_.empty() ? url : main_navigation_uri_; }
  GdkTexture* snapshot_texture();
  Window* owner() const;

  std::function<void(int)> on_load_end;
  std::function<bool(const std::string&, const std::string&)> on_load_error;
  std::function<void(const std::string&)> on_load_start;
  std::function<void()> prepare_navigation;
  std::function<void()> on_changed;
  std::function<void(int, int)> on_popup_size;
  std::function<void()> on_security_changed;
  std::function<void(bool)> on_fullscreen_changed;
  std::function<void()> on_closed;
  std::function<void(const std::string&, const std::string&, GdkTexture*)> on_favicon;
  std::function<std::shared_ptr<Browser>(const std::string&)> on_create_popup;
  std::function<bool(const std::string&)> on_open_uri;
  std::function<void()> on_ready;
  std::function<bool(EphyEnginePermission*)> on_permission;
  std::function<bool(EphyEngineAuthentication*)> on_authentication;
  std::function<bool(EphyEngineClientCertificate*)> on_client_certificate;
  std::function<void(const std::string&, const std::string&, const std::string&)> on_page_message;
  std::function<void(const std::string&, const std::string&, bool)> on_external_uri;
  std::function<void()> on_webstore_install_blocked;

private:
  void ensure_brave_page();
  void changed();
  void show_error(const std::string& title, const std::string& description);
  std::shared_ptr<GnosisBrave::Page> brave_;
  std::string main_navigation_uri_;
  GtkWidget* overlay_ = nullptr;
  GtkWidget* area_ = nullptr;
  GtkWidget* error_page_ = nullptr;
  GdkPaintable* thumbnail_ = nullptr;
};
