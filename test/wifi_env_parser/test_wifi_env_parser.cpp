#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "WifiEnvParser.h"

TEST(WifiEnvParser, PreservesLiteralValuesAndSupportsCrlf) {
  std::vector<WifiEnvCredentials> credentials;
  ASSERT_TRUE(parseWifiEnv("# setup\r\nWIFI_SSID=My Network\r\nWIFI_PASSWORD=pass=word  \r\n", credentials));
  ASSERT_EQ(credentials.size(), 1u);
  EXPECT_EQ(credentials.front().ssid, "My Network");
  EXPECT_EQ(credentials.front().password, "pass=word  ");
}

TEST(WifiEnvParser, RequiresBothKeys) {
  std::vector<WifiEnvCredentials> credentials;
  EXPECT_FALSE(parseWifiEnv("WIFI_SSID=example\n", credentials));
}

TEST(WifiEnvParser, RejectsDuplicateKeys) {
  std::vector<WifiEnvCredentials> credentials;
  EXPECT_FALSE(parseWifiEnv("WIFI_SSID=example\nWIFI_PASSWORD=12345678\nWIFI_SSID=other\n", credentials));
}

TEST(WifiEnvParser, RejectsEmptySsid) {
  std::vector<WifiEnvCredentials> credentials;
  EXPECT_FALSE(parseWifiEnv("WIFI_SSID=\nWIFI_PASSWORD=12345678\n", credentials));
}

TEST(WifiEnvParser, RejectsShortPassword) {
  std::vector<WifiEnvCredentials> credentials;
  EXPECT_FALSE(parseWifiEnv("WIFI_SSID=example\nWIFI_PASSWORD=short\n", credentials));
}

TEST(WifiEnvParser, SupportsOpenNetworks) {
  std::vector<WifiEnvCredentials> credentials;
  ASSERT_TRUE(parseWifiEnv("WIFI_SSID=open\nWIFI_PASSWORD=\n", credentials));
  ASSERT_EQ(credentials.size(), 1u);
  EXPECT_TRUE(credentials.front().password.empty());
}

TEST(WifiEnvParser, IgnoresUnrelatedEnvironmentVariables) {
  std::vector<WifiEnvCredentials> credentials;
  ASSERT_TRUE(parseWifiEnv(
      "TIME_ZONE=Asia/Tokyo\nWIFI_SSID=example\nWIFI_PASSWORD=12345678\nOTHER_VALUE=$NOT_EXPANDED\n", credentials));
  ASSERT_EQ(credentials.size(), 1u);
  EXPECT_EQ(credentials.front().ssid, "example");
  EXPECT_EQ(credentials.front().password, "12345678");
}

TEST(WifiEnvParser, OrdersNumberedNetworksByIndex) {
  std::vector<WifiEnvCredentials> credentials;
  ASSERT_TRUE(parseWifiEnv(
      "WIFI_PASSWORD_2=secondpass\nWIFI_SSID_2=second\nWIFI_SSID_1=first\nWIFI_PASSWORD_1=firstpass\n", credentials));
  ASSERT_EQ(credentials.size(), 2u);
  EXPECT_EQ(credentials[0].ssid, "first");
  EXPECT_EQ(credentials[0].password, "firstpass");
  EXPECT_EQ(credentials[1].ssid, "second");
  EXPECT_EQ(credentials[1].password, "secondpass");
}

TEST(WifiEnvParser, AllowsUnrelatedSettingsWithoutWifi) {
  std::vector<WifiEnvCredentials> credentials;
  EXPECT_TRUE(parseWifiEnv("TIME_ZONE=Asia/Tokyo\nOTHER_VALUE=$NOT_EXPANDED\n", credentials));
  EXPECT_TRUE(credentials.empty());
}

TEST(WifiEnvParser, SupportsBomAndIndentedComments) {
  std::vector<WifiEnvCredentials> credentials;
  ASSERT_TRUE(parseWifiEnv("\xef\xbb\xbf  # settings\r\n\t\r\nWIFI_SSID_1=example\r\nWIFI_PASSWORD_1=12345678\r\n",
                           credentials));
  ASSERT_EQ(credentials.size(), 1u);
  EXPECT_EQ(credentials.front().ssid, "example");
}

TEST(WifiEnvParser, RejectsAmbiguousMixedFormats) {
  std::vector<WifiEnvCredentials> credentials;
  EXPECT_FALSE(parseWifiEnv("WIFI_SSID=legacy\nWIFI_PASSWORD=12345678\nWIFI_SSID_2=second\nWIFI_PASSWORD_2=12345678\n",
                            credentials));
}

TEST(WifiEnvParser, EnforcesFileSizeLimit) {
  std::vector<WifiEnvCredentials> credentials;
  const std::string values = "WIFI_SSID=example\nWIFI_PASSWORD=12345678\n#";
  EXPECT_FALSE(parseWifiEnv(values + std::string(MAX_WIFI_ENV_BYTES, 'x'), credentials));
}

TEST(WifiEnvParser, RejectsMalformedUnknownKeys) {
  std::vector<WifiEnvCredentials> credentials;
  EXPECT_FALSE(parseWifiEnv("bad-key=value\nWIFI_SSID=example\nWIFI_PASSWORD=12345678\n", credentials));
}

TEST(WifiEnvParser, SupportsAllEightSlotsAndGaps) {
  std::vector<WifiEnvCredentials> credentials;
  std::string text;
  for (size_t i = 1; i <= MAX_WIFI_ENV_NETWORKS; ++i) {
    const auto suffix = std::to_string(i);
    text += "WIFI_SSID_" + suffix + "=network-" + suffix + "\nWIFI_PASSWORD_" + suffix + "=12345678\n";
  }
  ASSERT_TRUE(parseWifiEnv(text, credentials));
  ASSERT_EQ(credentials.size(), MAX_WIFI_ENV_NETWORKS);
  EXPECT_EQ(credentials.back().ssid, "network-8");
  ASSERT_TRUE(parseWifiEnv("WIFI_SSID_8=last\nWIFI_PASSWORD_8=12345678\n", credentials));
  ASSERT_EQ(credentials.size(), 1u);
  EXPECT_EQ(credentials.front().ssid, "last");
}

TEST(WifiEnvParser, RejectsInvalidSlotsAndDuplicateNetworks) {
  std::vector<WifiEnvCredentials> credentials;
  for (const auto* suffix : {"0", "9", "01", "x"}) {
    const std::string key = "WIFI_SSID_" + std::string(suffix) + "=example\nWIFI_PASSWORD_" + suffix + "=12345678\n";
    EXPECT_FALSE(parseWifiEnv(key, credentials));
  }
  EXPECT_FALSE(parseWifiEnv("WIFI_SSID_1=same\nWIFI_PASSWORD_1=12345678\nWIFI_SSID_2=same\nWIFI_PASSWORD_2=87654321\n",
                            credentials));
}

TEST(WifiEnvParser, FailureDoesNotPartiallyReplaceCredentials) {
  std::vector<WifiEnvCredentials> credentials = {{"original", "originalpass"}};
  EXPECT_FALSE(
      parseWifiEnv("WIFI_SSID_1=valid\nWIFI_PASSWORD_1=12345678\nWIFI_SSID_2=missing-password\n", credentials));
  ASSERT_EQ(credentials.size(), 1u);
  EXPECT_EQ(credentials.front().ssid, "original");
  EXPECT_EQ(credentials.front().password, "originalpass");
}

TEST(WifiEnvParser, EnforcesByteLengthsAndLiteralSpecialCharacters) {
  std::vector<WifiEnvCredentials> credentials;
  EXPECT_TRUE(
      parseWifiEnv("WIFI_SSID=" + std::string(32, 's') + "\nWIFI_PASSWORD=" + std::string(64, 'p'), credentials));
  EXPECT_FALSE(parseWifiEnv("WIFI_SSID=example\nWIFI_PASSWORD=" + std::string(65, 'p'), credentials));
  ASSERT_TRUE(parseWifiEnv("WIFI_SSID=space name\nWIFI_PASSWORD=#literal=$VALUE  \n", credentials));
  EXPECT_EQ(credentials.front().password, "#literal=$VALUE  ");
  const std::string nul = "WIFI_SSID=example\nWIFI_PASSWORD=12345678\n" + std::string(1, '\0');
  EXPECT_FALSE(parseWifiEnv(nul, credentials));
}

TEST(WifiEnvParser, RejectsMalformedLinesAndDuplicatePasswords) {
  std::vector<WifiEnvCredentials> credentials;
  EXPECT_FALSE(parseWifiEnv("missing-equals\n", credentials));
  EXPECT_FALSE(parseWifiEnv("=value\n", credentials));
  EXPECT_FALSE(parseWifiEnv("WIFI_SSID=example\nWIFI_PASSWORD=12345678\nWIFI_PASSWORD=87654321\n", credentials));
  EXPECT_FALSE(parseWifiEnv("WIFI_PASSWORD_2=12345678\n", credentials));
}

TEST(WifiEnvParser, RejectsOversizeSsid) {
  std::vector<WifiEnvCredentials> credentials;
  EXPECT_FALSE(parseWifiEnv("WIFI_SSID=" + std::string(33, 'a') + "\nWIFI_PASSWORD=\n", credentials));
}
