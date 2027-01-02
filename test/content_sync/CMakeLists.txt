add_executable(ContentSyncTest
  ContentSyncTest.cpp
  ${REPO_ROOT}/lib/ContentSync/ContentSync.cpp
)

target_include_directories(ContentSyncTest PRIVATE
  ${REPO_ROOT}/test/flashcards/stubs
  ${REPO_ROOT}/lib/ContentSync
)

target_link_libraries(ContentSyncTest PRIVATE
  crosspoint_test_common
  crosspoint_arduinojson
  GTest::gtest_main
)

gtest_discover_tests(ContentSyncTest)
