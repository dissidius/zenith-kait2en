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
