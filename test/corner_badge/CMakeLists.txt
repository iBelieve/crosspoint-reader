add_executable(CornerBadgeTest
  CornerBadgeTest.cpp
  ${REPO_ROOT}/lib/CornerBadge/CornerBadge.cpp
)

target_include_directories(CornerBadgeTest PRIVATE ${REPO_ROOT}/lib/CornerBadge)

target_link_libraries(CornerBadgeTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(CornerBadgeTest)
