#pragma once

template <typename T>
class PersistableStore {
 public:
  static T& getInstance() {
    static T instance;
    return instance;
  }
  bool saveToFile() const { return true; }

 private:
  PersistableStore() = default;
  friend T;
};
