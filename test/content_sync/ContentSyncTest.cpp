#include <gtest/gtest.h>

#include <map>
#include <set>
#include <string>
#include <vector>

#include "ContentSync.h"

using namespace contentsync;

namespace {

// Stands in for SHA-256: the tests only need different digests for different texts.
Digest digestOf(const std::string& text) {
  Digest digest{};
  for (size_t i = 0; i < text.size(); ++i) {
    digest[i % digest.size()] = static_cast<uint8_t>(digest[i % digest.size()] * 31 + text[i]);
  }
  return digest;
}

std::string entryJson(const std::string& path, const std::string& text) {
  return R"({"path":")" + path + R"(","size":)" + std::to_string(text.size()) + R"(,"sha256":")" +
         toHex(digestOf(text)) + R"("})";
}

std::string listJson(const std::string& files) { return R"({"version":1,"files":[)" + files + "]}"; }

class FakeHost final : public Host {
 public:
  std::map<std::string, std::string> service;  // path to text
  std::map<std::string, std::string> card;
  std::set<std::string> unreadable;
  int listStatus = 200;
  int fileStatus = 200;
  std::string failing;  // the path that fileStatus is for; empty for all
  std::string damaged;  // arrives instead of any file's text
  std::string list;     // sent instead of the real one
  bool saves = true;
  bool installs = true;
  std::vector<std::string> fetched;
  std::vector<std::string> shown;
  std::string staged;
  bool hasStaged = false;

  int fetchList(std::string& body) override {
    std::string files;
    for (const auto& [path, text] : service) files += (files.empty() ? "" : ",") + entryJson(path, text);
    body = list.empty() ? listJson(files) : list;
    return listStatus;
  }
  int fetchFile(const Entry& entry, Entry& got, bool& saved) override {
    fetched.push_back(entry.path);
    staged = damaged.empty() ? service[entry.path] : damaged;
    hasStaged = true;
    got.size = static_cast<uint32_t>(staged.size());
    got.digest = digestOf(staged);
    saved = saves;
    return failing.empty() || failing == entry.path ? fileStatus : 200;
  }
  bool describe(const std::string& path, const uint32_t size, Digest& digest) override {
    const auto file = card.find(path);
    if (file == card.end() || file->second.size() != size) return false;
    digest = digestOf(file->second);
    return true;
  }
  bool isReadable(const std::string& path) override { return !unreadable.contains(path); }
  bool install(const std::string& path) override {
    if (installs) card[path] = staged;
    return installs;
  }
  void dropStaged() override { hasStaged = false; }
  void show(const Step step, const std::string* path, const int number, const int total) override {
    if (step == Step::Download) shown.push_back(*path + " " + std::to_string(number) + "/" + std::to_string(total));
  }
};

constexpr char BIBLE[] = "/Bibles/bsb.epub";
constexpr char PLAN[] = "/Bibles/reading-plan.txt";
constexpr char BOOK[] = "/Devotionals/2027.epub";

class ContentSyncTest : public testing::Test {
 protected:
  void SetUp() override { host.service = {{BIBLE, "new bible"}, {PLAN, "plan"}, {BOOK, "devotional"}}; }

  void expectResult(const Status status, const int updated, const int unreadable = 0) {
    const Result result = sync(host);
    EXPECT_EQ(result.status, status);
    EXPECT_EQ(result.updated, updated);
    EXPECT_EQ(result.unreadable, unreadable);
    EXPECT_FALSE(host.hasStaged);
  }

  FakeHost host;
};

}  // namespace

TEST_F(ContentSyncTest, FillsAnEmptyCard) {
  expectResult(Status::Ok, 3);
  EXPECT_EQ(host.card, host.service);
}

TEST_F(ContentSyncTest, FetchesOnlyWhatDiffers) {
  host.card = {{BIBLE, "old bible"}, {PLAN, "plan"}, {"/Books/mine.epub", "mine"}};  // the Bibles have the same size
  expectResult(Status::Ok, 2);
  EXPECT_EQ(host.shown, (std::vector<std::string>{"/Bibles/bsb.epub 1/2", "/Devotionals/2027.epub 2/2"}));
  EXPECT_EQ(host.card[BIBLE], "new bible");
  EXPECT_EQ(host.card["/Books/mine.epub"], "mine");
  host.fetched.clear();
  expectResult(Status::Ok, 0);
  EXPECT_TRUE(host.fetched.empty());
}

TEST_F(ContentSyncTest, NeverInstallsADamagedFile) {
  host.card[BIBLE] = "old";
  for (const char* text : {"bad bible", "new", "new bible and more"}) {
    host.damaged = text;
    expectResult(Status::BadReply, 0);
    EXPECT_EQ(host.card[BIBLE], "old");
  }
}

TEST_F(ContentSyncTest, KeepsTheOldFileWhenTheFirmwareCannotReadTheNewOne) {
  host.card[PLAN] = "old plan";
  host.unreadable = {PLAN};
  expectResult(Status::Ok, 2, 1);
  EXPECT_EQ(host.card[PLAN], "old plan");
}

TEST_F(ContentSyncTest, CountsWhatArrivedBeforeAFailure) {
  host.failing = PLAN;
  host.fileStatus = 0;
  expectResult(Status::NoReply, 1);
  EXPECT_EQ(host.fetched.size(), 2u);
  EXPECT_FALSE(host.card.contains(PLAN));
}

TEST_F(ContentSyncTest, TellsFailuresApart) {
  for (const auto& [http, status] : std::map<int, Status>{{0, Status::NoReply},
                                                          {401, Status::WrongToken},
                                                          {403, Status::WrongToken},
                                                          {404, Status::ServiceError},
                                                          {502, Status::ServiceError}}) {
    host.listStatus = http;
    host.fileStatus = 200;
    expectResult(status, 0);
    host.listStatus = 200;
    host.fileStatus = http;
    expectResult(status, 0);
  }
  EXPECT_TRUE(host.card.empty());
}

TEST_F(ContentSyncTest, StopsWhenTheCardFails) {
  host.saves = false;
  expectResult(Status::StorageError, 0);
  host.saves = true;
  host.installs = false;
  expectResult(Status::StorageError, 0);
  EXPECT_EQ(host.fetched.size(), 2u);
}

TEST_F(ContentSyncTest, RefusesAListItDoesNotFullyUnderstand) {
  const std::string good = entryJson(BIBLE, "x");
  for (const std::string& list :
       {std::string("<html>"), std::string("{}"), std::string(R"({"version":1})"),
        std::string(R"({"version":2,"files":[]})"), listJson(good + "," + entryJson("/.crosspoint/wifi.json", "x")),
        listJson(good + R"(,{"path":"/Bibles/a.epub","size":1,"sha256":"00"})"),
        listJson(good + R"(,{"path":"/Bibles/a.epub","size":-1,"sha256":")" + std::string(64, '0') + R"("})"),
        listJson(good + R"(,{"path":"/Bibles/a.epub","size":1,"sha256":")" + std::string(64, 'G') + R"("})"),
        listJson(good + ",7")}) {
    host.list = list;
    expectResult(Status::BadReply, 0);
    EXPECT_TRUE(host.fetched.empty()) << list;
  }
}

TEST_F(ContentSyncTest, AnEmptyListIsFine) {
  host.list = listJson("");
  expectResult(Status::Ok, 0);
}

TEST_F(ContentSyncTest, RefusesTooManyFiles) {
  std::string files = entryJson("/Books/0.epub", "x");
  for (size_t i = 1; i < MAX_FILES; ++i) files += "," + entryJson("/Books/" + std::to_string(i) + ".epub", "x");
  std::vector<Entry> entries;
  EXPECT_TRUE(parseList(listJson(files), entries));
  EXPECT_EQ(entries.size(), MAX_FILES);
  EXPECT_FALSE(parseList(listJson(files + "," + entryJson("/Books/last.epub", "x")), entries));
  EXPECT_TRUE(entries.empty());
}

TEST(ContentPath, AllowsOrdinaryFilesInFolders) {
  for (const char* path : {"/Bibles/bsb.epub", "/Books/A Sub Folder/Dr. Who.epub", "/Books/Übung.epub"}) {
    EXPECT_TRUE(isAllowedPath(path)) << path;
  }
}

TEST(ContentPath, RefusesHiddenAndAmbiguousNames) {
  for (const char* path :
       {"", "/", "Bibles/a.epub", "/firmware.bin", "/Bibles/", "/Bibles//a", "//a", "/.crosspoint/wifi.json",
        "/Bibles/../.crosspoint/wifi.json", "/Bibles/.hidden", "/CROSSP~1/wifi.json", "/ .crosspoint/wifi.json",
        "/Bibles/a.", "/Bibles/a ", "/Bibles/a\\b", "/Bibles/a:b", "/Bibles/a\nb"}) {
    EXPECT_FALSE(isAllowedPath(path)) << path;
  }
  EXPECT_FALSE(isAllowedPath("/Books/" + std::string(MAX_PATH_BYTES, 'a')));
}
