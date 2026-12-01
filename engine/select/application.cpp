#include "application.hpp"
Application::Application(const std::string& profile) : extensions(profile) {
  const char* downloads = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
  download_folder = downloads ? downloads : g_get_home_dir();
}
