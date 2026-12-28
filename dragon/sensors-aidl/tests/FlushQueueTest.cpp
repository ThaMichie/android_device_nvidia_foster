// SPDX-FileCopyrightText: 2026 The LineageOS Project
// SPDX-License-Identifier: Apache-2.0
// Host tests for FlushQueue: flush markers matched to flush() calls by FIFO position.
#include "../FlushQueue.h"

#include <gtest/gtest.h>

namespace dragon::sensors {
namespace {

constexpr int32_t kGyro = 2, kGyroUncal = 3;

// flush A, flush B, deactivate A, then A's marker and B's marker: A's marker must not
// complete B (B's pre-flush samples may still be behind it)
TEST(FlushQueueTest, CancelledEntryPopsSilently) {
    FlushQueue q;
    ASSERT_TRUE(q.push(kGyro));
    ASSERT_TRUE(q.push(kGyroUncal));
    q.cancel(kGyro);
    EXPECT_EQ(q.onMarker(), FlushQueue::kNone);
    EXPECT_EQ(q.onMarker(), kGyroUncal);
    EXPECT_EQ(q.size(), 0u);
}

// negative: without the cancel the first marker goes to the first entry, so the test above
// can tell the two behaviours apart
TEST(FlushQueueTest, WithoutCancelFirstMarkerGoesToFirstEntry) {
    FlushQueue q;
    q.push(kGyro);
    q.push(kGyroUncal);
    EXPECT_EQ(q.onMarker(), kGyro);
    EXPECT_EQ(q.onMarker(), kGyroUncal);
}

// a flush completed by the timeout, a new flush of the same sensor, then the old marker
// arrives late: it must not complete the new flush
TEST(FlushQueueTest, LateMarkerAfterTimeout) {
    FlushQueue q;
    q.push(kGyro);
    q.cancel(kGyro);  // timed out, completed by the fallback
    q.push(kGyro);    // the client flushes again
    EXPECT_EQ(q.onMarker(), FlushQueue::kNone);  // the late marker of the first flush
    EXPECT_EQ(q.onMarker(), kGyro);
}

// cancel only touches the cancelled handle's entries, all of them
TEST(FlushQueueTest, CancelKeepsOtherHandlesInOrder) {
    FlushQueue q;
    q.push(kGyro);
    q.push(kGyroUncal);
    q.push(kGyro);
    q.push(kGyroUncal);
    q.cancel(kGyro);
    EXPECT_EQ(q.onMarker(), FlushQueue::kNone);
    EXPECT_EQ(q.onMarker(), kGyroUncal);
    EXPECT_EQ(q.onMarker(), FlushQueue::kNone);
    EXPECT_EQ(q.onMarker(), kGyroUncal);
}

TEST(FlushQueueTest, MarkerNobodyAskedFor) {
    FlushQueue q;
    EXPECT_EQ(q.onMarker(), FlushQueue::kNone);
    q.push(kGyro);
    q.clear();  // buffer off: no queued marker can arrive
    EXPECT_EQ(q.onMarker(), FlushQueue::kNone);
}

// a failed marker request undoes only its own entry
TEST(FlushQueueTest, PopLastUndoesOnlyTheLastPush) {
    FlushQueue q;
    q.push(kGyro);
    q.push(kGyro);
    q.popLast();
    EXPECT_EQ(q.size(), 1u);
    EXPECT_EQ(q.onMarker(), kGyro);
}

TEST(FlushQueueTest, FullQueueRefusesPush) {
    FlushQueue q;
    for (size_t i = 0; i < FlushQueue::kMaxEntries; i++) ASSERT_TRUE(q.push(kGyro));
    EXPECT_FALSE(q.push(kGyro));
    EXPECT_EQ(q.size(), FlushQueue::kMaxEntries);
}

}  // namespace
}  // namespace dragon::sensors
