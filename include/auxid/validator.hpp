// auvld: the macros that C++ code uses to talk to the validator.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// An ordinary compiler sees nothing here: every macro expands to nothing, or to a statement that
// does nothing. The validator defines __auxid_validator__ and reads the attributes and calls below.
//
//   AU_PROFILE(strict);                    The rule profile of this file: strict, standard, legacy or trusted.
//   AU_PROFILE(trusted, "reason");         Trusted files say why.
//   class AU_LIFETIME(a) T                 T holds borrows with lifetime a.
//   StringView AU_IN(a) x                  x borrows with lifetime a. AU_IN(self): from the object. AU_IN(static): forever.
//   AU_TRUSTED("reason") { ... }           A block, or a function, that the borrow checker does not check.
//   class AU_SEND("reason") T              T may go to another thread, though trusted code or a pointer in it hides that.
//   class AU_SYNC("reason") T              Several threads may use one const T at the same time.
//   class AU_SYNC("reason", send) T        Its type arguments only need to be send. Or sync, or any. The default is both.
//   AU_NEEDS_SEND F f                      A parameter that goes to another thread. On a function: its object does.
//   AU_NEEDS_SYNC const T &x               A parameter that several threads use at the same time.
//   AU_NEEDS_TRUSTED("i < size()") f(i)    Only trusted code may call f, because nothing checks what it needs.
//   AU_NULL_TERMINATED const char *s       A parameter that must be a literal, or something else known to end in '\0'.
//                                          On a function: its result is.
//   AU_REQUIRES(condition);                What the function needs. Checked on entry under RIGID_RUNTIME_VALIDATION.
//   AU_ENSURES(result, condition);         What the function promises about its result.
//   AU_PROVEN;                             The promise must be proven in Lean.

#pragma once

#define AU_VALIDATOR_CONCAT_IMPL(x, y) x##y
#define AU_VALIDATOR_CONCAT(x, y) AU_VALIDATOR_CONCAT_IMPL(x, y)

#if defined(__auxid_validator__)

namespace au::validator
{
  template<typename F> constexpr auto requires_(const F &) -> void
  {
  }

  template<typename F> constexpr auto ensures_(const F &) -> void
  {
  }

  constexpr auto proven_() -> void
  {
  }
} // namespace au::validator

#  define AU_PROFILE(profile, ...)                                                                                     \
    struct [[clang::annotate("au::profile:" #profile __VA_OPT__(, ) __VA_ARGS__)]] AU_VALIDATOR_CONCAT(                \
        au_validator_profile_, __COUNTER__)
#  define AU_LIFETIME(a) [[clang::annotate("au::lifetime:" #a)]]
#  define AU_IN(a) [[clang::annotate_type("au::in", #a)]]
#  define AU_TRUSTED(reason) [[clang::suppress("au::trusted", reason)]]
#  define AU_SEND(reason, ...) [[clang::annotate("au::send", reason, #__VA_ARGS__)]]
#  define AU_SYNC(reason, ...) [[clang::annotate("au::sync", reason, #__VA_ARGS__)]]
#  define AU_NEEDS_SEND [[clang::annotate("au::needs_send")]]
#  define AU_NEEDS_SYNC [[clang::annotate("au::needs_sync")]]
#  define AU_NEEDS_TRUSTED(promise) [[clang::annotate("au::needs_trusted", promise)]]
#  define AU_NULL_TERMINATED [[clang::annotate("au::null_terminated")]]
#  define AU_REQUIRES(...) ::au::validator::requires_([&]() -> bool { return static_cast<bool>(__VA_ARGS__); })
#  define AU_ENSURES(result, ...)                                                                                      \
    ::au::validator::ensures_([&](const auto &result) -> bool { return static_cast<bool>(__VA_ARGS__); })
#  define AU_PROVEN ::au::validator::proven_()

#else

#  define AU_PROFILE(...) static_assert(true, "")
#  define AU_LIFETIME(a)
#  define AU_IN(a)
#  define AU_TRUSTED(reason)
#  define AU_SEND(...)
#  define AU_SYNC(...)
#  define AU_NEEDS_SEND
#  define AU_NEEDS_SYNC
#  define AU_NEEDS_TRUSTED(promise)
#  define AU_NULL_TERMINATED
#  define AU_ENSURES(...) static_cast<void>(0)
#  define AU_PROVEN static_cast<void>(0)

#  if defined(RIGID_RUNTIME_VALIDATION)
// What a false AU_REQUIRES does. Define it before including this header to call your own panic.
#    if !defined(AU_VALIDATOR_PANIC)
#      include <cstdio>
#      include <cstdlib>
#      define AU_VALIDATOR_PANIC(message)                                                                              \
        (std::fprintf(stderr, "%s:%d: panic: %s\n", __FILE__, __LINE__, message), std::abort())
#    endif
#    define AU_REQUIRES(...)                                                                                           \
      (static_cast<bool>(__VA_ARGS__) ? static_cast<void>(0)                                                           \
                                      : static_cast<void>(AU_VALIDATOR_PANIC("AU_REQUIRES failed: " #__VA_ARGS__)))
#  else
#    define AU_REQUIRES(...) static_cast<void>(0)
#  endif

#endif
