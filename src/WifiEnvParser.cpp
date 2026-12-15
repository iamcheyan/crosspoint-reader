#include "WifiEnvParser.h"

#include <algorithm>
#include <array>
#include <utility>

namespace {
struct NetworkFields {
  std::string_view ssid;
  std::string_view password;
};

// Keep string construction off the frame holding all eight borrowed field pairs.
__attribute__((noinline)) bool copyCredentials(const std::array<NetworkFields, MAX_WIFI_ENV_NETWORKS>& networks,
                                               std::vector<WifiEnvCredentials>& out) {
  size_t count = 0;
  for (size_t i = 0; i < networks.size(); ++i) {
    const auto& network = networks[i];
    if (network.ssid.data() == nullptr && network.password.data() == nullptr) continue;
    if (network.ssid.empty() || network.ssid.size() > 32 || network.password.data() == nullptr ||
        network.password.size() > 64 || (!network.password.empty() && network.password.size() < 8)) {
      return false;
    }
    if (std::any_of(networks.begin(), networks.begin() + i,
                    [&network](const NetworkFields& previous) { return previous.ssid == network.ssid; }))
      return false;
    ++count;
  }
  std::vector<WifiEnvCredentials> result;
  result.reserve(count);
  for (const auto& network : networks) {
    if (!network.ssid.empty()) result.push_back({std::string(network.ssid), std::string(network.password)});
  }
  out = std::move(result);
  return true;
}

__attribute__((noinline)) bool readFields(std::string_view input,
                                          std::array<NetworkFields, MAX_WIFI_ENV_NETWORKS>& networks) {
  if (input.size() > MAX_WIFI_ENV_BYTES || input.find('\0') != std::string_view::npos) return false;
  if (input.starts_with("\xef\xbb\xbf")) input.remove_prefix(3);
  bool hasUnnumbered = false;
  bool hasNumbered = false;
  while (!input.empty()) {
    const auto end = input.find('\n');
    auto line = input.substr(0, end);
    input = end == std::string_view::npos ? std::string_view{} : input.substr(end + 1);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) line.remove_prefix(1);
    if (line.empty() || line.front() == '#') continue;
    const auto equals = line.find('=');
    if (equals == std::string_view::npos || equals == 0) return false;
    auto key = line.substr(0, equals);
    for (size_t i = 0; i < key.size(); ++i) {
      const char c = key[i];
      if (c != '_' && !(c >= 'A' && c <= 'Z') && !(c >= 'a' && c <= 'z') && !(i != 0 && c >= '0' && c <= '9'))
        return false;
    }
    const auto value = line.substr(equals + 1);
    constexpr std::string_view ssidKey = "WIFI_SSID";
    constexpr std::string_view passwordKey = "WIFI_PASSWORD";
    bool isSsid;
    if (key == ssidKey || key.starts_with("WIFI_SSID_")) {
      isSsid = true;
      key.remove_prefix(ssidKey.size());
    } else if (key == passwordKey || key.starts_with("WIFI_PASSWORD_")) {
      isSsid = false;
      key.remove_prefix(passwordKey.size());
    } else {
      continue;
    }
    size_t index = 0;
    if (key.empty()) {
      hasUnnumbered = true;
    } else {
      hasNumbered = true;
      if (key.size() != 2 || key[0] != '_' || key[1] < '1' || key[1] > '8') return false;
      index = static_cast<size_t>(key[1] - '1');
    }
    if (hasUnnumbered && hasNumbered) return false;
    auto& field = isSsid ? networks[index].ssid : networks[index].password;
    if (field.data() != nullptr) return false;
    field = value;
  }
  return true;
}
}  // namespace

bool parseWifiEnv(std::string_view input, std::vector<WifiEnvCredentials>& out) {
  std::array<NetworkFields, MAX_WIFI_ENV_NETWORKS> networks{};
  return readFields(input, networks) && copyCredentials(networks, out);
}
