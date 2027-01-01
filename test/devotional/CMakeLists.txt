add_executable(DevotionalTest
  DevotionalCalendarTest.cpp
  ${REPO_ROOT}/lib/Devotional/DevotionalCalendar.cpp
  ${REPO_ROOT}/lib/FsHelpers/FsHelpers.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
)

target_include_directories(DevotionalTest PRIVATE
  ${REPO_ROOT}/test/fs_helpers/stubs
  ${REPO_ROOT}/lib/Devotional
  ${REPO_ROOT}/lib/FsHelpers
  ${REPO_ROOT}/lib/Utf8
)

target_link_libraries(DevotionalTest PRIVATE crosspoint_test_common GTest::gtest_main)

gtest_discover_tests(DevotionalTest)
