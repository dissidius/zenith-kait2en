#include <chrono>
#include <gtest/gtest.h>

#include "src/video/v4l2_pacing.h"

using namespace std::chrono_literals;

TEST(V4L2Pacing, FirstKeyframeIsImmediateAndBurstIsCoalesced) {
  video::v4l2_pacing_t p {16ms};
  const auto t = video::v4l2_pacing_t::clock::time_point {};
  EXPECT_TRUE(p.take_keyframe(t));
  EXPECT_FALSE(p.take_keyframe(t));
  for (int i = 0; i < 20; ++i) {
    p.request_keyframe();
    EXPECT_FALSE(p.take_keyframe(t + 5ms * i));
  }
  EXPECT_TRUE(p.take_keyframe(t + 100ms));
  EXPECT_FALSE(p.take_keyframe(t + 200ms));
}

TEST(V4L2Pacing, LateRecoveryDemandIsNotLost) {
  video::v4l2_pacing_t p {16ms};
  const auto t = video::v4l2_pacing_t::clock::time_point {};
  ASSERT_TRUE(p.take_keyframe(t));
  p.request_keyframe();
  EXPECT_FALSE(p.take_keyframe(t + 99ms));
  EXPECT_TRUE(p.take_keyframe(t + 100ms));
  p.request_keyframe();
  EXPECT_FALSE(p.take_keyframe(t + 101ms));
  EXPECT_TRUE(p.take_keyframe(t + 200ms));
}

TEST(V4L2Pacing, SlowSubmissionDoesNotCreateCatchupBurst) {
  video::v4l2_pacing_t p {16ms};
  const auto t = video::v4l2_pacing_t::clock::time_point {};
  EXPECT_FALSE(p.next_submission());
  p.mark_submission(t);
  ASSERT_TRUE(p.next_submission());
  EXPECT_EQ(*p.next_submission(), t + 16ms);
  p.mark_submission(t + 250ms);
  EXPECT_EQ(*p.next_submission(), t + 266ms);
}

TEST(V4L2Pacing, ConfigurableRecoveryIntervalsRetainPendingDemand) {
  const auto t = video::v4l2_pacing_t::clock::time_point {};
  for (auto interval : {100ms, 250ms, 500ms, 1000ms}) {
    video::v4l2_pacing_t p {16ms, interval};
    ASSERT_TRUE(p.take_keyframe(t));
    p.request_keyframe();
    EXPECT_FALSE(p.take_keyframe(t + interval - 1ms));
    EXPECT_TRUE(p.take_keyframe(t + interval));
    EXPECT_FALSE(p.take_keyframe(t + interval * 2));
  }
}

TEST(V4L2Pacing, RecoveryCountersDistinguishMailboxEventsAndGrants) {
  video::v4l2_pacing_t p {16ms, 500ms};
  const auto t = video::v4l2_pacing_t::clock::time_point {};
  ASSERT_TRUE(p.take_keyframe(t));
  p.request_keyframe();
  p.request_keyframe(true);
  p.request_keyframe();
  EXPECT_EQ(p.counters().idr_events, 2u);
  EXPECT_EQ(p.counters().invalidation_events, 1u);
  EXPECT_EQ(p.counters().coalesced_events, 2u);
  EXPECT_EQ(p.counters().grants, 1u);
  EXPECT_TRUE(p.pending_keyframe());
  EXPECT_FALSE(p.take_keyframe(t + 499ms));
  EXPECT_TRUE(p.take_keyframe(t + 500ms));
  EXPECT_FALSE(p.pending_keyframe());
  EXPECT_EQ(p.counters().grants, 2u);
}

TEST(V4L2Pacing, AdaptiveRecoveryRetainsPendingAndReturnsToBase) {
  video::v4l2_pacing_t p {16ms, 500ms, true};
  const auto t = video::v4l2_pacing_t::clock::time_point {};
  ASSERT_TRUE(p.take_keyframe(t));
  p.observe_health(60, 53, 2);
  EXPECT_TRUE(p.degraded());
  EXPECT_EQ(p.effective_key_interval(), 750ms);
  p.request_keyframe();
  EXPECT_FALSE(p.take_keyframe(t + 500ms));
  p.request_keyframe(true);
  EXPECT_FALSE(p.take_keyframe(t + 749ms));
  EXPECT_TRUE(p.take_keyframe(t + 750ms));
  p.observe_health(60, 60, 1);
  EXPECT_TRUE(p.degraded());
  p.observe_health(60, 61, 1);
  EXPECT_FALSE(p.degraded());
  EXPECT_EQ(p.effective_key_interval(), 500ms);
  p.request_keyframe();
  EXPECT_TRUE(p.take_keyframe(t + 1250ms));
}

TEST(V4L2Pacing, AdaptiveRecoveryIsOptInAndDoesNotReactToOldDeficit) {
  video::v4l2_pacing_t fixed {16ms, 500ms};
  fixed.observe_health(60, 20, 3);
  EXPECT_EQ(fixed.effective_key_interval(), 500ms);
  EXPECT_FALSE(fixed.degraded());
  video::v4l2_pacing_t p {16ms, 500ms, true};
  p.observe_health(60, 20, 0);
  p.observe_health(60, 58, 2);
  p.observe_health(10, 0, 1);
  EXPECT_FALSE(p.degraded());
  p.observe_health(60, 57, 1);
  EXPECT_TRUE(p.degraded());
}

TEST(V4L2Pacing, RepeatedRecoveryPressureCannotExtendCooldownWithoutBound) {
  video::v4l2_pacing_t p {16ms, 900ms, true};
  const auto t = video::v4l2_pacing_t::clock::time_point {};
  ASSERT_TRUE(p.take_keyframe(t));
  for (int i = 1; i < 10; ++i) {
    p.observe_health(60, 30, 2);
    p.request_keyframe();
    EXPECT_EQ(p.effective_key_interval(), 1000ms);
    EXPECT_FALSE(p.take_keyframe(t + i * 100ms));
  }
  EXPECT_TRUE(p.take_keyframe(t + 1000ms));
}
