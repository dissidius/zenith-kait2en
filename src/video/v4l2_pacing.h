/**
 * @file src/video/v4l2_pacing.h
 * @brief Per-session submission and recovery pacing for asynchronous V4L2 encoders.
 */
#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>

namespace video {
  class v4l2_pacing_t {
  public:
    using clock = std::chrono::steady_clock;

    explicit v4l2_pacing_t(clock::duration frame_period,
                           clock::duration key_interval = std::chrono::milliseconds(100),
                           bool adaptive = false):
        frame_period_(frame_period),
        key_interval_(key_interval),
        adaptive_(adaptive) {}

    // Keep the most recent recovery demand pending rather than discarding a
    // request that arrived within the cooldown. The first frame is a keyframe.
    struct counters_t {
      std::uint64_t idr_events {}, invalidation_events {}, coalesced_events {}, grants {};
    };

    void request_keyframe(bool invalidation = false) {
      if (invalidation) {
        ++counters_.invalidation_events;
      } else {
        ++counters_.idr_events;
      }
      if (pending_keyframe_) {
        ++counters_.coalesced_events;
      }
      pending_keyframe_ = true;
    }

    const counters_t &counters() const { return counters_; }
    bool pending_keyframe() const { return pending_keyframe_; }
    bool degraded() const { return degraded_; }

    clock::duration effective_key_interval() const {
      if (!adaptive_ || !degraded_) {
        return key_interval_;
      }
      // The parser bounds the base to 100-1000ms. Never shorten it,
      // never extend it by more than 250ms, and cap at 1000ms.
      return std::max(key_interval_, std::min(
        key_interval_ + std::chrono::milliseconds(250),
        clock::duration(std::chrono::milliseconds(1000))));
    }

    // Use deltas, not the accumulating unmatched correlation table.
    // A deficit is a diagnostic signal, not proof of a lost video frame.
    // Called at roughly one-second intervals on the encode thread.
    void observe_health(std::uint64_t accepted, std::uint64_t matched, std::uint64_t grants) {
      if (!adaptive_) {
        return;
      }
      const auto deficit = accepted > matched ? accepted - matched : 0;
      // Require enough traffic, a recent forced-keyframe grant, and at
      // least 3 missing correlations or 5% (whichever is larger).
      const auto threshold = std::max<std::uint64_t>(3, accepted / 20 + (accepted % 20 != 0));
      if (accepted >= 20 && grants != 0 && deficit >= threshold) {
        degraded_ = true;
        healthy_windows_ = 0;
      } else if (degraded_ && ++healthy_windows_ >= 2) {
        degraded_ = false;
        healthy_windows_ = 0;
      }
    }

    bool take_keyframe(clock::time_point now) {
      if (!pending_keyframe_ || (last_keyframe_ && now - *last_keyframe_ < effective_key_interval())) {
        return false;
      }
      pending_keyframe_ = false;
      last_keyframe_ = now;
      ++counters_.grants;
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
    bool adaptive_ = false;
    bool degraded_ = false;
    unsigned healthy_windows_ = 0;
    counters_t counters_;
  };
}  // namespace video
