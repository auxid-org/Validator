#include <auxid/validator.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <utility>
AU_PROFILE(strict);
auto lng() -> std::string { return "a string that is long enough for the heap"; }
// bad 1: lambda from a free function stores into what it was given
auto setter(std::string_view AU_IN(a) &out) { return [&out](std::string_view s) { out = s; }; }
auto b1() -> char { std::string_view o = "x"; { std::string t = lng(); auto l = setter(o); l(t); } return o[0]; }
// bad 2: copy of a returned changing lambda
auto pusher(std::vector<int> &v) { return [&v] { v.push_back(1); }; }
auto b2() -> int { std::vector<int> v = {1}; auto l = pusher(v); auto m = l; m(); l(); return v[0]; }
// bad 3: stored through an rvalue reference, read by the destructor
class AU_LIFETIME(a) D { std::string_view AU_IN(a) v = "x"; char c = 0; public: auto set(std::string_view AU_IN(a) s) -> void { v = s; } ~D() { c = v[0]; } };
auto put(D &&d, std::string_view s) -> void;
auto put2(D AU_IN(a) &&d, std::string_view AU_IN(a) s) -> void { d.set(s); }
auto b3() -> void { D d; std::string t = lng(); put2(std::move(d), t); }
// bad 4: lambda passed on by a helper that is called with a local
template<class G> auto run(const G &g) -> void { std::string t = lng(); g(t); }
template<class G> auto run2(const G &g) -> void { run(g); }
auto b4() -> char { std::string_view o = "x"; run2([&o](const std::string &s) { o = s; }); return o[0]; }
auto b4b() -> char { std::string_view o = "x"; run2(setter(o)); return o[0]; }
// good
auto g1() -> std::size_t { std::vector<int> v; auto l = pusher(v); l(); l(); return v.size(); }
template<class G> auto each(const std::vector<int> &v, const G &g) -> void { for (const int &x : v) g(x); }
auto g2(const std::vector<int> &v) -> int { int sum = 0; each(v, [&sum](const int &x) { sum += x; }); return sum; }
auto g3(const std::vector<int> &v) -> std::vector<int> { std::vector<int> out; each(v, [&out](int x) { out.push_back(x * 2); }); return out; }
struct Node { int v = 0; std::unique_ptr<Node> next; };
auto g4(std::unique_ptr<Node> h) -> int { int n = 0; while (h) { n += h->v; auto rest = std::move(h->next); h = std::move(rest); } return n; }
auto g5(std::vector<std::string> v) -> std::vector<std::string> { v[0] = v[1]; return v; }
