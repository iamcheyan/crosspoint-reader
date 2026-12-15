#include <cassert>
#include <string>

#include "WifiEnvParser.h"

int main() {
  WifiEnvCredentials c;
  assert(parseWifiEnv("# setup\r\nWIFI_SSID=My Network\r\nWIFI_PASSWORD=pass=word  \r\n", c));
  assert(c.ssid == "My Network" && c.password == "pass=word  ");
  assert(!parseWifiEnv("WIFI_SSID=abc\n", c));
  assert(!parseWifiEnv("WIFI_SSID=abc\nWIFI_PASSWORD=12345678\nWIFI_SSID=other\n", c));
  assert(!parseWifiEnv("WIFI_SSID=\nWIFI_PASSWORD=12345678\n", c));
  assert(!parseWifiEnv("WIFI_SSID=abc\nWIFI_PASSWORD=short\n", c));
  assert(parseWifiEnv("WIFI_SSID=open\nWIFI_PASSWORD=\n", c));
  assert(!parseWifiEnv("WIFI_SSID=" + std::string(33, 'a') + "\nWIFI_PASSWORD=\n", c));
}
