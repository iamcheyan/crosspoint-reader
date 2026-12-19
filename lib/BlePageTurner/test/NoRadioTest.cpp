// A build without BLE links NoRadio.cpp: every call answers, nothing ever starts.

#include <gtest/gtest.h>

#include "BlePageTurner.h"
#include "Runtime.h"

TEST(BlePageTurnerNoRadioTest, NothingStartsAndEveryCallAnswers) {
  bleturner::detail::resetForTests();
  // Hosts without the radio may never call begin(): the module answers with its defaults.
  EXPECT_FALSE(bleturner::switchOn());
  EXPECT_TRUE(bleturner::beforeScreenChange());
  EXPECT_TRUE(bleturner::beforeSleep(100));
  EXPECT_FALSE(bleturner::holdsHeap());
  EXPECT_EQ(bleturner::beforeChapterBuild(), bleturner::BuildRelease::NotHeld);
  const bleturner::Status st = bleturner::status();
  EXPECT_FALSE(st.compiledIn);
  EXPECT_FALSE(st.running || st.starting || st.stopping);
}

TEST(BlePageTurnerNoRadioTest, SavedEnabledConfigStaysInertInReader) {
  bleturner::detail::resetForTests();
  bleturner::Config cfg{};
  cfg.enabled = 1;
  snprintf(cfg.peerAddr, sizeof(cfg.peerAddr), "aa:bb:cc:dd:ee:ff");
  bleturner::Host host{};
  host.heap = [] { return bleturner::Heap{60000, 30000}; };
  host.yieldForRadio = [] { return true; };
  bleturner::begin(host, cfg);

  bleturner::Scene scene{};
  scene.where = bleturner::Where::Reader;
  scene.visit = 1;
  scene.pageShown = true;
  EXPECT_FALSE(bleturner::tick(scene));
  EXPECT_FALSE(bleturner::holdsHeap());
  EXPECT_EQ(bleturner::beforeChapterBuild(), bleturner::BuildRelease::NotHeld);
  EXPECT_EQ(bleturner::linkNote(), bleturner::LinkNote::None);
  EXPECT_EQ(bleturner::why(), bleturner::Why::Off);
}
