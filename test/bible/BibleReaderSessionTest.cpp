#include <gtest/gtest.h>

#include "ReaderSession.h"

namespace {
constexpr uint32_t S = 1000;

ReaderSession started() {
  ReaderSession session;
  session.onRenderComplete(10 * S, 1000, true, 500);
  return session;
}

void move(ReaderSession& session, const uint32_t ms) {
  session.noteTurn(true, true);
  session.onRenderComplete(ms, 5000, false, 900);
}
}  // namespace

TEST(BibleReaderSession, MoveAfterPauseCountsOnlyTimeBefore) {
  ReaderSession session = started();
  session.pause(40 * S);
  move(session, 400 * S);
  EXPECT_EQ(session.durationSeconds(), 30u);
  EXPECT_EQ(session.startTime(), 1000);
  EXPECT_TRUE(session.startFromChip());
  move(session, 410 * S);
  EXPECT_EQ(session.durationSeconds(), 40u);
}

TEST(BibleReaderSession, CancellingCarriesTimeAndStart) {
  ReaderSession session = started();
  session.pause(40 * S);
  session.onRenderComplete(400 * S, 1390, false, 700);
  EXPECT_EQ(session.durationSeconds(), 0u);
  move(session, 410 * S);
  EXPECT_EQ(session.durationSeconds(), 40u);
  EXPECT_EQ(session.startTime(), 1000);
  EXPECT_TRUE(session.startFromChip());
  EXPECT_EQ(session.startProgressBp(), 500);
}

TEST(BibleReaderSession, AJumpStartsANewPage) {
  ReaderSession session = started();
  session.pause(40 * S);
  session.jumped();
  session.onRenderComplete(400 * S, 1390, true, 700);
  move(session, 410 * S);
  EXPECT_EQ(session.durationSeconds(), 10u);
  EXPECT_EQ(session.startTime(), 1390);
  EXPECT_EQ(session.startProgressBp(), 700);
}

TEST(BibleReaderSession, RepeatedPauseChangesNothing) {
  ReaderSession session = started();
  session.pause(40 * S);
  session.pause(90 * S);
  move(session, 400 * S);
  EXPECT_EQ(session.durationSeconds(), 30u);
}

TEST(BibleReaderSession, LimitsApplyToTheTotal) {
  ReaderSession brief = started();
  brief.pause(11 * S);
  brief.onRenderComplete(100 * S, 1100, false, 500);
  move(brief, 101 * S);
  EXPECT_EQ(brief.durationSeconds(), 2u);

  ReaderSession tooBrief = started();
  tooBrief.pause(11 * S);
  move(tooBrief, 100 * S);
  EXPECT_EQ(tooBrief.durationSeconds(), 0u);

  ReaderSession lengthy = started();
  lengthy.pause(1510 * S);
  lengthy.onRenderComplete(2000 * S, 3000, false, 500);
  move(lengthy, 3000 * S);
  EXPECT_EQ(lengthy.durationSeconds(), 1800u);
}

TEST(BibleReaderSession, ClosingWhilePausedAddsNothing) {
  ReaderSession session = started();
  session.pause(100 * S);
  EXPECT_EQ(session.durationSeconds(), 0u);
  session.reset();
  session.pause(200 * S);
  session.onRenderComplete(300 * S, 2000, false, 500);
  move(session, 320 * S);
  EXPECT_EQ(session.durationSeconds(), 20u);
  EXPECT_EQ(session.startTime(), 2000);
}
