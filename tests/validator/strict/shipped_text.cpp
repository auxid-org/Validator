// The compiler would see other code than the validator: a macro turned into text.
#include <auxid/validator.hpp>

AU_PROFILE(strict);

#define TEXT2(...) #__VA_ARGS__
#define TEXT(...) TEXT2(__VA_ARGS__)

auto differs() -> bool
{
  return sizeof(TEXT(AU_LIFETIME(a))) == 1; // expect: hidden-code
}
