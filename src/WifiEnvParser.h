#pragma once

#include <string>
#include <string_view>

struct WifiEnvCredentials {
  std::string ssid;
  std::string password;
};

// Values are literal UTF-8 bytes; no shell expansion or quote processing.
bool parseWifiEnv(std::string_view input, WifiEnvCredentials& out);
