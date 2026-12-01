/**
 * @file src/video/v4l2_pacing.h
 * @brief Per-session submission and recovery pacing for asynchronous V4L2 encoders.
 */
#pragma once

#include <chrono>
#include <optional>

namespace video {
  class v4l2_pacing_t {
  public:
    using clock = std::chrono::steady_clock;

    explicit v4l2_pacing_t(clock::duration frame_period,
                           clock::duration key_interval = std::chrono::milliseconds(100)):
        frame_period_(frame_period),
        key_interval_(key_interval) {}

    // Keep the most recent recovery demand pending rather than discarding a
    // request that arrived within the cooldown. The first frame is a keyframe.
    void request_keyframe() { pending_keyframe_ = true; }

    bool take_keyframe(clock::time_point now) {
      if (!pending_keyframe_ || (last_keyframe_ && now - *last_keyframe_ < key_interval_)) {
        return false;
      }
      pending_keyframe_ = false;
      last_keyframe_ = now;
      return true;
    }

    std::optional<clock::time_point> next_submission() const {
      if (!last_submission_) {
        return std::nullopt;
      }
      return *last_submission_ + frame_period_;
    }

    // Use the actual submission start, not a catch-up schedule. A blocked
    // encoder must not accumulate a debt of immediately due submissions.
    void mark_submission(clock::time_point now) { last_submission_ = now; }

  private:
    clock::duration frame_period_;
    clock::duration key_interval_;
    std::optional<clock::time_point> last_submission_;
    std::optional<clock::time_point> last_keyframe_;
    bool pending_keyframe_ = true;
  };
}  // namespace video
