/**
 * @file src/video/async_frame_tracker.h
 * @brief Bounded capture timestamp and diagnostic correlation of asynchronous codec submissions and packets.
 */
#pragma once

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>

namespace video {
  class async_frame_tracker_t {
  public:
    using clock = std::chrono::steady_clock;
    struct submission_t {
      std::int64_t pts;
      bool key_requested;
      clock::time_point submitted;
      std::optional<clock::time_point> capture_timestamp {};
    };

    static constexpr std::size_t capacity = 256;

    // Return true on eviction. A missing packet is not proof of a dropped
    // frame: codec packetization can yield multiple packets or omit PTS.
    bool submit(submission_t submission) {
      const bool evicted = outstanding_.size() >= capacity;
      if (evicted) {
        outstanding_.pop_front();
      }
      outstanding_.push_back(submission);
      return evicted;
    }

    std::optional<submission_t> match(std::int64_t pts) {
      auto it = std::find_if(outstanding_.begin(), outstanding_.end(),
                             [pts](const auto &s) { return s.pts == pts; });
      if (it == outstanding_.end()) {
        return std::nullopt;
      }
      const auto submission = *it;
      outstanding_.erase(it);
      return submission;
    }

    std::size_t outstanding() const { return outstanding_.size(); }

  private:
    std::deque<submission_t> outstanding_;
  };
}  // namespace video
