// Classes for sortable.cpp.
#pragma once

#include <auxid/validator.hpp>

#include <compare>
#include <string>

AU_PROFILE(strict);

namespace texts
{
  // Moves by code of its own, like Auxid's String.
  class AU_SORTABLE("compares its text, and a move has the same one") Text
  {
public:
    Text() = default;
    explicit Text(int n) : m_text(std::to_string(n))
    {
    }
    Text(const Text &) = default;
    auto operator=(const Text &) -> Text & = default;
    Text(Text &&other) noexcept : m_text(std::move(other.m_text))
    {
    }
    auto operator=(Text &&other) noexcept -> Text &
    {
      m_text = std::move(other.m_text);
      return *this;
    }
    ~Text() = default;

    auto operator==(const Text &other) const -> bool
    {
      return m_text == other.m_text;
    }

    auto operator<=>(const Text &other) const -> std::strong_ordering
    {
      return m_text <=> other.m_text;
    }

private:
    std::string m_text;
  };

  // Its other comparison stands in sortable.cpp.
  struct AU_SORTABLE("compares nothing here") Elsewhere
  {
    int n = 0;
  };
} // namespace texts
