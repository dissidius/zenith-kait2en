/**
 * @file src/video/v4l2_init_recovery.h
 * @brief Bounded initialization retries for an observed Apple T2 Sidecar.
 */
#pragma once
#include <chrono>
#include <optional>

namespace video {
  class v4l2_init_recovery_t {
  public:
    using clock = std::chrono::steady_clock;
    enum class decision { wait, retry, stop };

    bool active() const { return deadline_.has_value(); }
    unsigned attempts() const { return attempts_; }

    // Subsequent failures cannot extend the recovery window.
    void begin(clock::time_point now) {
      if (!active()) {
        deadline_ = now + std::chrono::seconds(5);
        next_ = now + std::chrono::milliseconds(250);
        attempts_ = 0;
      }
    }

    decision poll(clock::time_point now, bool device_present) {
      if (!deadline_ || now >= *deadline_ || attempts_ >= 3) {
        return decision::stop;
      }
      if (!device_present || now < next_) {
        return decision::wait;
      }
      ++attempts_;
      next_ = now + std::chrono::milliseconds(250);
      return decision::retry;
    }

    void reset() {
      deadline_.reset();
      attempts_ = 0;
    }

  private:
    std::optional<clock::time_point> deadline_;
    clock::time_point next_ {};
    unsigned attempts_ = 0;
  };
}  // namespace video
