#include <gtest/gtest.h>
#include "src/video/v4l2_init_recovery.h"
#include "src/video/t2_sidecar_identity.h"

using recovery_t = video::v4l2_init_recovery_t;
using namespace std::chrono_literals;

TEST(V4L2InitRecovery, WaitsForDeviceWithoutConsumingAttempts) {
  recovery_t recovery;
  const auto t = recovery_t::clock::time_point {};
  recovery.begin(t);
  EXPECT_EQ(recovery.poll(t, true), recovery_t::decision::wait);
  EXPECT_EQ(recovery.poll(t + 250ms, false), recovery_t::decision::wait);
  EXPECT_EQ(recovery.poll(t + 2900ms, false), recovery_t::decision::wait);
  EXPECT_EQ(recovery.attempts(), 0U);
  EXPECT_EQ(recovery.poll(t + 3s, true), recovery_t::decision::retry);
  EXPECT_EQ(recovery.attempts(), 1U);
  EXPECT_EQ(recovery.poll(t + 3100ms, true), recovery_t::decision::wait);
}

TEST(V4L2InitRecovery, LimitsAttemptsAndDoesNotExtendDeadline) {
  recovery_t recovery;
  const auto t = recovery_t::clock::time_point {};
  recovery.begin(t);
  EXPECT_EQ(recovery.poll(t + 250ms, true), recovery_t::decision::retry);
  recovery.begin(t + 300ms);
  EXPECT_EQ(recovery.poll(t + 500ms, true), recovery_t::decision::retry);
  EXPECT_EQ(recovery.poll(t + 750ms, true), recovery_t::decision::retry);
  EXPECT_EQ(recovery.poll(t + 1s, true), recovery_t::decision::stop);
  EXPECT_EQ(recovery.attempts(), 3U);
  recovery.reset();
  EXPECT_FALSE(recovery.active());
  recovery.begin(t + 10s);
  EXPECT_EQ(recovery.poll(t + 10250ms, true), recovery_t::decision::retry);
}

TEST(V4L2InitRecovery, TimesOutEvenIfDeviceNeverReturns) {
  recovery_t recovery;
  const auto t = recovery_t::clock::time_point {};
  recovery.begin(t);
  recovery.begin(t + 4s);
  EXPECT_EQ(recovery.poll(t + 4999ms, false), recovery_t::decision::wait);
  EXPECT_EQ(recovery.poll(t + 5s, true), recovery_t::decision::stop);
  EXPECT_EQ(recovery.attempts(), 0U);
}

TEST(T2SidecarIdentity, MatchesActualKernelIdentity) {
  EXPECT_TRUE(video::is_t2_sidecar_identity("t2-sidecar", "t2-sidecar"));
  EXPECT_TRUE(video::is_t2_sidecar_identity("t2-sidecar", ""));
  EXPECT_TRUE(video::is_t2_sidecar_identity("Apple T2 Sidecar Encoder", "t2-sidecar"));
  EXPECT_TRUE(video::is_t2_sidecar_identity("Apple T2 Sidecar Encoder", ""));
  EXPECT_TRUE(video::is_t2_sidecar_identity("", "t2-sidecar"));
}
TEST(T2SidecarIdentity, RejectsOtherDevicesAndConflictingDriver) {
  EXPECT_FALSE(video::is_t2_sidecar_identity("apple-ave-enc", ""));
  EXPECT_FALSE(video::is_t2_sidecar_identity("FaceTime HD Camera (Built-in): ", "uvcvideo"));
  EXPECT_FALSE(video::is_t2_sidecar_identity("t2-sidecar", "uvcvideo"));
  EXPECT_FALSE(video::is_t2_sidecar_identity("t2-sidecar-other", ""));
  EXPECT_FALSE(video::is_t2_sidecar_identity("", ""));
}
