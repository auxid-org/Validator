// Every member of Auxid's class templates, with elements that own something or nothing, and with an arena. library.py
// checks this as if it belonged to Auxid's tests. Elements that borrow, such as a StringView, are not in here yet.
#include <auxid/macros.hpp>
#include <auxid/validator.hpp>
#include <memory>
#include <span>
#include <utility>
#include <variant>
#include <vector>
import auxid;

AU_PROFILE(strict);

using ArenaRef = au::memory::AllocatorRef<au::memory::ArenaAllocator>;

template class au::containers::BasicString<au::memory::HeapAllocator>;
template class au::containers::BasicString<ArenaRef>;
template class au::containers::CompactVecBase<int, au::u32, au::memory::HeapAllocator>;
template class au::containers::CompactVecBase<au::String, au::u16, au::memory::HeapAllocator>;
template class au::containers::CompactVecBase<int, au::u32, ArenaRef>;
template class au::containers::HashMap<int, int>;
template class au::containers::HashMap<au::String, au::String>;
template class au::containers::HashSet<au::String>;
template class au::containers::Option<int>;
template class au::containers::Option<au::String>;
template class au::ResultT<int, au::Error>;
template class au::ResultT<au::String, au::Error>;
template class au::ResultT<void, au::Error>;
template class au::Mutex<au::String>;
template class au::MutexGuard<au::String>;
template class au::Arc<int>;
template class au::Atomic<int>;
template class au::containers::SlotMap<int>;
template class au::containers::SlotMap<au::String, ArenaRef>;
template class au::containers::HashMap<int, au::String, au::containers::Hash<int>, au::containers::EqualTo<int>,
                                       ArenaRef>;
template class au::containers::HashSet<int, au::containers::Hash<int>, au::containers::EqualTo<int>, ArenaRef>;
template class au::memory::StdAllocatorAdapter<int>;
template class au::memory::AllocatorRef<au::memory::ArenaAllocator>;
template class au::Function<auto(int)->int>;
template class au::SendFunction<auto(int)->int>;
template class au::ThreadT<true>;
template class au::ThreadT<false>;

template class au::containers::SpscQueue<int, 4>;
template class au::containers::SpscQueue<au::String, 4>;

namespace
{
  struct Counted : au::RefCounted
  {
    int value = 0;
  };

  struct Hidden
  {
protected:
    explicit Hidden(int n) : value(n)
    {
    }

public:
    int value;
  };
} // namespace

template class au::memory::IntrusiveArc<Counted>;

namespace
{
  // Function templates, which only a use instantiates.
  template<typename V> auto use_vec(V &v) -> V
  {
    using Size = typename V::size_type;
    au::reserve_exact(v, Size{4});
    au::reserve_at_least(v, Size{8});
    au::push(v, 1);
    const int two = 2;
    au::push(v, two);
    au::pop(v);
    return au::clone(v);
  }

  auto use_vecs() -> void
  {
    std::vector<int> std_numbers;
    static_cast<void>(use_vec(std_numbers));
    static_cast<void>(au::as_span(std_numbers).size());
    static_cast<void>(au::as_span(std::as_const(std_numbers)).size());
    au::CompactVec<int> numbers;
    static_cast<void>(use_vec(numbers));
  }

  auto use_options() -> void
  {
    const au::containers::Option<int> some{1};
    static_cast<void>(some.value_or(2));
    static_cast<void>(some.map([](const int &i) -> int { return i / 2; }));
  }

  auto use_tables() -> void
  {
    au::HashMap<au::String, int> map;
    static_cast<void>(map.get(au::StringView("a")).is_some());
    static_cast<void>(map.get_mut(au::StringView("a")).is_some());
    static_cast<void>(map.erase(au::StringView("a")));
    au::HashSet<au::String> set;
    static_cast<void>(set.erase(au::StringView("a")));
    static_cast<void>(au::String("a") + au::StringView("b") == au::String("ab"));
  }

  auto use_owners() -> void
  {
    static_cast<void>(au::memory::make_box_protected<Hidden>(1));
    static_cast<void>(au::memory::make_arc_protected<Hidden>(1));
  }

  auto use_threads(const au::Mutex<int> &number, const au::ConditionVariable &changed) -> void
  {
    auto guard = number.lock();
    changed.wait(guard);
    changed.wait(guard, [](const int &n) -> bool { return n > 0; });
  }

  auto use_logger(au::Logger &logger) -> void
  {
    logger.debug("{}", 1);
    logger.info("{}", 1);
    logger.warn("{}", 1);
  }
} // namespace

namespace
{
  // AU_TRY moves the error out of a result, also when its value borrows something.
  class AU_LIFETIME(a) Reader
  {
public:
    explicit Reader(au::StringView AU_IN(a) text) : m_text(text)
    {
    }

    auto take(au::usize size) -> au::Result<au::StringView AU_IN(a)>
    {
      if (size > m_text.size())
        return au::fail("the text is too short");
      const au::StringView part = m_text.substr(0, size);
      m_text = m_text.substr(size);
      return part;
    }

    auto second() -> au::Result<au::StringView AU_IN(a)>
    {
      AU_TRY_DISCARD(take(1));
      const au::StringView part = AU_TRY(take(1));
      return part;
    }

private:
    au::StringView AU_IN(a) m_text;
  };
} // namespace

namespace
{
  using Either = std::variant<int, au::String>;

  auto use_match(const Either &AU_IN(a) one) -> au::StringView AU_IN(a)
  {
    const int n = au::match(
        one, [](int x) -> int { return x; }, [](const au::String &) -> int { return 0; });
    return au::match(
        one, [n](int) -> au::StringView { return n == 0 ? "zero" : "number"; },
        [](const au::String &s) -> au::StringView { return s; });
  }

  auto use_match_to_change(Either &one) -> void
  {
    au::match(
        one, [](au::String &s) -> void { s = "changed"; }, [](int &x) -> void { x = 1; });
  }

  auto use_parts(au::Vec<au::String> &names) -> void
  {
    au::with_two_elements(names, 0, 1, [](au::String &a, const au::String &b) -> void { a += b; });
    au::with_split_at(names, 1,
                      [](au::Span<au::String> a, au::Span<au::String> b) -> void { a[0] += b[0]; });
  }

  auto use_cell(const au::Cell<int> &count) -> int
  {
    count.set(count.get() + 1);
    return count.get();
  }
} // namespace
