#pragma once
#include <string>
#include <vector>

namespace juce {
class String {
  public:
    String(const char *value) : text(value == nullptr ? "" : value) {}

    std::string toStdString() const { return text; }

  private:
    std::string text;
};

class StringArray {
  public:
    void add(const String &value) { values.push_back(value); }

    int size() const noexcept { return static_cast<int>(values.size()); }

    const String &operator[](int index) const { return values[static_cast<std::size_t>(index)]; }

  private:
    std::vector<String> values;
};
} // namespace juce
