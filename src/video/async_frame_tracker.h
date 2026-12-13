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
      ++accepted_;
      accepted_keys_ += submission.key_requested;
      const bool evicted = outstanding_.size() >= capacity;
      if (evicted) {
        evicted_keys_ += outstanding_.front().key_requested;
        outstanding_.pop_front();
        ++evicted_;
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
      ++matched_;
      matched_keys_ += submission.key_requested;
      return submission;
    }

    std::size_t outstanding() const { return outstanding_.size(); }
    std::uint64_t accepted() const { return accepted_; }
    std::uint64_t matched() const { return matched_; }
    std::uint64_t evicted() const { return evicted_; }
    std::uint64_t accepted_keys() const { return accepted_keys_; }
    std::uint64_t matched_keys() const { return matched_keys_; }
    std::uint64_t evicted_keys() const { return evicted_keys_; }

    // Diagnostic only: do not discard a timestamp just because its packet is
    // late. Keep the bounded correlation table and report age separately.
    struct age_summary_t {
      std::size_t overdue {};
      clock::duration oldest {};
    };

    age_summary_t age_summary(clock::time_point now, clock::duration threshold) const {
      age_summary_t result;
      for (const auto &submission : outstanding_) {
        const auto age = now - submission.submitted;
        result.oldest = std::max(result.oldest, age);
        if (age >= threshold) {
          ++result.overdue;
        }
      }
      return result;
    }

  private:
    std::deque<submission_t> outstanding_;
    std::uint64_t accepted_ {}, matched_ {}, evicted_ {};
    std::uint64_t accepted_keys_ {}, matched_keys_ {}, evicted_keys_ {};
  };
}  // namespace video
