#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>

#include "LaterReadingActivity.h"
#include "WifiCredentialStore.h"
#include "components/ReadingBar.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "later/LaterReadingText.h"
#include "later/ReadingGrid.h"

namespace fui = freeink::ui;

namespace {
fui::Rect box(int x, int y, int w, int h) {
  return {static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(w), static_cast<int16_t>(h)};
}
}  // namespace

void LaterReadingActivity::buildReadingGrid(UiScreen& screen) {
  const auto safe = screen.frame().safeRect();
  auto& target = screen.target();
  auto small = screen.theme().smallText;
  auto body = screen.theme().bodyText;
  const int titleH = target.lineHeight(body.font);
  const int metaH = target.lineHeight(small.font);
  const int band = std::max(52, metaH + 14);
  const int top = safe.y + band;
  const int available = safe.height - band - readingBar::height(renderer);
  const int selection = ringPos();
  const auto black = fui::Paint::solid(fui::Color::Black);
  auto label = small;
  label.align = fui::TextAlign::Center;
  // Give the two words more space than the three icons.
  constexpr int edges[] = {0, 25, 53, 69, 85, 100};
  for (int i = 0; i < tabCount(); ++i) {
    const int x = safe.x + safe.width * edges[i] / 100;
    const int w = safe.x + safe.width * edges[i + 1] / 100 - x;
    const auto rect = box(x, safe.y, w, band - 2);
    if (const auto icon = tabIcon(i)) {
      target.bitmap(rect, icon, fui::BitmapMode::Center, black);
    } else {
      target.text(box(x, safe.y, w - (i == 0 ? 14 : 0), band - 2), tabLabel(i), label);
      if (i == 0) {
        const int mid = safe.y + band / 2;
        for (int j = 0; j < 5; ++j)
          renderer.drawLine(x + w - 18 - j, mid + (recentAscending_ ? j - 2 : 2 - j), x + w - 18 + j,
                            mid + (recentAscending_ ? j - 2 : 2 - j));
      }
    }
    if (i == tab_) renderer.fillRect(x + 14, top - 4, w - 28, 4);
  }
  renderer.drawLine(safe.x, top - 1, safe.right() - 1, top - 1);
  if (busy_ || syncResultVisible_) {
    if (!syncDetail_.empty())
      UITheme::drawCenteredWrappedText(renderer, Rect{safe.x, top + available / 3, safe.width, available / 3},
                                       SMALL_FONT_ID, syncDetail_.c_str(), 4);
    readingBar::draw(renderer, statusMessage_.c_str());
    return;
  }
  if (tab_ == 3) {
    const auto& config = LATER_READING.config();
    const std::string repo = "https://github.com/" + config.owner + "/" + config.repository;
    const std::string branch = std::string(later::uiText(later::UiText::Ref)) + ": " + config.ref;
    const std::string wifi = WIFI_STORE.getLastConnectedSsid();
    const std::string articleCount =
        std::to_string(LATER_READING.articles().size()) + " " + later::uiText(later::UiText::SyncArticleCount);
    const int infoLine = target.lineHeight(small.font);
    const int buttonH = std::max(46, titleH + 18);
    const int buttonY = top + available - buttonH - 8;
    int y = top + 6;
    const int infoWidth = safe.width - 24;
    const int infoX = safe.x + 12;
    const auto drawInfo = [&](const later::UiText label, const std::string& value, const int maxLines) {
      target.text(box(infoX, y, infoWidth, infoLine), later::uiText(label), small);
      y += infoLine;
      const int valueHeight = std::min(infoLine * maxLines, std::max(infoLine, buttonY - y - 2));
      UITheme::drawCenteredWrappedText(renderer, Rect{infoX, y, infoWidth, valueHeight}, SMALL_FONT_ID, value.c_str(),
                                       std::max(1, valueHeight / infoLine));
      y += valueHeight + 2;
    };
    drawInfo(later::UiText::Repository, repo, 2);
    drawInfo(later::UiText::Ref, branch, 2);
    drawInfo(later::UiText::LastWifi, wifi.empty() ? "—" : wifi, 2);
    drawInfo(later::UiText::SavedArticles, articleCount, 1);
    renderer.fillRect(infoX, buttonY, infoWidth, buttonH);
    auto button = body;
    button.align = fui::TextAlign::Center;
    button.inverted = true;
    target.text(box(infoX, buttonY, infoWidth, buttonH), later::uiText(later::UiText::CheckUpdates), button);
    readingBar::draw(renderer, statusMessage_.empty() ? later::uiText(later::UiText::Sync) : statusMessage_.c_str());
    return;
  }
  const bool menu = tab_ == 4;
  const bool categories = tab_ == 1 && !categoryOpen_;
  const bool singleLine = categories || menu;
  const int count = singleLine ? listCount() : static_cast<int>(visibleArticles_.size());
  const int minRow = singleLine ? std::max(60, titleH + 16) : std::max(84, titleH + metaH + 14);
  const later::ReadingGrid grid(available, minRow, count, selection);
  if (count == 0 && !rows_.empty()) {
    UITheme::drawCenteredWrappedText(renderer, Rect{safe.x, top + available / 3, safe.width, available / 3},
                                     SMALL_FONT_ID, rows_.front().label, 3);
  }
  for (int j = 0; j < grid.capacity && grid.first + j < count; ++j) {
    const int index = grid.first + j;
    const auto& row = rows_[index];
    const int y = top + grid.edge(j);
    const int h = grid.edge(j + 1) - grid.edge(j);
    const bool selected = selection == index + 1;
    if (selected) renderer.fillRect(safe.x, y, safe.width, h);
    body.inverted = small.inverted = selected;
    const int textY = y + (h - titleH - (singleLine ? 0 : metaH + 2)) / 2;
    target.text(box(safe.x + 22, textY, safe.width - 44, titleH), row.label, body);
    if (!singleLine) target.text(box(safe.x + 22, textY + titleH + 2, safe.width - 44, metaH), row.subtitle, small);
  }
  if (menu) {
    readingBar::draw(renderer, statusMessage_.empty() ? tr(STR_OPEN) : statusMessage_.c_str());
    return;
  }
  char info[96];
  if (categories) {
    snprintf(info, sizeof(info), "%s  %d", tabLabel(1), std::max(0, count - 1));
  } else {
    const char* prefix = categoryOpen_ ? filterSummary_.c_str() : "";
    snprintf(info, sizeof(info), "%s%s%d %s", prefix, *prefix ? " · " : "", count,
             count == 1 ? tr(STR_ARTICLE_SINGLE) : tr(STR_ARTICLE_MULTIPLE));
  }
  readingBar::draw(renderer, statusMessage_.empty() ? info : statusMessage_.c_str(), grid.first / grid.capacity + 1,
                   grid.pages);
}
