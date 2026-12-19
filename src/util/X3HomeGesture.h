#pragma once

#include <cstdint>

// Gesture recognizer for the X3 first front key. It does not read hardware or
// navigate; its owner must suppress raw events while pending and replay short
// taps to the same activity, or discard them on a lifecycle transition.
class X3HomeGesture {
 public:
  enum class Result { None, ShortTap, LongPress };
  explicit X3HomeGesture(uint32_t thresholdMs = 800) : thresholdMs_(thresholdMs) {}

  Result update(bool down, bool enabled, uint32_t now) {
    if (!enabled) {
      state_ = down ? State::WaitRelease : State::Idle;
      return Result::None;
    }
    switch (state_) {
      case State::WaitRelease:
        if (!down) state_ = State::Idle;
        break;
      case State::Idle:
        if (down) {
          started_ = now;
          state_ = State::Pending;
        }
        break;
      case State::Pending:
        if (!down) {
          // A delayed loop cannot know when the physical release occurred.
          // Only report a long press after observing the key still held at the
          // threshold; otherwise a brief tap during a stall could navigate away.
          state_ = State::Idle;
          return Result::ShortTap;
        }
        if (static_cast<uint32_t>(now - started_) >= thresholdMs_) {
          state_ = State::WaitRelease;
          return Result::LongPress;
        }
        break;
    }
    return Result::None;
  }

  // Drop a gesture when its original activity is no longer the input target.
  void cancel(bool down) { state_ = down ? State::WaitRelease : State::Idle; }
  bool suppressesRawKey() const { return state_ != State::Idle; }

 private:
  enum class State { Idle, Pending, WaitRelease };
  State state_ = State::Idle;
  uint32_t started_ = 0;
  uint32_t thresholdMs_;
};

// Replayed edges remain stable until their dispatch is explicitly acknowledged.
class X3HomeGestureInput {
 public:
  void update(bool down, bool enabled, uint32_t now, bool dispatchFrame = true) {
    visible_ = dispatchFrame;
    shortTap_ = false;
    const bool wasOwned = owned_;
    if (!down) bypass_ = false;
    if (!owned_ && down && !enabled) bypass_ = true;
    if (!owned_ && down && enabled && !bypass_) {
      owned_ = true;
      keyStarted_ = now;
    }
    if (owned_) {
      const auto result = gesture_.update(down, enabled, now);
      if (result == X3HomeGesture::Result::LongPress) longPress_ = true;
      if (result == X3HomeGesture::Result::ShortTap) shortTap_ = true;
      if (result == X3HomeGesture::Result::ShortTap && queuedCount_ < QueueCapacity) {
        const uint32_t elapsed = static_cast<uint32_t>(now - keyStarted_);
        // If sampling stalled past the home threshold, the physical hold
        // duration is unknown; avoid converting a short tap to another hold.
        queuedHeldMs_[(queuedHead_ + queuedCount_) % QueueCapacity] = elapsed >= 800 ? 0 : elapsed;
        ++queuedCount_;
      }
      if (!down) owned_ = false;
    }
    if (!enabled) queuedCount_ = 0;
    if (dispatchFrame && phase_ == Phase::None && queuedCount_) {
      replayHeldMs_ = queuedHeldMs_[queuedHead_];
      queuedHead_ = (queuedHead_ + 1) % QueueCapacity;
      --queuedCount_;
      phase_ = Phase::Press;
      nextToken();
    }
    suppressRaw_ = wasOwned || owned_ || phase_ != Phase::None;
  }

  bool wasShortTap() const { return shortTap_; }
  bool suppressesRawKey() const { return suppressRaw_; }
  bool wasPressed() const { return visible_ && phase_ == Phase::Press; }
  bool wasReleased() const { return visible_ && phase_ == Phase::Release; }
  bool isPressed() const { return wasPressed(); }
  bool isReplayFrame() const { return visible_ && phase_ != Phase::None; }
  uint32_t replayHeldMs() const { return replayHeldMs_; }
  // Capture immediately before activity input and acknowledge that token after
  // it returns. A stale token cannot consume an edge exposed by nested input.
  uint32_t replayToken() const { return isReplayFrame() ? token_ : 0; }
  void acknowledgeReplay(uint32_t token) {
    if (!token || phase_ == Phase::None || token != token_) return;
    phase_ = phase_ == Phase::Press ? Phase::Release : Phase::None;
    nextToken();
  }
  bool consumeLongPress() {
    const bool result = longPress_;
    longPress_ = false;
    return result;
  }
  void cancelOwner(bool down) {
    gesture_.cancel(down);
    owned_ = down;
    bypass_ = false;
    queuedCount_ = 0;
    phase_ = Phase::None;
    nextToken();
    // The current GPIO frame may still contain the old owner's release.
    suppressRaw_ = true;
    longPress_ = false;
    shortTap_ = false;
  }
  void disable() {
    if (owned_) gesture_.cancel(true);
    queuedCount_ = 0;
    longPress_ = false;
  }

 private:
  void nextToken() { token_ = token_ == UINT32_MAX ? 1 : token_ + 1; }
  enum class Phase { None, Press, Release };
  static constexpr uint8_t QueueCapacity = 8;
  X3HomeGesture gesture_;
  uint32_t keyStarted_ = 0;
  uint32_t queuedHeldMs_[QueueCapacity] = {};
  uint32_t replayHeldMs_ = 0;
  uint32_t token_ = 0;
  uint8_t queuedHead_ = 0;
  uint8_t queuedCount_ = 0;
  Phase phase_ = Phase::None;
  bool visible_ = true;
  bool owned_ = false;
  bool bypass_ = false;
  bool suppressRaw_ = false;
  bool shortTap_ = false;
  bool longPress_ = false;
};
