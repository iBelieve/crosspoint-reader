#include <gtest/gtest.h>

#include "ServiceAccess.h"

TEST(NormalizeServiceUrl, AcceptsWhatPeopleType) {
  EXPECT_EQ(normalizeServiceUrl("cards.example.com", false), "https://cards.example.com");
  EXPECT_EQ(normalizeServiceUrl("  https://cards.example.com/ \n", false), "https://cards.example.com");
  EXPECT_EQ(normalizeServiceUrl("https://example.com:8443/cards//", false), "https://example.com:8443/cards");
}

TEST(NormalizeServiceUrl, NeverSendsTheTokenUnencrypted) {
  EXPECT_EQ(normalizeServiceUrl("http://cards.example.com", false), "");
  EXPECT_EQ(normalizeServiceUrl("http://127.0.0.1:5000", true), "http://127.0.0.1:5000");
}

TEST(NormalizeServiceUrl, RefusesWhatIsNotAnAddress) {
  for (const char* typed : {"", "  ", "https://", "https:///", "/cards", "ftp://example.com", "a b", "x.com?a=b",
                            "x.com#a", "user@x.com", "x.com\r\nHost: y"}) {
    EXPECT_EQ(normalizeServiceUrl(typed, true), "") << typed;
  }
}

TEST(NormalizeToken, RemovesOnlySurroundingSpaces) {
  EXPECT_EQ(normalizeToken(" abc123\n"), "abc123");
  EXPECT_EQ(normalizeToken(""), "");
  EXPECT_EQ(normalizeToken("abc\r\nX-Evil: 1"), "");
}

TEST(ServiceAccess, ANewAddressDropsTheToken) {
  ServiceAccess access;
  EXPECT_TRUE(access.setUrl("one.example.com"));
  EXPECT_TRUE(access.setToken("secret"));
  EXPECT_TRUE(access.isSet());
  EXPECT_TRUE(access.setUrl("https://one.example.com/"));
  EXPECT_EQ(access.getToken(), "secret");
  EXPECT_TRUE(access.setUrl("two.example.com"));
  EXPECT_EQ(access.getToken(), "");
  EXPECT_FALSE(access.isSet());
}

TEST(ServiceAccess, KeepsWhatItHasWhenTheTextIsRefused) {
  ServiceAccess access;
  ASSERT_TRUE(access.setUrl("one.example.com"));
  ASSERT_TRUE(access.setToken("secret"));
  EXPECT_FALSE(access.setUrl("http://one.example.com"));
  EXPECT_FALSE(access.setToken("two words"));
  EXPECT_EQ(access.getUrl(), "https://one.example.com");
  EXPECT_EQ(access.getToken(), "secret");
}
