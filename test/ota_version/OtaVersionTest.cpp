#include <OtaVersion.h>
#include <gtest/gtest.h>

TEST(OtaVersion, NumericCorePrecedence) {
  EXPECT_TRUE(ota_version::isNewerThan("2.1.1", "2.1.0"));
  EXPECT_TRUE(ota_version::isNewerThan("2.2.0", "2.1.0"));
  EXPECT_TRUE(ota_version::isNewerThan("3.0.0", "2.1.0"));
  EXPECT_TRUE(ota_version::isNewerThan("2.10.0", "2.9.9"));

  EXPECT_FALSE(ota_version::isNewerThan("2.1.0", "2.1.0"));
  EXPECT_FALSE(ota_version::isNewerThan("2.1.0", "2.1.1"));
  EXPECT_FALSE(ota_version::isNewerThan("2.1.9", "2.2.0"));
  EXPECT_FALSE(ota_version::isNewerThan("2.9.9", "3.0.0"));
}

TEST(OtaVersion, PrereleasePrecedence) {
  EXPECT_TRUE(ota_version::isNewerThan("2.1.0", "2.1.0-dev"));
  EXPECT_TRUE(ota_version::isNewerThan("2.1.0", "2.1.0-dev-develop-abc1234"));
  EXPECT_TRUE(ota_version::isNewerThan("2.1.0", "2.1.0-rc+abc1234"));
  EXPECT_TRUE(ota_version::isNewerThan("2.1.0", "2.1.0-rc+"));
  EXPECT_TRUE(ota_version::isNewerThan("2.1.0+build1", "2.1.0-beta"));

  EXPECT_FALSE(ota_version::isNewerThan("2.1.0-rc+abc1234", "2.1.0"));
  EXPECT_FALSE(ota_version::isNewerThan("2.1.0-dev", "2.1.0"));
  EXPECT_FALSE(ota_version::isNewerThan("2.1.0-rc+abc1234", "2.1.0-dev"));
}

TEST(OtaVersion, BuildMetadataDoesNotAffectPrecedence) {
  EXPECT_FALSE(ota_version::isNewerThan("2.1.0", "2.1.0+slim"));
  EXPECT_FALSE(ota_version::isNewerThan("2.1.0+slim", "2.1.0"));
  EXPECT_FALSE(ota_version::isNewerThan("2.1.0", "2.1.0+slim-c3"));
  EXPECT_TRUE(ota_version::isNewerThan("2.1.1", "2.1.0+slim"));
  EXPECT_FALSE(ota_version::isNewerThan("2.1.0", "2.1.1+slim"));
}

TEST(OtaVersion, ForkBuildNumberDecidesBetweenForkBuilds) {
  EXPECT_TRUE(ota_version::isNewerThan("2.1.0-ibelieve.43", "2.1.0-ibelieve.42+05c6cf8"));
  EXPECT_TRUE(ota_version::isNewerThan("2.1.0-ibelieve.100", "2.1.0-ibelieve.99+05c6cf8"));
  EXPECT_FALSE(ota_version::isNewerThan("2.1.0-ibelieve.42", "2.1.0-ibelieve.42+05c6cf8"));
  EXPECT_FALSE(ota_version::isNewerThan("2.1.0-ibelieve.41", "2.1.0-ibelieve.42+05c6cf8"));

  // An upstream version bump, a rolled-back upstream version, and a renamed fork.
  EXPECT_TRUE(ota_version::isNewerThan("2.2.0-ibelieve.43", "2.1.0-ibelieve.42+05c6cf8"));
  EXPECT_FALSE(ota_version::isNewerThan("2.2.0-ibelieve.41", "2.1.0-ibelieve.42+05c6cf8"));
  EXPECT_TRUE(ota_version::isNewerThan("2.1.0-ibelieve.43", "2.2.0-ibelieve.42+05c6cf8"));
  EXPECT_TRUE(ota_version::isNewerThan("2.1.0-selah.43", "2.1.0-ibelieve.42+05c6cf8"));
}

TEST(OtaVersion, ForkBuildIsNewerThanOtherBuildsOfTheSameVersion) {
  EXPECT_TRUE(ota_version::isNewerThan("2.1.0-ibelieve.1", "2.1.0-dev-detached-05c6cf8"));
  EXPECT_TRUE(ota_version::isNewerThan("2.1.0-ibelieve.1", "2.1.0-dev-feat.5-05c6cf8"));
  EXPECT_TRUE(ota_version::isNewerThan("2.1.0-ibelieve.1", "2.1.0-rc+05c6cf8"));
  EXPECT_TRUE(ota_version::isNewerThan("2.1.0-ibelieve.1", "2.1.0"));
  EXPECT_FALSE(ota_version::isNewerThan("2.1.0", "2.1.0-ibelieve.1+05c6cf8"));
  EXPECT_FALSE(ota_version::isNewerThan("2.1.0-ibelieve.1", "2.2.0-dev-detached-05c6cf8"));
  EXPECT_TRUE(ota_version::isNewerThan("2.2.0", "2.1.0-ibelieve.1+05c6cf8"));
}

TEST(OtaVersion, ForkBuildNumberParsing) {
  EXPECT_EQ(ota_version::forkBuildNumber("-ibelieve.42"), 42U);
  EXPECT_EQ(ota_version::forkBuildNumber("-ibelieve.42+05c6cf8"), 42U);
  for (const char* suffix : {"", "+slim", "-rc+05c6cf8", "-dev-x.5", "-dev-x.5-05c6cf8", "-.5", "-ibelieve",
                             "-ibelieve.", "-ibelieve.x", "-ibelieve.4x", "-ibelieve.-4", "-ibelieve.4.2"}) {
    EXPECT_EQ(ota_version::forkBuildNumber(suffix), 0U) << suffix;
  }
}
