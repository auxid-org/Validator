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

namespace moves_use_after
{
auto attack() -> int { auto p = std::make_unique<int>(1); auto q = std::move(p); return *p; }
} // namespace moves_use_after

namespace moves_loop
{
void eat(std::unique_ptr<int> p) {} 
auto attack() -> int { auto p = std::make_unique<int>(1); int s = 0; for (int i = 0; i < 2; ++i) { s += *p; eat(std::move(p)); } return s; }
} // namespace moves_loop

namespace moves_branch
{
void eat(std::unique_ptr<int> p) {} 
auto attack() -> int { auto p = std::make_unique<int>(1); bool c = *p == 1; if (c) eat(std::move(p)); return *p; }
} // namespace moves_branch

namespace moves_member
{
struct S { std::unique_ptr<int> p = std::make_unique<int>(1); int n = 0; };
auto attack() -> int { S s; auto q = std::move(s.p); return *s.p; }
} // namespace moves_member

namespace moves_member_then_method
{
struct S { std::unique_ptr<int> p = std::make_unique<int>(1); auto g() const -> int { return *p; } };
auto attack() -> int { S s; auto q = std::move(s.p); return s.g(); }
} // namespace moves_member_then_method

namespace moves_via_fn_ref
{
auto steal(std::unique_ptr<int> &p) -> std::unique_ptr<int> { return std::move(p); }
auto attack() -> int { auto p = std::make_unique<int>(1); auto q = steal(p); return *p; }
} // namespace moves_via_fn_ref

namespace moves_via_rref_fn
{
auto look(std::unique_ptr<int> &&p) -> int { auto q = std::move(p); return *q; }
auto attack() -> int { auto p = std::make_unique<int>(1); look(std::move(p)); return *p; }
} // namespace moves_via_rref_fn

namespace moves_borrow_then_move
{
auto attack() -> int { auto p = std::make_unique<int>(1); int &r = *p; { auto q = std::move(p); } return r; }
} // namespace moves_borrow_then_move

namespace moves_borrow_string_move
{
auto attack() -> int { std::string p = "abc"; const char &r = p[0]; std::string q = std::move(p); return r; }
} // namespace moves_borrow_string_move

namespace moves_reset
{
auto attack() -> int { auto p = std::make_unique<int>(1); int &r = *p; p.reset(); return r; }
} // namespace moves_reset

namespace moves_assign_null
{
auto attack() -> int { auto p = std::make_unique<int>(1); int &r = *p; p = nullptr; return r; }
} // namespace moves_assign_null

namespace moves_exchange
{
auto attack() -> int { auto p = std::make_unique<int>(1); auto q = std::exchange(p, nullptr); return *p; }
} // namespace moves_exchange

namespace moves_swap_null
{
auto attack() -> int { auto p = std::make_unique<int>(1); std::unique_ptr<int> q; std::swap(p, q); return *p; }
} // namespace moves_swap_null
