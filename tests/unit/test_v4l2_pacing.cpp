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
