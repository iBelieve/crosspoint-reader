add_executable(ServiceAccessTest
  ServiceAccessTest.cpp
  ${REPO_ROOT}/lib/ServiceAccess/ServiceAccess.cpp
)

target_include_directories(ServiceAccessTest PRIVATE ${REPO_ROOT}/lib/ServiceAccess)

target_link_libraries(ServiceAccessTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(ServiceAccessTest)
