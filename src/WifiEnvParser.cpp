#include "WifiEnvParser.h"

bool parseWifiEnv(std::string_view input, WifiEnvCredentials& out) {
  WifiEnvCredentials result;
  bool hasSsid = false;
  bool hasPassword = false;
  if (input.find('\0') != std::string_view::npos) return false;
  while (!input.empty()) {
    const auto end = input.find('\n');
    auto line = input.substr(0, end);
    input = end == std::string_view::npos ? std::string_view{} : input.substr(end + 1);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (line.empty() || line.front() == '#') continue;
    constexpr std::string_view ssidKey = "WIFI_SSID=";
    constexpr std::string_view passwordKey = "WIFI_PASSWORD=";
    if (line.starts_with(ssidKey)) {
      if (hasSsid) return false;
      result.ssid.assign(line.substr(ssidKey.size()));
      hasSsid = true;
    } else if (line.starts_with(passwordKey)) {
      if (hasPassword) return false;
      result.password.assign(line.substr(passwordKey.size()));
      hasPassword = true;
    } else {
      return false;
    }
  }
  if (!hasSsid || !hasPassword || result.ssid.empty() || result.ssid.size() > 32 || result.password.size() > 64 ||
      (!result.password.empty() && result.password.size() < 8)) {
    return false;
  }
  out = std::move(result);
  return true;
}
