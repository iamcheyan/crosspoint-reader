#pragma once

#include <cstdint>

namespace cjk_ui_font_ids {
// Runtime-only renderer IDs. The ASCII prefix makes collisions with persisted reader font IDs unlikely.
inline constexpr int SC_8 = 0x43534308;
inline constexpr int SC_10 = 0x4353430A;
inline constexpr int SC_12 = 0x4353430C;
inline constexpr int JP_8 = 0x4A504A08;
inline constexpr int JP_10 = 0x4A504A0A;
inline constexpr int JP_12 = 0x4A504A0C;
}  // namespace cjk_ui_font_ids
