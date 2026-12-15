#pragma once

#include <string>
#include <string_view>
#include <vector>

struct WifiEnvCredentials {
  std::string ssid;
  std::string password;
};

constexpr size_t MAX_WIFI_ENV_NETWORKS = 8;
constexpr size_t MAX_WIFI_ENV_BYTES = 4096;

// Values are literal UTF-8 bytes; no shell expansion or quote processing.
// On failure, out is unchanged. Other environment keys are not interpreted.
bool parseWifiEnv(std::string_view input, std::vector<WifiEnvCredentials>& out);
