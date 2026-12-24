// Round 3: Unnamed bitfield init_list shift, lambda prune wiping m_captures, moved-from dtor UAF
#include <auxid/validator.hpp>
#include <string>
#include <string_view>
#include <utility>

AU_PROFILE(strict);

namespace r3_subtle
{
  // z01: unnamed bitfield in aggregate shifts InitListExpr field mapping -> drops borrow!
  struct AU_LIFETIME(a) BitfieldShift
  {
    int : 0;
    std::string_view AU_IN(a) v;
  };

  auto z01_unnamed_bitfield_drop() -> char
  {
    std::string_view escaped = "static";
    {
      std::string local = "temporary long string allocated on heap 1234567890";
      BitfieldShift b{local};
      escaped = b.v;
    }
    return escaped[0];
  }

  // z02: lambda prune() forgets m_captures -> if/branch wipes captured ref's borrows!
  auto z02_lambda_prune_captures_uaf(bool c) -> char
  {
    std::string_view out = "static";
    auto f = [&out](bool cond) -> void {
      std::string local = "temporary long string allocated on heap 1234567890";
      if (cond)
        out = local;
    };
    f(c);
    return out[0];
  }

  // z03: lambda prune() wipes by-value capture's region("closure") -> out borrows lambda's own copy!
  auto z03_lambda_prune_closure_uaf(bool c) -> char
  {
    std::string_view out = "static";
    {
      auto f = [&out, s = std::string("temporary long string allocated on heap 1234567890")](bool cond) -> void {
        if (cond)
        {
        }
        out = s;
      };
      f(c);
    }
    return out[0];
  }

  // z04: moved-from object still runs destructor in C++, but die() skips drop_uses when moved!
  class AU_LIFETIME(a) DtorReader
  {
    std::string_view AU_IN(a) m_v = "static";
    char m_sink = 0;

public:
    auto set(std::string_view AU_IN(a) v) -> void
    {
      m_v = v;
    }
    ~DtorReader()
    {
      if (!m_v.empty())
        m_sink = m_v[0];
    }
  };

  auto z04_moved_from_dtor_uaf() -> void
  {
    DtorReader r1;
    std::string s = "temporary long string allocated on heap 1234567890";
    r1.set(s);
    {
      DtorReader r2 = std::move(r1);
      (void)r2;
    }
  }

  // z05: surprising false error check - std::pair with two independent string_views
  auto z05_false_error_pair_slots() -> char
  {
    std::string s1 = "first long string allocated on heap 1234567890";
    std::pair<std::string_view, std::string_view> p(s1, "static");
    {
      std::string s2 = "second long string allocated on heap 9876543210";
      p.second = s2;
    }
    return p.first[0];
  }

  // z06: surprising false error check - vector<int> element swapped/reassigned after move in C array
  auto z06_false_error_array_reinit() -> int
  {
    std::string arr[2] = {"a", "b"};
    std::string moved = std::move(arr[0]);
    arr[0] = "c";
    return static_cast<int>(arr[0].size() + moved.size());
  }
} // namespace r3_subtle
