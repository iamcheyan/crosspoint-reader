#pragma once
namespace BoardConfig {
enum class InputStyle { DigitalConfirmPowerHold, Other };
inline struct {
  InputStyle inputStyle = InputStyle::Other;
} ACTIVE;
inline bool isOnePage() { return false; }
}  // namespace BoardConfig
