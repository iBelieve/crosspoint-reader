add_executable(BibleTest
  BibleIndexTest.cpp
  BibleRulesTest.cpp
  BibleStateTest.cpp
  ${REPO_ROOT}/lib/Bible/BibleIndex.cpp
  ${REPO_ROOT}/lib/Bible/BibleRules.cpp
  ${REPO_ROOT}/lib/Bible/BibleState.cpp
  ${REPO_ROOT}/lib/Bible/BibleVerses.cpp
  ${REPO_ROOT}/lib/FsHelpers/FsHelpers.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
)

target_include_directories(BibleTest PRIVATE
  ${REPO_ROOT}/test/fs_helpers/stubs
  ${REPO_ROOT}/lib/Bible
  ${REPO_ROOT}/lib/FsHelpers
  ${REPO_ROOT}/lib/Utf8
)

target_compile_definitions(BibleTest PRIVATE
  BIBLE_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
)

target_link_libraries(BibleTest PRIVATE
  crosspoint_test_common
  crosspoint_arduinojson
  GTest::gtest_main
)

gtest_discover_tests(BibleTest)

add_executable(BibleReaderSessionTest
  BibleReaderSessionTest.cpp
  ${REPO_ROOT}/src/activities/reader/ReaderSession.cpp
)
target_include_directories(BibleReaderSessionTest PRIVATE ${REPO_ROOT}/src/activities/reader)
target_compile_definitions(BibleReaderSessionTest PRIVATE CROSSPOINT_BIBLE=1)
target_link_libraries(BibleReaderSessionTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BibleReaderSessionTest)

add_executable(BibleRecentBooksTest
  BibleRecentBooksTest.cpp
  ${REPO_ROOT}/src/RecentBooksStore.cpp
  ${REPO_ROOT}/lib/Devotional/DevotionalCalendar.cpp
  ${REPO_ROOT}/lib/Bible/BibleIndex.cpp
  ${REPO_ROOT}/lib/FsHelpers/FsHelpers.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
)
target_include_directories(BibleRecentBooksTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs
  ${REPO_ROOT}/test/library_builder/stubs
  ${REPO_ROOT}/test/fs_helpers/stubs
  ${REPO_ROOT}/src
  ${REPO_ROOT}/lib/Devotional
  ${REPO_ROOT}/lib/Bible
  ${REPO_ROOT}/lib/FsHelpers
  ${REPO_ROOT}/lib/Utf8
)
target_compile_definitions(BibleRecentBooksTest PRIVATE CROSSPOINT_BIBLE=1)
target_link_libraries(BibleRecentBooksTest PRIVATE crosspoint_test_common crosspoint_arduinojson GTest::gtest_main)
gtest_discover_tests(BibleRecentBooksTest)
