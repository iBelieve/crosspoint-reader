add_executable(FlashcardsTest
  CardFileTest.cpp
  AnswerLogTest.cpp
  CardSyncTest.cpp
  StudyQueueTest.cpp
  ${REPO_ROOT}/lib/Flashcards/AnswerLog.cpp
  ${REPO_ROOT}/lib/Flashcards/CardFile.cpp
  ${REPO_ROOT}/lib/Flashcards/CardSync.cpp
  ${REPO_ROOT}/lib/Flashcards/FlashcardFormat.cpp
  ${REPO_ROOT}/lib/Flashcards/StudyQueue.cpp
)

target_include_directories(FlashcardsTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs
  ${REPO_ROOT}/lib/Flashcards
  ${REPO_ROOT}/lib/Memory
)

target_compile_definitions(FlashcardsTest PRIVATE
  FLASHCARDS_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
)

target_link_libraries(FlashcardsTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(FlashcardsTest)
