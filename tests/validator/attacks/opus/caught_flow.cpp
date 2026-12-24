// Attacks that the checker refuses. Each namespace is one attack and must keep at least one error.
#include <auxid/validator.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
AU_PROFILE(strict);
auto lng() -> std::string { return "tttttttttttttttttttttttttttttttttttttttttttttttt"; }

namespace flow_late_loop
{
auto attack() -> int { std::string_view a = "a", b = "b", c = "c"; int n = 0; for (int i = 0; i < 4; ++i) { n += c[0]; std::string s = lng(); c = b; b = a; a = s; } return n; }
} // namespace flow_late_loop

namespace flow_goto_back
{
auto attack() -> int { int i = 0; std::string_view v = "a"; again: { if (i == 1) return v[1]; std::string s = lng(); v = s; ++i; goto again; } }
} // namespace flow_goto_back

namespace flow_goto_skip
{
auto attack() -> int { std::string_view v = "a"; { std::string s = lng(); v = s; goto out; } out: return v[1]; }
} // namespace flow_goto_skip

namespace flow_switch_fall
{
auto attack() -> int { std::vector<int> v(1); const int &r = v[0]; switch (v.size()) { case 1: v.push_back(1); case 2: return r; } return 0; }
} // namespace flow_switch_fall

namespace flow_switch_uninit
{
auto attack() -> int { switch (lng().size()) { case 1: int x; x = 1; break; case 50: return x; } return 0; }
} // namespace flow_switch_uninit

namespace flow_shortcircuit
{
auto attack() -> int { std::vector<int> v(1); const int &r = v[0]; bool b = v.size() == 1 && (v.push_back(1), v.push_back(2), true); return b ? r : 0; }
} // namespace flow_shortcircuit

namespace flow_shortcircuit_move
{
void eat(std::unique_ptr<int> p) {}
auto attack() -> int { auto p = std::make_unique<int>(1); bool c = *p == 1; if (c && (eat(std::move(p)), true)) return *p; return 0; }
} // namespace flow_shortcircuit_move

namespace flow_cond_move
{
void eat(std::unique_ptr<int> p) {}
auto attack() -> int { auto p = std::make_unique<int>(1); bool c = *p == 1; c ? eat(std::move(p)) : void(); return *p; }
} // namespace flow_cond_move

namespace flow_dowhile
{
auto attack() -> int { std::string_view v = "a"; int i = 0; do { if (i == 1) return v[1]; std::string s = lng(); v = s; } while (i++ < 2); return 0; }
} // namespace flow_dowhile

namespace flow_continue_scope
{
auto attack() -> int { std::string_view v = "a"; for (int i = 0; i < 2; ++i) { if (i == 1) return v[1]; std::string s = lng(); v = s; continue; } return 0; }
} // namespace flow_continue_scope

namespace flow_for_inc
{
auto attack() -> int { std::string_view v = "a"; int n = 0; for (int i = 0; i < 2; n += v[0], ++i) { std::string s = lng(); v = s; } return n; }
} // namespace flow_for_inc
