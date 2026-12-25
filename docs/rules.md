# The rules of Strict

This says what the validator accepts in a file with `AU_PROFILE(strict)`, and what it is meant to guarantee. It is for people who review the rules, and for those who want to know why something is refused.

**It is not a proof, and nobody but its authors has reviewed it yet.** So do not call Strict sound. How to use the tool is in [validator.md](validator.md).

Every example is a test (`tests/validator/rulebook.py`). A line with `// refused: rule` is reported by that rule, and every other line is accepted. If the text and the validator disagree, the tests fail. The examples leave out `AU_PROFILE(strict)` and the includes.

## 1. What is promised

If **every file of a program** is accepted as Strict or marked Trusted, then nothing that Strict code does is undefined behavior: no use of memory that is gone or has no value, no access outside an object, no data race, and no undefined arithmetic. The program may still stop on purpose, run forever, run out of memory, or compute the wrong thing.

That rests on these assumptions. If one is false, nothing is promised:

- **A1. Trusted code is right.** Whatever Strict code hands to it, within the types and marks of its declaration, it causes no undefined behavior and keeps what its lifetimes say.
- **A2. The standard library is right**, and does what the model in the validator says.
- **A3. The program is built with the flags that the validator saw**, among them the checks of the standard library and of arithmetic, and the one that keeps endless loops.
- **A4. The compiler and the hardware are right.**
- **A5. All files were given to one run**, so that they could be compared with each other. Files that are believed were checked elsewhere, with the same flags.

Where the program stops by itself instead, that counts as defined: a wrong index in a `std::vector` ends the program, as in Rust.

## 2. Words

- **Place.** A variable, or a member of a place. `x`, `x.a` and `x.a.b` are places. What a reference `r` refers to is a place too, apart from what it was made from. Two places **overlap** if one is the other or a part of it. All elements of a container are one place with the container.
- **Borrow.** Making a reference, pointer, view, span, iterator or capture creates a borrow of a place. It is **shared** or **mutable**, by whether something can be changed through it.
- **Holder.** A variable or value that has borrows in it. One value can hold several, apart from each other: each lifetime of a class, and each template argument that holds borrows, is a **slot** of its own.
- **Region.** What a caller lent. A function does not know where it came from, only its name: the `a` in `AU_IN(a)`.
- **Use.** Reading or writing through a borrow, copying it, passing it on or returning it. Calling a function on a holder is a use, also one that only empties it. Giving it a new value is not. Destroying it is, if its destructor runs code that may look at the borrow.

## 3. Borrows

**R1. An access ends the borrows that it conflicts with.** Writing, moving or destroying a place ends every borrow that overlaps it. Reading a place, or borrowing it as shared, ends the mutable borrows that overlap it. Borrowing it as mutable ends all.

**R2. A borrow that has ended may not be used.** Ending alone is no error, so a borrow is over when it is used for the last time, not at the end of its block.

```cpp
auto last_use(std::vector<int> &v) -> int
{
  const int &first = v[0];
  const int n = first; // The last use.
  v.push_back(n);
  return n;
}

auto too_late(std::vector<int> &v) -> int
{
  const int &first = v[0];
  v.push_back(1);
  return first; // refused: invalidated-borrow
}
```

**R3. A place ends when its variable does.** A variable ends at the end of its block, in the opposite order of its definition. A temporary ends with the full expression, unless a reference is bound to it directly.

```cpp
auto gone() -> std::size_t
{
  std::string_view view;
  {
    const std::string text = "abc";
    view = text;
  }
  return view.size(); // refused: dangling-borrow
}

auto temporary() -> std::size_t
{
  const std::string_view view = std::string("abc");
  return view.size(); // refused: dangling-borrow
}
```

Where the order of two variables is wrong, a destructor can be the one that comes too late:

```cpp
struct AU_LIFETIME(a) Closer
{
  std::string_view AU_IN(a) name;
  ~Closer()
  {
    static_cast<void>(name.size());
  }
};

auto order() -> void
{
  const std::string early = "abc";
  Closer good{early};
  Closer bad{early};
  const std::string late = "def";
  bad.name = late;
} // refused: dangling-borrow
```

**R4. Members are places of their own.** Changing one leaves the borrows of the others alone.

```cpp
struct Pair
{
  std::string a;
  std::string b;
};

auto apart(Pair &p) -> std::size_t
{
  const std::string &a = p.a;
  p.b = "new";
  return a.size();
}

auto whole(Pair &p) -> std::size_t
{
  const std::string &a = p.a;
  p = Pair();
  return a.size(); // refused: invalidated-borrow
}
```

**R5. The arguments of a call are used together.** An argument may not end a borrow that another argument of the same call holds. The object that a function is called on is an argument.

```cpp
auto append(std::string &to, const std::string &from) -> void
{
  to += from;
}

auto together() -> void
{
  std::string a = "a";
  const std::string b = "b";
  append(a, b);
  append(a, a); // refused: conflicting-borrow
}
```

**R6. Nothing is changed through a shared borrow**, or through something `const`, or through a const object whose member can change something else.

```cpp
auto through_const(const std::vector<int> &v) -> void
{
  const_cast<std::vector<int> &>(v).clear(); // refused: banned
}

struct AU_LIFETIME(a) Writer
{
  std::string &AU_IN(a) out;
};

auto through_member(const Writer &w) -> void
{
  w.out += "x"; // refused: mutable-from-shared
}
```

**R7. Where paths meet, everything counts.** After an `if`, a `switch`, `&&`, `||` or `?:`, a holder may hold what it could hold after any of the paths, and a borrow has ended if it ended on one of them.

```cpp
auto either(bool which) -> std::size_t
{
  std::string a = "a";
  std::string b = "b";
  const std::string *p = &a;
  if (which)
    p = &b;
  const std::string_view view = which ? a : b;
  b.clear();
  return view.size(); // refused: invalidated-borrow
}
```

**R8. A loop is checked for every round.** What an earlier round left behind is there at the start of the next, and the borrows of earlier rounds are told apart from those of this one.

```cpp
auto rounds(std::vector<std::string> &all) -> std::size_t
{
  std::string_view last;
  std::size_t n = 0;
  for (int i = 0; i < 3; ++i)
  {
    n += last.size(); // refused: dangling-borrow
    const std::string text = "abc";
    last = text;
  }
  for (const std::string &s : all)
    n += s.size();
  return n;
}
```

**R9. A range-based `for` borrows its range until it ends.**

```cpp
auto range(std::vector<int> &v) -> void
{
  for (const int x : v) // refused: invalidated-borrow
    v.push_back(x);
}
```

## 4. Signatures

**R10. A function is checked by itself.** Of a function that it calls, the validator only uses the declaration. So the declaration has to say where a borrow comes from, and the body is held to that.

**R11. A result may only borrow from where its `AU_IN` says**, and it has to be valid for as long.

```cpp
auto right(const std::string &AU_IN(a) x, const std::string &y) -> const std::string &AU_IN(a)
{
  return x;
}

auto wrong(const std::string &AU_IN(a) x, const std::string &y) -> const std::string &AU_IN(a)
{
  return y.empty() ? x : y; // refused: lifetime-mismatch
}

auto local() -> const std::string &AU_IN(static)
{
  const std::string text = "abc";
  return text; // refused: dangling-borrow
}
```

**R12. Without `AU_IN`**, a function of a class returns a borrow of its object. Another function returns one of its only parameter that can be borrowed from. If there are several, and exactly one is a reference that can be changed, a reference result that can be changed comes from that one, as long as no parameter holds borrows itself. Everything else is refused until it is written.

```cpp
struct Name
{
  std::string text;
  auto view() const -> std::string_view
  {
    return text;
  }
};

auto only(const std::string &x, int) -> const std::string &
{
  return x;
}

auto put(std::string &out, const std::string &x) -> std::string &
{
  out += x;
  return out;
}

auto unclear(const std::string &x, const std::string &y) -> const std::string & // refused: missing-lifetime
{
  return y.empty() ? x : y;
}
```

**R13. What a function stores in what it was given has to live as long.** Two borrows with the same name are treated as equally long. With different names, nothing is known about which is longer.

```cpp
auto same(std::string_view AU_IN(a) & to, std::string_view AU_IN(a) from) -> void
{
  to = from;
}

auto other(std::string_view AU_IN(a) & to, std::string_view AU_IN(b) from) -> void
{
  to = from;
} // refused: lifetime-mismatch
```

**R14. A class that holds a borrow says so**, with `AU_LIFETIME(a)` on itself and `AU_IN(a)` on the member. An object of it may not be used after what it borrows is gone.

```cpp
class AU_LIFETIME(text) Words
{
  std::string_view AU_IN(text) m_text;

public:
  explicit Words(std::string_view AU_IN(text) text) : m_text(text)
  {
  }
  auto rest() const -> std::string_view AU_IN(text)
  {
    return m_text;
  }
};

struct Quiet
{
  std::string_view text; // refused: missing-lifetime
};

auto outlives(const std::string &text) -> std::string_view
{
  const Words words(text);
  return words.rest(); // Comes from `text`, not from `words`.
}
```

**R15. Every declaration of a function has the same lifetimes**, also an override and the function that it replaces.

```cpp
auto twice(const int &AU_IN(a) x, const int &y) -> const int &AU_IN(a);
auto twice(const int &x, const int &AU_IN(b) y) -> const int &AU_IN(b) // refused: annotation-mismatch
{
  return x;
}
```

**R16. A function pointer has no marks**, so only a function whose lifetimes are those of R12 fits.

```cpp
auto second(const int &x, const int &AU_IN(b) y) -> const int &AU_IN(b)
{
  return y;
}

auto first(const int &x) -> const int &
{
  return x;
}

auto pointers() -> void
{
  const int &(*f)(const int &) = &first;
  const int &(*g)(const int &, const int &) = &second; // refused: annotation-mismatch
}
```

## 5. Values

**R17. Everything has a value before it is read.** Every member has one before the body of a constructor starts, and is only made from members that have one already.

```cpp
auto no_value() -> int
{
  int x; // refused: uninitialized
  return x;
}

struct Order
{
  int a;
  int b;
  Order() : a(b), b(1) // refused: uninitialized
  {
  }
};
```

**R18. What was moved from is not used** until it has a new value. Nothing is moved out of a borrow, unless the place gets a new value before the function returns.

```cpp
auto take(std::string s) -> std::size_t
{
  return s.size();
}

auto moved() -> std::size_t
{
  std::string s = "abc";
  const std::size_t n = take(std::move(s));
  return n + s.size(); // refused: use-after-move
}

auto again() -> std::size_t
{
  std::string s = "abc";
  const std::size_t n = take(std::move(s));
  s = "def";
  return n + s.size();
}

auto hole(std::string &s) -> std::size_t
{
  return take(std::move(s)); // refused: move-from-borrow
}
```

**R19. A `unique_ptr`, a `shared_ptr` or a function pointer is only followed where it cannot be empty.** That is known after a comparison on the same path, after `make_unique` or a function that only returns such, or from an `AU_INVARIANT(m_p != nullptr)` of the class. A trusted `return` counts if the function has an `AU_ENSURES(r, r != nullptr)`. Anything that may change it takes the knowledge away.

```cpp
auto checked(const std::unique_ptr<int> &p) -> int
{
  return p ? *p : 0;
}

auto unchecked(const std::unique_ptr<int> &p) -> int
{
  return *p; // refused: maybe-empty
}

auto changed(std::unique_ptr<int> &p) -> int
{
  if (!p)
    return 0;
  p.reset();
  return *p; // refused: maybe-empty
}
```

**R20. An index is checked**, when the program runs or by the validator. The containers of the library check theirs (A3). An index into an array that is a variable is checked by the compiler, if it is built with the check for that (`-fsanitize=array-bounds`). For any other array, such as a member of a class, it has to be a constant inside it, or a range-based `for`. The null at the end of a `std::string` is not changed: `s[i] = c` is refused, because the library allows `s[s.size()]`, and `s.at(i) = c` is fine.

```cpp
auto element(const std::vector<int> &v, std::size_t i) -> int
{
  return v[i]; // Stops the program if it is wrong.
}

struct Three
{
  int x[3];
};

auto in_array(const Three &t, std::size_t i) -> int
{
  const int x[3] = {1, 2, 3};
  return x[2] + x[i] + t.x[i]; // refused: bounds
}
```

**R21. A raw pointer is not followed.** It can be held, compared and passed on, and what it borrows is tracked.

```cpp
auto follow(const int *p) -> int
{
  return p == nullptr ? 0 : *p; // refused: raw-pointer
}
```

**R22. An iterator is a borrow of a position.** It ends when its container may have added, removed or moved an element, but not when one changes. It is followed, advanced or erased only after a comparison with `end()` of the same container. It stays a local variable.

```cpp
auto drop_zeros(std::vector<int> &v) -> void
{
  for (auto it = v.begin(); it != v.end();)
    if (*it == 0)
      it = v.erase(it);
    else
      ++it;
}

auto stale(std::vector<int> &v) -> int
{
  auto it = v.begin();
  if (it == v.end())
    return 0;
  v.push_back(1);
  return *it; // refused: invalidated-borrow
}
```

**R23. Arithmetic does not leave what is defined.** Where a signed number can overflow, a divisor be zero, a shift be too long or a conversion from floating point not fit, the program has to be built so that it stops there. A value of an enum without a fixed type stays in its range. A program with a loop or a recursion that may never end has to be built with `-fno-finite-loops`, because C++ otherwise lets the compiler remove it, and the code after it. On Linux it also has to be built with `-fstack-clash-protection`, so that a function with large variables cannot skip the guard page at the end of the stack. A number goes into a smaller type only with a cast that somebody wrote.

```cpp
enum Small
{
  One,
  Two
};

auto outside(int n) -> Small
{
  return static_cast<Small>(n); // refused: enum-range
}
```

**R24. Every path of a function returns a value**, and a `[[noreturn]]` function never returns. A `switch` over an enum without a `default` names every value of it.

```cpp
auto forgotten(int n) -> int
{
  if (n > 0)
    return n;
} // refused: missing-return
```

**R25. The order of evaluation is never relied on.** If C++ does not say which of two parts of an expression comes first, one may not change what the other uses.

```cpp
auto unordered(int i) -> int
{
  return i++ + i; // refused: unsequenced
}
```

## 6. Lambdas

**R26. The body of a lambda decides how it borrows.** A capture that the body changes is a mutable borrow. The lambda then holds it for as long as it is used.

**R27. A lambda that changes what it captured is not copied.** It can be moved or passed by reference.

```cpp
auto captured() -> std::size_t
{
  std::string s = "abc";
  const auto add = [&] { s += "x"; };
  add();
  s.clear();
  add(); // refused: invalidated-borrow
  return s.size();
}

auto copied(std::string &s) -> void
{
  auto add = [&s] { s += "x"; };
  auto same = add; // refused: copied-lambda
  same();
}
```

## 7. Globals and threads

**R28. A global never changes, and starts with a constant.** Strict code only uses globals that are `const`, and the same goes for `static` and `thread_local` variables in a function. The one exception is writing to `std::cout`, `std::cerr` and `std::clog`. The initial value is known when the program is compiled, so no global can be read before it has one. A destructor of a global reads no other that may be gone by then, in this file or another.

```cpp
constexpr int LIMIT = 3;
int g_count = 0;

auto below(int n) -> bool
{
  return n < LIMIT;
}

const bool g_below = below(1); // refused: unsupported

auto count() -> int
{
  return g_count; // refused: mutable-global
}
```

**R29. What goes to another thread is send, and what several use at once is sync.** A type is, if all of its parts are. What allows a change without being `const` is not sync, and what shares such a thing is not send. A class with trusted code is neither until it says so. Strict code starts no thread itself, so the trusted function that does marks its parameters.

```cpp
template <typename F>
AU_TRUSTED("runs f on another thread and waits for it") auto on_thread(AU_NEEDS_SEND F f) -> void
{
  f();
}

auto sends() -> void
{
  const auto shared = std::make_shared<int>(1);
  on_thread([] {});
  on_thread([shared] {}); // refused: not-send
}
```

## 8. Other code

**R30. Strict code only relies on Strict and Trusted files.** A function of another file is only called if somebody checked it or vouches for it. The same goes for the operators, constructors and destructors that a call runs without naming them.

A class of another library is only used if it is nothing but numbers, all the way down: no pointer, reference or union, nothing `mutable`, and no code that runs when it is made without arguments, copied or destroyed. Strict code can hold it and use its public members. Its constructors with arguments are functions like any other, except for a `constexpr` variable, where the compiler works out the value and refuses undefined behavior.

**R31. Trusted code says why it is right**, in a text that is not empty. If it is only right when its caller keeps a promise, it is marked, and Strict code cannot call it.

```cpp
AU_TRUSTED("the caller keeps to the size") AU_NEEDS_TRUSTED("i is below the size")
auto at_unchecked(const int *p, std::size_t i) -> int
{
  return p[i];
}

auto promises(const int *p) -> int
{
  return at_unchecked(p, 0); // refused: needs-trusted
}

auto why() -> int
{
  AU_TRUSTED("") // refused: trusted-reason
  {
    return 1;
  }
}
```

**R32. The library is used by its model.** A class of the library is used by an exact rule, or by assuming the worst that its type allows: the result borrows from every argument, and what is not `const` has changed. If neither is known to be right, it is refused.

```cpp
auto unknown(int x, int low, int high) -> int
{
  return std::clamp(x, low, high); // refused: unknown-library
}
```

**R33. What nothing can check is not there.** Unions, casts between pointers or away from `const`, and `mutable` members are `banned`. `new` and `delete` fall under `raw-pointer`, and `goto` and inline assembly under R35.

```cpp
union Either // refused: banned
{
  int i;
  float f;
};
```

**R34. There are no exceptions in Strict, and none gets through it.** Other files may use them. Where one could reach a Strict or trusted function, the program stops there. A failure is in the type of the result, and what is marked `[[nodiscard]]`, as Auxid's `Result` is, may not be dropped in silence.

```cpp
[[nodiscard]] auto save(int n) -> bool
{
  return n > 0;
}

auto saves(int n) -> void
{
  save(n); // refused: ignored-result
  static_cast<void>(save(n));
}
```

**R35. What the validator does not know is refused.** There is no part of C++ that it passes over in silence. The rule is `unsupported`, or the validator says that a file, a template or a definition was not checked: `not-checked`, `not-instantiated`, `not-linked`.

```cpp
struct Point
{
  int x;
};

auto member(const Point &p) -> int
{
  int Point::*which = &Point::x; // refused: unsupported
  return p.*which; // refused: unsupported
}
```

**R36. The files of a program agree** about what they share: every type, inline function and lifetime, and the flags that turn checks on.

## 9. What this text leaves open

- **The model of the library** is a table, [Library.lean](../src/validator/rules/Library.lean): which classes and functions Strict code may use, and what each does with borrows. What does not fit into a row, such as a pointer with a length or the rules for streams, is in the code (`src/validator/borrow.cpp`). Here is only the principle (R32).
- **Which borrow a call ends** depends on details, such as that `v[i]` starts as a shared borrow and becomes mutable when it is used that way. They make more programs pass. A review has to look at each.
- **A program can use up its stack.** The guard page of the system then ends it with a crash. A function with variables larger than that page could skip it. On Linux the compiler prevents that, and on macOS it refuses such a function. `recursion` warns about functions that call themselves where nothing shows a limit, but it only looks for signs, and not across files.
- **Nothing connects these rules to the code but the examples.** The plan is a model in Lean of a small language with these rules, a proof that an accepted program of it is never undefined, and then a comparison of model and validator.

## 10. Which report belongs to which rule

`auxid explain` says how each is usually fixed.

| Report | Rule |
|--------|------|
| `annotation-mismatch` | R15, R16 |
| `banned` | R6, R33 |
| `bounds` | R20 |
| `build-mismatch`, `link-mismatch` | R36 |
| `conflicting-borrow` | R5 |
| `copied-lambda` | R27 |
| `dangling-borrow` | R3, R8, R11 |
| `destroyed-global`, `init-order`, `mutable-global`, `unchecked-global` | R28 |
| `enum-range`, `finite-loops`, `narrowing`, `stack-probes`, `unchecked-arithmetic` | R23 |
| `exception`, `exception-border` | R34 |
| `hidden-borrow`, `missing-lifetime` | R12, R14 |
| `hidden-code`, `module`, `not-checked`, `not-instantiated`, `not-linked`, `unsupported` | R35 |
| `ignored-result` | R34 |
| `invalidated-borrow` | R2, R4, R7, R9, R22, R26 |
| `lifetime-mismatch` | R11, R13 |
| `maybe-empty` | R19, R22 |
| `string-end` | R20 |
| `missing-case`, `missing-return` | R24 |
| `move-from-borrow`, `use-after-move` | R18 |
| `mutable-from-shared` | R6 |
| `needs-trusted`, `trusted-reason` | R31 |
| `not-send`, `not-sync` | R29 |
| `profile`, `unchecked-call` | R30 |
| `raw-pointer` | R21, R33 |
| `unhardened` | A3, R20 |
| `uninitialized` | R17 |
| `unknown-library` | R32 |
| `unsequenced` | R25 |

The other reports are not about these rules: `lean-setup`, `lean-stale`, `not-translatable` and `unproven` are about proofs, `spec` is about conditions and marks in the wrong place, `runtime` and `sanitizer` come from running the program, `not-compliant` and `switch-default` (an error of its own in Strict) are other parts of the Rigid C++ contract, and `likely-bug`, `lost-flag`, `missing-goal`, `missing-mark` (A1), `mixed-range`, `recursion`, `signed-digits`, `silenced` and `weak-goal` are advice. `move-const` and `lost-change` are errors, because the first is a copy that looks like a move, and the second changes a copy that nobody reads.
