#pragma once

struct FakeStorage {
  bool exists(const char*) const { return true; }
};
inline FakeStorage Storage;
