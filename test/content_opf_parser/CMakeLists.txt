find_package(EXPAT REQUIRED)

add_executable(ContentOpfParserTest
  ContentOpfParserTest.cpp
  BibleOpfTest.cpp
  EncryptionManifestProbeTest.cpp
  ${REPO_ROOT}/lib/Epub/Epub/parsers/ContentOpfParser.cpp
)

target_include_directories(ContentOpfParserTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs
  ${REPO_ROOT}/lib/Epub/Epub/parsers
  ${REPO_ROOT}/lib/AsciiText
  ${REPO_ROOT}/lib/XmlParserUtils
)

target_link_libraries(ContentOpfParserTest PRIVATE
  crosspoint_test_common
  EXPAT::EXPAT
  GTest::gtest_main
)

gtest_discover_tests(ContentOpfParserTest)
target_compile_definitions(ContentOpfParserTest PRIVATE BIBLE_FIXTURE_DIR="${REPO_ROOT}/test/bible/fixtures")
