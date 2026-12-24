// Moving out of what a guard lends. It belongs to the mutex, and other threads would find what is left.
#include <auxid/validator.hpp>

#include <optional>
#include <string>
#include <utility>
#include <vector>

AU_PROFILE(strict);

struct Job
{
  std::string name;
  std::vector<int> data;
};

template<typename T> class Guard;

template<typename T> class Locked
{
public:
  explicit Locked(T value) : m_value(std::move(value))
  {
  }

  auto lock() const -> Guard<T>;

private:
  friend class Guard<T>;
  T m_value;
};

template<typename T> class AU_LIFETIME(m) Guard
{
public:
  explicit Guard(const Locked<T> &AU_IN(m) of) : m_of(of)
  {
  }

  AU_TRUSTED("stands for a lock") auto operator*() -> T &
  {
    return const_cast<T &>(m_of.m_value);
  }

  AU_TRUSTED("as above") auto operator->() -> T *
  {
    return const_cast<T *>(&m_of.m_value);
  }

private:
  const Locked<T> &AU_IN(m) m_of;
};

template<typename T> auto Locked<T>::lock() const -> Guard<T>
{
  return Guard<T>(*this);
}

// Says that its value is a part of it, and it is.
template<typename T> class Maybe
{
public:
  explicit Maybe(T value) : m_value(std::move(value))
  {
  }

  auto get() -> T &
  {
    return m_value;
  }

private:
  T m_value;
};

class AU_LIFETIME(a) Reader
{
public:
  explicit Reader(const std::string &AU_IN(a) text) : m_text(text)
  {
  }

  auto size() const -> std::size_t
  {
    return m_text.size();
  }

private:
  const std::string &AU_IN(a) m_text;
};

auto directly(const Locked<Job> &x) -> Job
{
  return std::move(*x.lock()); // expect: move-from-borrow
}

auto by_name(const Locked<Job> &x) -> Job
{
  auto guard = x.lock();
  Job out = std::move(*guard); // expect: move-from-borrow
  return out;
}

auto a_member(const Locked<Job> &x) -> std::string
{
  auto guard = x.lock();
  return std::move((*guard).name); // expect: move-from-borrow
}

auto a_member_by_arrow(const Locked<Job> &x) -> std::string
{
  auto guard = x.lock();
  return std::move(guard->name); // expect: move-from-borrow
}

auto inside_another(const Locked<Job> &x) -> Job
{
  Maybe<Guard<Job>> guard(x.lock());
  return std::move(*guard.get()); // expect: move-from-borrow
}

using Names = std::vector<std::string>;

auto an_element(const Locked<Names> &x) -> std::string
{
  auto guard = x.lock();
  return std::move(guard->back()); // expect: move-from-borrow
}

auto an_element_at_once(const Locked<Names> &x) -> std::string
{
  return std::move((*x.lock())[0]); // expect: move-from-borrow
}

auto in_an_optional(const Locked<std::optional<Names>> &x) -> Names
{
  auto guard = x.lock();
  if (guard->has_value())
    return std::move(**guard); // expect: move-from-borrow
  return {};
}

auto the_last(const Locked<Names> &x) -> std::string
{
  auto guard = x.lock();
  Names &names = *guard;
  if (names.empty())
    return {};
  std::string out = std::move(names.back());
  names.pop_back();
  return out;
}

auto a_new_value(const Locked<Names> &x) -> Names
{
  auto guard = x.lock();
  Names &names = *guard;
  Names out = std::move(names);
  names = Names{};
  return out;
}

auto exchange(const Locked<Job> &x) -> Job
{
  auto guard = x.lock();
  return std::exchange(*guard, Job{});
}

auto at_once(const Locked<Job> &x) -> std::vector<int>
{
  return std::exchange(x.lock()->data, {});
}

auto swap(const Locked<Job> &x) -> Job
{
  Job out;
  std::swap(out, *x.lock());
  return out;
}

auto of_its_own(Job job) -> std::string
{
  Maybe<Job> local(std::move(job));
  return std::move(local.get().name);
}

auto a_borrow_of_its_own(const std::string &text) -> std::size_t
{
  Maybe<Reader> local(Reader{text});
  const Reader reader = std::move(local.get());
  return reader.size();
}

auto main() -> int
{
  const Locked<Job> x(Job{});
  static_cast<void>(directly(x));
  static_cast<void>(by_name(x));
  static_cast<void>(a_member(x));
  static_cast<void>(a_member_by_arrow(x));
  static_cast<void>(inside_another(x));
  static_cast<void>(exchange(x));
  const Locked<Names> names(Names{});
  static_cast<void>(an_element(names));
  static_cast<void>(an_element_at_once(names));
  static_cast<void>(in_an_optional(Locked<std::optional<Names>>(std::nullopt)));
  static_cast<void>(the_last(names));
  static_cast<void>(a_new_value(names));
  static_cast<void>(at_once(x));
  static_cast<void>(swap(x));
  static_cast<void>(of_its_own(Job{}));
  static_cast<void>(a_borrow_of_its_own("text"));
  return 0;
}
