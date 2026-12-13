#include <gtest/gtest.h>
#include "src/video/async_frame_tracker.h"

TEST(AsyncFrameTracker, MatchesDelayedPacketsByPts) {
  video::async_frame_tracker_t tracker;
  const auto t = video::async_frame_tracker_t::clock::time_point {};
  EXPECT_FALSE(tracker.submit({1, true, t}));
  EXPECT_FALSE(tracker.submit({2, false, t}));
  auto old = tracker.match(1);
  ASSERT_TRUE(old);
  EXPECT_TRUE(old->key_requested);
  EXPECT_EQ(old->submitted, t);
  EXPECT_FALSE(tracker.match(1));
  auto next = tracker.match(2);
  ASSERT_TRUE(next);
  EXPECT_FALSE(next->key_requested);
  EXPECT_EQ(tracker.outstanding(), 0U);
}

TEST(AsyncFrameTracker, MissingAndReorderedPtsDoNotConsumeOtherSubmissions) {
  video::async_frame_tracker_t tracker;
  const auto t = video::async_frame_tracker_t::clock::time_point {};
  tracker.submit({10, true, t});
  tracker.submit({11, false, t});
  EXPECT_FALSE(tracker.match(999));
  EXPECT_EQ(tracker.outstanding(), 2U);
  ASSERT_TRUE(tracker.match(11));
  ASSERT_TRUE(tracker.match(10));
}

TEST(AsyncFrameTracker, OutstandingMemoryIsBounded) {
  video::async_frame_tracker_t tracker;
  const auto t = video::async_frame_tracker_t::clock::time_point {};
  for (std::size_t i = 0; i < tracker.capacity; ++i) {
    EXPECT_FALSE(tracker.submit({static_cast<std::int64_t>(i), false, t}));
  }
  EXPECT_TRUE(tracker.submit({999, true, t}));
  EXPECT_EQ(tracker.outstanding(), tracker.capacity);
  EXPECT_FALSE(tracker.match(0));
  ASSERT_TRUE(tracker.match(999));
}

TEST(AsyncFrameTracker, PreservesOriginalCaptureTimeForDelayedAndRepeatedFrames) {
  using clock = video::async_frame_tracker_t::clock;
  using namespace std::chrono_literals;
  video::async_frame_tracker_t tracker;
  const auto t = clock::time_point {};
  tracker.submit({20, true, t + 10ms, t + 1ms});
  tracker.submit({21, false, t + 26ms, std::nullopt});
  tracker.submit({22, false, t + 42ms, t + 33ms});
  const auto newer = tracker.match(22);
  ASSERT_TRUE(newer);
  EXPECT_EQ(newer->capture_timestamp, t + 33ms);
  const auto delayed = tracker.match(20);
  ASSERT_TRUE(delayed);
  EXPECT_EQ(delayed->capture_timestamp, t + 1ms);
  EXPECT_EQ(delayed->submitted, t + 10ms);
  const auto repeated = tracker.match(21);
  ASSERT_TRUE(repeated);
  EXPECT_FALSE(repeated->capture_timestamp);
  EXPECT_FALSE(tracker.match(20));
}

TEST(AsyncFrameTracker, ReportsOldOutstandingWithoutLosingDelayedTimestamp) {
  using namespace std::chrono_literals;
  using clock = video::async_frame_tracker_t::clock;
  const auto t = clock::time_point {};
  video::async_frame_tracker_t tracker;
  tracker.submit({1, false, t, t});
  tracker.submit({2, false, t + 900ms, t + 850ms});
  auto age = tracker.age_summary(t + 1s, 1s);
  EXPECT_EQ(age.overdue, 1U);
  EXPECT_EQ(age.oldest, 1s);
  EXPECT_EQ(tracker.outstanding(), 2U);
  EXPECT_EQ(tracker.accepted(), 2U);
  auto late = tracker.match(1);
  ASSERT_TRUE(late);
  EXPECT_EQ(late->capture_timestamp, t);
  EXPECT_EQ(tracker.matched(), 1U);
  EXPECT_EQ(tracker.evicted(), 0U);
  age = tracker.age_summary(t + 1s, 1s);
  EXPECT_EQ(age.overdue, 0U);
  EXPECT_EQ(age.oldest, 100ms);
}

TEST(AsyncFrameTracker, LifetimeAccountingSeparatesEvictionAndOutstanding) {
  video::async_frame_tracker_t tracker;
  const auto t = video::async_frame_tracker_t::clock::time_point {};
  for (std::size_t i = 0; i <= tracker.capacity; ++i) {
    tracker.submit({static_cast<std::int64_t>(i), false, t});
  }
  EXPECT_EQ(tracker.evicted(), 1U);
  EXPECT_FALSE(tracker.match(0));
  ASSERT_TRUE(tracker.match(1));
  EXPECT_EQ(tracker.matched(), 1U);
  EXPECT_EQ(tracker.accepted(), tracker.matched() + tracker.evicted() + tracker.outstanding());
}

TEST(AsyncFrameTracker, SeparatesRequestedKeyAndNormalLifetimeAccounting) {
  video::async_frame_tracker_t tracker;
  const auto now = video::async_frame_tracker_t::clock::time_point {};
  tracker.submit({0, true, now});
  tracker.submit({1, false, now});
  for (std::size_t i = 2; i <= tracker.capacity; ++i) {
    tracker.submit({static_cast<std::int64_t>(i), i == 2, now});
  }
  EXPECT_EQ(tracker.accepted_keys(), 2U);
  EXPECT_EQ(tracker.evicted_keys(), 1U);
  ASSERT_TRUE(tracker.match(2));
  ASSERT_TRUE(tracker.match(1));
  EXPECT_EQ(tracker.matched_keys(), 1U);
  EXPECT_EQ(tracker.accepted_keys() - tracker.matched_keys() - tracker.evicted_keys(), 0U);
  EXPECT_EQ(tracker.matched() - tracker.matched_keys(), 1U);
}
