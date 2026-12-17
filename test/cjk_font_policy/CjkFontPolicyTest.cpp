#include <gtest/gtest.h>

#include "CjkFontPolicy.h"

TEST(CjkFontPolicyTest, MapsSimplifiedChineseToFullSansFamily) {
  EXPECT_STREQ(cjk_font_policy::familyForLanguage("ZH"), "NotoSansSC");
}

TEST(CjkFontPolicyTest, MapsJapaneseToFullSansFamily) {
  EXPECT_STREQ(cjk_font_policy::familyForLanguage("JA"), "NotoSansJP");
}

TEST(CjkFontPolicyTest, LeavesOtherAndUnknownLanguagesWithoutAutomaticFont) {
  EXPECT_EQ(cjk_font_policy::familyForLanguage("EN"), nullptr);
  EXPECT_EQ(cjk_font_policy::familyForLanguage("zh-Hans"), nullptr);
  EXPECT_EQ(cjk_font_policy::familyForLanguage(nullptr), nullptr);
}

TEST(CjkFontPolicyTest, RequiresAllReaderSizesForAutomaticReadiness) {
  EXPECT_TRUE(cjk_font_policy::hasCompleteReaderSizes(true, true, true, true));
  EXPECT_FALSE(cjk_font_policy::hasCompleteReaderSizes(false, true, true, true));
  EXPECT_FALSE(cjk_font_policy::hasCompleteReaderSizes(true, false, true, true));
  EXPECT_FALSE(cjk_font_policy::hasCompleteReaderSizes(true, true, false, true));
  EXPECT_FALSE(cjk_font_policy::hasCompleteReaderSizes(true, true, true, false));
}

TEST(CjkFontPolicyTest, ChangesOnlyDefaultOrManagedReaderFamilies) {
  EXPECT_TRUE(cjk_font_policy::canSelectReaderFamily(nullptr));
  EXPECT_TRUE(cjk_font_policy::canSelectReaderFamily(""));
  EXPECT_TRUE(cjk_font_policy::canSelectReaderFamily("NotoSansSC"));
  EXPECT_TRUE(cjk_font_policy::canSelectReaderFamily("NotoSansJP"));
  EXPECT_FALSE(cjk_font_policy::canSelectReaderFamily("Literata"));
}

TEST(CjkFontPolicyTest, RespectsAnExplicitReaderFontChoice) {
  EXPECT_FALSE(cjk_font_policy::canSelectReaderFamily("NotoSansSC", true));
  EXPECT_FALSE(cjk_font_policy::canSelectReaderFamily("NotoSansJP", true));
  EXPECT_FALSE(cjk_font_policy::canSelectReaderFamily("", true));
  EXPECT_TRUE(cjk_font_policy::canSelectReaderFamily("NotoSansSC", false));
}

TEST(CjkFontPolicyTest, DeliberateDeletionSuppressesOnlyThatDefaultFamily) {
  EXPECT_EQ(cjk_font_policy::suppressionBit("NotoSansSC"), 1);
  EXPECT_EQ(cjk_font_policy::suppressionBit("NotoSansJP"), 2);
  EXPECT_EQ(cjk_font_policy::suppressionBit("other"), 0);
  EXPECT_TRUE(cjk_font_policy::shouldDownloadAutomatically("NotoSansSC", 0, "", false));
  EXPECT_FALSE(cjk_font_policy::shouldDownloadAutomatically("NotoSansSC", 1, "", false));
  EXPECT_TRUE(cjk_font_policy::shouldDownloadAutomatically("NotoSansJP", 1, "", false));
  EXPECT_FALSE(cjk_font_policy::shouldDownloadAutomatically("NotoSansJP", 2, "", false));
  EXPECT_FALSE(cjk_font_policy::shouldDownloadAutomatically("NotoSansSC", 0, "", true));
  EXPECT_FALSE(cjk_font_policy::shouldDownloadAutomatically("other", 0, "", false));
}

TEST(CjkFontPolicyTest, RecognizesOnlyAutomaticallyManagedReaderFonts) {
  EXPECT_TRUE(cjk_font_policy::isManagedFamily("NotoSansSC"));
  EXPECT_TRUE(cjk_font_policy::isManagedFamily("NotoSansJP"));
  EXPECT_FALSE(cjk_font_policy::isManagedFamily("Literata"));
  EXPECT_FALSE(cjk_font_policy::isManagedFamily(""));
  EXPECT_FALSE(cjk_font_policy::isManagedFamily(nullptr));
}
