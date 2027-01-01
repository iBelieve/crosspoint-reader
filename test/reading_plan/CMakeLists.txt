add_executable(ReadingPlanTest
  PlanGuideTest.cpp
  PlanProgressTest.cpp
  PlanScheduleTest.cpp
  ReadingPlanTest.cpp
  ${REPO_ROOT}/lib/Bible/BibleIndex.cpp
  ${REPO_ROOT}/lib/ReadingPlan/PlanGuide.cpp
  ${REPO_ROOT}/lib/ReadingPlan/PlanProgress.cpp
  ${REPO_ROOT}/lib/ReadingPlan/PlanSchedule.cpp
  ${REPO_ROOT}/lib/ReadingPlan/ReadingPlan.cpp
)

target_include_directories(ReadingPlanTest PRIVATE
  ${REPO_ROOT}/lib/Bible
  ${REPO_ROOT}/lib/ReadingPlan
)

target_link_libraries(ReadingPlanTest PRIVATE
  crosspoint_test_common
  crosspoint_arduinojson
  GTest::gtest_main
)

gtest_discover_tests(ReadingPlanTest)
