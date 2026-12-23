// Round 2: AU_IN(static) laundering via within() skipping id>=0, init_list, and assign
#include <auxid/validator.hpp>
#include <string>
#include <string_view>

AU_PROFILE(strict);

namespace r2_static_launder
{
  auto make_str() -> std::string
  {
    return "temporary long string allocated on heap 1234567890";
  }

  struct StaticHolder
  {
    std::string_view AU_IN(static) v = "init";
    StaticHolder() = default;
    explicit StaticHolder(std::string_view AU_IN(static) sv) : v(sv)
    {
    }
  };

  // s01: passing local borrow to AU_IN(static) constructor parameter
  auto s01_static_ctor_param() -> std::string_view AU_IN(static)
  {
    std::string local = "temporary long string allocated on heap 1234567890";
    StaticHolder h(local);
    return h.v;
  }

  // s02: constructor initializer initializing AU_IN(static) field from temporary
  struct StaticTempCtor
  {
    std::string_view AU_IN(static) v;
    StaticTempCtor() : v(make_str())
    {
    }
  };

  auto s02_static_ctor_temp_init() -> char
  {
    StaticTempCtor h;
    return h.v[0];
  }

  // s03: aggregate init of AU_IN(static) field from local
  struct StaticAgg
  {
    std::string_view AU_IN(static) v;
  };

  auto s03_static_agg_init() -> std::string_view AU_IN(static)
  {
    std::string local = "temporary long string allocated on heap 1234567890";
    StaticAgg h{local};
    return h.v;
  }

  // s04: direct field assignment to AU_IN(static) field from local
  auto s04_static_field_assign() -> char
  {
    StaticAgg h{"ok"};
    {
      std::string local = "temporary long string allocated on heap 1234567890";
      h.v = local;
    }
    return h.v[0];
  }

  // s05: aggregate init of const ref AU_IN(static) field from local
  struct StaticRefAgg
  {
    const std::string &AU_IN(static) r;
  };

  auto s05_static_ref_field_agg() -> const std::string &AU_IN(static)
  {
    std::string local = "temporary long string allocated on heap 1234567890";
    StaticRefAgg h{local};
    return h.r;
  }

  // s06: AU_IN(static) field inside an AU_LIFETIME(a) class
  struct AU_LIFETIME(a) MixStatic
  {
    std::string_view AU_IN(a) x = "ok";
    std::string_view AU_IN(static) s = "ok";
  };

  auto s06_static_field_in_lifetime_class() -> char
  {
    MixStatic m;
    {
      std::string local = "temporary long string allocated on heap 1234567890";
      m.s = local;
    }
    return m.s[0];
  }
} // namespace r2_static_launder
