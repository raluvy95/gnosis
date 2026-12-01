// Brave engine host hooks. This module owns no browser chrome or tab widgets.
#pragma once
#include "browser.hpp"
#include "ephy-engine-session.h"
#include "extensions.hpp"
class Application {
public:
  explicit Application(const std::string& profile);
  GApplication* gtk_app = nullptr;
  Extensions extensions;
  std::string download_folder;
  bool render_test = false;
};
class Window {
public:
  explicit Window(Application& runtime) : app(runtime) {}
  Application& app;
  GtkWindow* window = nullptr;
  bool private_mode = false;
  EphyEngineSession* session = nullptr;
  std::function<std::shared_ptr<Browser>(const std::string&, bool, bool)> open_tab;
  std::function<void()> refresh, closed;
  std::shared_ptr<Browser> open(const std::string& url, bool active = true, bool defer = false) {
    return open_tab ? open_tab(url, active, defer) : nullptr;
  }
  void update() { if (refresh) refresh(); }
  void browser_closed(Browser*) { if (closed) closed(); }
};
