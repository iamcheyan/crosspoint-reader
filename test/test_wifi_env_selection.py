"""Run production Wi-Fi selection/status methods with host I/O stubs."""

from pathlib import Path
import os
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "src/activities/network/WifiSelectionActivity.cpp").read_text()
HEADER = (ROOT / "src/activities/network/WifiSelectionActivity.h").read_text()


def section(start, end):
    first = SOURCE.index(start)
    return SOURCE[first:SOURCE.index(end, first)]


def enum(name):
    first = HEADER.index(f"enum class {name}")
    return HEADER[first:HEADER.index(";", first) + 1]


methods = "\n".join([
    section("void WifiSelectionActivity::loadEnvCredentials(", "void WifiSelectionActivity::onExit("),
    section("void WifiSelectionActivity::selectNetwork(", "void WifiSelectionActivity::promptPasswordEntry("),
    section("bool WifiSelectionActivity::tryConfiguredCredential(", "void WifiSelectionActivity::handleAutoConnectFailure("),
    section("void WifiSelectionActivity::checkConnectionStatus(", "void WifiSelectionActivity::loop("),
])

harness = r'''
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include "WifiEnvParser.h"
#define LOG_DBG(...) ((void)0)
#define LOG_ERR(...) ((void)0)
''' + enum("WifiSelectionState") + "\n" + enum("WifiCredentialSource") + r'''
struct WifiNetworkInfo {
  std::string ssid;
  bool isEncrypted = true;
  bool isHiddenPlaceholder = false;
  bool hasSavedPassword = false;
};
struct WifiCredential { std::string ssid, password; };
struct Store {
  std::optional<WifiCredential> saved;
  std::string last;
  std::optional<WifiCredential> findCredential(const std::string& ssid) {
    return saved && saved->ssid == ssid ? saved : std::nullopt;
  }
  void setLastConnectedSsid(const std::string& ssid) { last = ssid; }
} WIFI_STORE;
struct HalMemory {
  struct HeapStats { size_t largestBlockBytes; };
  static inline size_t available = 8192;
  static HeapStats getDefaultHeap() { return {available}; }
};
struct StorageStub {
  std::map<std::string, std::string> files;
  std::vector<std::string> reads;
  bool exists(const char* path) { return files.contains(path); }
  bool readFileToString(const char*, const std::string& path, size_t limit, std::string& text) {
    reads.push_back(path);
    if (!files.contains(path) || files.at(path).empty() || files.at(path).size() > limit) return false;
    text = files.at(path);
    return true;
  }
} Storage;
enum wl_status_t { WL_IDLE_STATUS, WL_CONNECTED, WL_CONNECT_FAILED, WL_NO_SSID_AVAIL };
struct IPAddress { int operator[](int) const { return 1; } };
struct WifiStub {
  wl_status_t value = WL_IDLE_STATUS;
  int disconnects = 0;
  wl_status_t status() { return value; }
  void disconnect() { ++disconnects; }
  IPAddress localIP() { return {}; }
} WiFi;
struct ClockStub { bool isAvailable() { return false; } bool syncFromNTP() { return false; } } halClock;
struct SettingsStub { bool clockHasBeenSynced = false; void saveToFile() {} } SETTINGS;
namespace trustedtime { void startSync() {} }
namespace pluginevents { void drain(void*) {} }
enum StringKey { STR_ERROR_GENERAL_FAILURE, STR_ERROR_NETWORK_NOT_FOUND, STR_ERROR_CONNECTION_TIMEOUT };
const char* tr(StringKey) { return "connection error"; }
unsigned long now = 100;
unsigned long millis() { return now; }
struct WifiSelectionActivity {
  std::vector<WifiNetworkInfo> networks;
  std::vector<WifiEnvCredentials> envCredentials;
  std::string selectedSSID, enteredPassword, connectedIP, connectionError;
  bool selectedRequiresPassword = false, autoConnecting = false;
  WifiCredentialSource credentialSource = WifiCredentialSource::Manual;
  WifiSelectionState state = WifiSelectionState::NETWORK_LIST;
  int attempts = 0, prompts = 0, hiddenPrompts = 0, updates = 0, autoFailures = 0, completions = 0;
  bool completedConnected = false;
  void (*connectionObserver)(bool) = nullptr;
  int savePromptSelection = -1;
  void* renderer = nullptr;
  unsigned long connectionStartTime = 0;
  static constexpr unsigned long CONNECTION_TIMEOUT_MS = 15000, AUTO_CONNECTION_TIMEOUT_MS = 7000;
  void loadEnvCredentials();
  void selectNetwork(int);
  bool tryConfiguredCredential();
  bool hasAttemptedAutoSsid(const std::string&) const;
  bool tryAutoConnectCredential(const WifiCredential&);
  bool tryNextSavedNetworkFromScan();
  std::vector<std::string> autoAttemptedSsids;
  bool manualNetworkListRequested = false;
  void checkConnectionStatus();
  void handleConnectionFailure();
  void promptHiddenSsid() { ++hiddenPrompts; }
  void promptPasswordEntry() { ++prompts; state = WifiSelectionState::PASSWORD_ENTRY; }
  void attemptConnection() { ++attempts; state = WifiSelectionState::CONNECTING; connectionStartTime = now; }
  void requestUpdate() { ++updates; }
  void handleAutoConnectFailure() { ++autoFailures; }
  void onComplete(bool connected) { ++completions; completedConnected = connected; }
};
struct RenderLock { explicit RenderLock(WifiSelectionActivity&) {} };
''' + methods + r'''
int main() {
  Storage.files = {{"/.env", "OTHER_VALUE=unused\nWIFI_SSID_1=first\nWIFI_PASSWORD_1=firstpass\n"
                            "WIFI_SSID_2=second\nWIFI_PASSWORD_2=secondpass\n"},
                   {"/wifi.env", "WIFI_SSID=legacy\nWIFI_PASSWORD=legacypass\n"}};
  HalMemory::available = 1024;
  WifiSelectionActivity lowMemory;
  lowMemory.loadEnvCredentials();
  assert(lowMemory.envCredentials.empty());
  HalMemory::available = 8192;
  WifiSelectionActivity fromEnv;
  fromEnv.loadEnvCredentials();
  assert(fromEnv.envCredentials.size() == 2 && fromEnv.attempts == 0);
  assert(Storage.reads.size() == 2 && Storage.reads.back() == "/.env");
  WifiSelectionActivity automatic;
  automatic.envCredentials = fromEnv.envCredentials;
  automatic.networks = {{"unknown"}, {"second"}};
  assert(automatic.tryNextSavedNetworkFromScan() && automatic.autoConnecting);
  assert(automatic.credentialSource == WifiCredentialSource::Environment && automatic.selectedSSID == "second");
  assert(!automatic.tryNextSavedNetworkFromScan());
  fromEnv.networks.push_back({"second"});
  WIFI_STORE.saved = WifiCredential{"second", "outdated-pass"};
  fromEnv.selectNetwork(0);
  assert(fromEnv.attempts == 1 && fromEnv.prompts == 0);
  assert(fromEnv.enteredPassword == "secondpass");
  assert(fromEnv.credentialSource == WifiCredentialSource::Environment);

  for (auto status : {WL_CONNECT_FAILED, WL_NO_SSID_AVAIL, WL_IDLE_STATUS}) {
    WifiSelectionActivity failed = fromEnv;
    WiFi.value = status;
    now = failed.connectionStartTime + (status == WL_IDLE_STATUS ? failed.CONNECTION_TIMEOUT_MS + 1 : 1);
    failed.checkConnectionStatus();
    assert(failed.prompts == 1 && failed.attempts == 1);
    assert(failed.state == WifiSelectionState::PASSWORD_ENTRY && failed.enteredPassword.empty());
    assert(failed.credentialSource == WifiCredentialSource::Manual);
    failed.checkConnectionStatus();
    assert(failed.prompts == 1);
    // A wrong manually-entered replacement must show failure, not reopen forever.
    failed.enteredPassword = "manualpass";
    failed.attemptConnection();
    WiFi.value = WL_CONNECT_FAILED;
    failed.checkConnectionStatus();
    assert(failed.state == WifiSelectionState::CONNECTION_FAILED && failed.prompts == 1);
  }

  WiFi.value = WL_CONNECTED;
  fromEnv.checkConnectionStatus();
  assert(fromEnv.completions == 1 && fromEnv.completedConnected && fromEnv.prompts == 0);
  assert(fromEnv.envCredentials.empty());

  WIFI_STORE.saved.reset();
  WifiSelectionActivity unknown;
  unknown.networks.push_back({"not-in-file"});
  unknown.envCredentials = {{"first", "firstpass"}};
  unknown.selectNetwork(0);
  assert(unknown.attempts == 0 && unknown.prompts == 1);

  WifiSelectionActivity open;
  open.networks.push_back({"open", false});
  open.envCredentials = {{"open", ""}};
  open.selectNetwork(0);
  assert(open.attempts == 1 && open.prompts == 0 && open.enteredPassword.empty());

  WifiSelectionActivity stored;
  stored.networks.push_back({"stored"});
  WIFI_STORE.saved = WifiCredential{"stored", "storedpass"};
  stored.selectNetwork(0);
  assert(stored.attempts == 1 && stored.enteredPassword == "storedpass");
  stored.selectNetwork(-1);
  stored.selectNetwork(99);
  assert(stored.attempts == 1);
  stored.autoConnecting = true;
  stored.state = WifiSelectionState::AUTO_CONNECTING;
  WiFi.value = WL_CONNECT_FAILED;
  stored.checkConnectionStatus();
  assert(stored.autoFailures == 1 && stored.prompts == 0);

  Storage.files["/.env"] = "WIFI_SSID_1=broken\n";
  WifiSelectionActivity malformed;
  malformed.loadEnvCredentials();
  assert(malformed.envCredentials.empty() && Storage.reads.back() == "/.env");
  Storage.files.erase("/.env");
  malformed.loadEnvCredentials();
  assert(malformed.envCredentials.size() == 1 && malformed.envCredentials[0].ssid == "legacy");
  assert(Storage.reads.back() == "/wifi.env");
  Storage.files["/.env"] = std::string(MAX_WIFI_ENV_BYTES + 1, 'x');
  malformed.loadEnvCredentials();
  assert(malformed.envCredentials.empty());
  Storage.files.clear();
  malformed.loadEnvCredentials();
  assert(malformed.envCredentials.empty());
}
'''

with tempfile.TemporaryDirectory(prefix="wifi-env-selection-") as temporary:
    directory = Path(temporary)
    cpp = directory / "selection.cpp"
    executable = directory / "selection"
    cpp.write_text(harness)
    compiler = shlex.split(os.environ.get("CXX", "c++"))
    flags = ["-std=c++20", "-Wall", "-Wextra", "-pedantic", "-I", str(ROOT / "src")]
    subprocess.run(compiler + flags + [str(cpp), str(ROOT / "src/WifiEnvParser.cpp"), "-o", str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
print("PASS: actual SD loader (including low memory), selected SSID, immediate failure, timeout, success and manual fallback")
