#pragma once

#include <BibleIndex.h>
#include <gtest/gtest.h>

#include <string>

inline const std::string HEADER = "crosspoint-bible\t1\nid\tTST\ntitle\tTest Bible\n";

inline std::string bookLine(const std::string& code, const int chapters, const std::string& name = "Book") {
  return "book\t" + code + "\t" + std::to_string(chapters) + "\t" + name + "\t" + name + "\n";
}

inline bible::Index makeIndex(const std::string& body) {
  bible::Index index;
  EXPECT_EQ(index.parse(HEADER + body), bible::IndexStatus::Ok);
  return index;
}
