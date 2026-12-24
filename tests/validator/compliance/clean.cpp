// Follows every rule that the compliance check knows.
#include <auxid/validator.hpp>

#include <string_view>

AU_PROFILE(strict);

class AU_LIFETIME(text) Word
{
  std::string_view AU_IN(text) m_text;

public:
  explicit Word(std::string_view AU_IN(text) text) : m_text(text)
  {
  }

  auto text() const -> std::string_view AU_IN(text)
  {
    return m_text;
  }
};
