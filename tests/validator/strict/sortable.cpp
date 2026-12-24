// AU_SORTABLE, and comparisons that somebody wrote.
#include "sortable.hpp"

#include <algorithm>
#include <vector>

AU_PROFILE(strict);

namespace
{
  struct Word
  {
    texts::Text text;
    int count = 0;
  };

  auto by_text(std::vector<Word> &v) -> void
  {
    std::sort(v.begin(), v.end(), [](const Word &a, const Word &b) { return a.text < b.text; });
    std::sort(v.begin(), v.end(), [](const Word &a, const Word &b) { return b.text > a.text; });
  }

  auto by_both(std::vector<Word> &v) -> void
  {
    std::sort(v.begin(), v.end(),
              [](const Word &a, const Word &b) { return a.count != b.count ? a.count > b.count : a.text < b.text; });
    std::sort(v.begin(), v.end(), [](const Word &a, const Word &b) {
      if (a.text != b.text)
        return a.text < b.text;
      return a.count < b.count;
    });
  }

  auto itself(std::vector<texts::Text> &v) -> void
  {
    std::sort(v.begin(), v.end());
    std::ranges::sort(v);
  }

  auto wrong(std::vector<Word> &v) -> void
  {
    std::sort(v.begin(), v.end(), [](const Word &a, const Word &b) { return a.text <= b.text; }); // expect: unknown-library
  }

  // The same without the mark.
  struct Own
  {
    int n = 0;
    auto operator<=>(const Own &) const -> std::strong_ordering = default;
  };

  struct Owner
  {
    Own own;
  };

  auto unmarked(std::vector<Owner> &v) -> void
  {
    std::sort(v.begin(), v.end(), [](const Owner &a, const Owner &b) { return a.own < b.own; }); // expect: unknown-library
  }

  // `a < b` is made of this one.
  enum class Kind
  {
    small,
    large
  };

  auto operator<=>(Kind, Kind) -> std::strong_ordering
  {
    return std::strong_ordering::less;
  }

  struct Thing
  {
    Kind kind = Kind::small;
  };

  auto by_kind(std::vector<Thing> &v) -> void
  {
    std::sort(v.begin(), v.end(), [](const Thing &a, const Thing &b) { return a.kind < b.kind; }); // expect: unknown-library
  }

  struct AU_SORTABLE("") Silent // expect: trusted-reason
  {
    int n = 0;
  };
} // namespace

namespace texts
{
  auto operator<(const Elsewhere &, const Elsewhere &) -> bool
  {
    return true;
  }
} // namespace texts

namespace
{
  auto foreign(std::vector<texts::Elsewhere> &v) -> void
  {
    std::sort(v.begin(), v.end()); // expect: unknown-library
  }
} // namespace

auto main() -> int
{
  std::vector<Word> words;
  by_text(words);
  by_both(words);
  wrong(words);
  std::vector<texts::Text> all;
  all.push_back(texts::Text(1));
  itself(all);
  std::vector<Owner> owners;
  unmarked(owners);
  std::vector<Thing> things;
  by_kind(things);
  std::vector<texts::Elsewhere> others;
  foreign(others);
  static_cast<void>(Silent{});
  return 0;
}
