// auxid-validator: whether libraries that are believed are built with the same checks as the code that uses them.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// A library is checked in a project of its own, with the flags of that project. Here it is compiled again, and nothing
// makes sure that it still stops at a wrong index. A module can even take that check away from the code that imports
// it, because its functions come along as they were compiled. So this compares the commands of the build.

#include "common.hpp"
#include "system.hpp"

#include <llvm/ADT/SetOperations.h>
#include <llvm/ADT/StringExtras.h>
#include <llvm/Support/Path.h>

using namespace clang;
using llvm::StringRef;

namespace av
{
  namespace
  {
    constexpr const char *HARDENED = "the standard library stops at a wrong index or an empty value";
    constexpr const char *ARITHMETIC[] = {"signed-integer-overflow", "integer-divide-by-zero", "shift-exponent",
                                          "float-cast-overflow", "array-bounds"};
    constexpr const char *ENDLESS = "-fno-finite-loops";
    constexpr const char *PROBES = "-fstack-clash-protection";
    constexpr const char *FRAMES = "-Wframe-larger-than and -Werror=frame-larger-than"; // In its place on macOS.

    // Which checks a command turns on. The last flag counts, as for the compiler.
    auto checks_of(const std::vector<std::string> &args) -> std::set<std::string>
    {
      std::set<std::string> on;
      bool frame_errors = false;
      const auto set = [&](const std::string &name, bool value) {
        if (value)
          on.insert(name);
        else
          on.erase(name);
      };
      for (size_t i = 0; i < args.size(); ++i)
      {
        StringRef arg = args[i];
        const bool define = arg.consume_front("-D");
        if (define || arg.consume_front("-U"))
        {
          if (arg.empty() && i + 1 < args.size())
            arg = args[++i];
          const auto [name, value] = arg.split('=');
          if (name == "_LIBCPP_HARDENING_MODE")
            set(HARDENED, define && !value.ends_with("_NONE"));
          else if (name == "_GLIBCXX_ASSERTIONS")
            set(HARDENED, define);
          else if (name == "_MSVC_STL_HARDENING")
            set(HARDENED, define && value == "1");
          continue;
        }
        if (arg == ENDLESS || arg == "-ffinite-loops")
          set(ENDLESS, arg == ENDLESS);
        if (arg == PROBES || arg == "-fno-stack-clash-protection")
          set(PROBES, arg == PROBES);
        if (arg.starts_with("-Wframe-larger-than=") || arg == "-Wno-frame-larger-than")
          set(FRAMES, arg != "-Wno-frame-larger-than");
        if (arg == "-Werror" || arg == "-Werror=frame-larger-than" || arg == "-Wno-error" ||
            arg == "-Wno-error=frame-larger-than")
          frame_errors = !arg.starts_with("-Wno-");
        if (arg == "-fwrapv")
          on.insert(ARITHMETIC[0]);
        const bool more = arg.consume_front("-fsanitize=");
        if (!more && !arg.consume_front("-fno-sanitize="))
          continue;
        for (const StringRef name : llvm::split(arg, ','))
          for (const char *a : ARITHMETIC)
            // "undefined" has all of these but one.
            if (name == a || name == "all" || (name == "undefined" && StringRef(a) != ARITHMETIC[3]))
              set(a, more);
      }
      if (!frame_errors) // A warning alone does not stop the build.
        on.erase(FRAMES);
      return on;
    }

    // Whether it is C++. C has none of these library checks, and is a matter of its own.
    auto is_cpp(StringRef file) -> bool
    {
      return llvm::sys::path::extension(file) != ".c" && llvm::sys::path::extension(file) != ".S" &&
             llvm::sys::path::extension(file) != ".s" && llvm::sys::path::extension(file) != ".m";
    }
  } // namespace

  auto check_believed(Results &results, const Options &options, const std::vector<BuildCommand> &commands,
                      const std::set<std::string> &checked) -> void
  {
    // What all code of the project itself is built with.
    std::optional<std::set<std::string>> wanted;
    std::map<std::string, std::set<std::string>> missing; // The files that lack a check.
    for (const BuildCommand &c : commands)
      if (checked.count(c.file) && !is_in(c.file, options.believe) && !is_in(c.file, options.exclude))
      {
        const auto has = checks_of(c.args);
        if (!wanted)
          wanted = has;
        else
          llvm::set_intersect(*wanted, has);
      }
    if (!wanted)
      return;
    for (const BuildCommand &c : commands)
      if (is_cpp(c.file) && is_in(c.file, options.believe) && !is_in(c.file, options.exclude))
        for (const std::string &name : llvm::set_difference(*wanted, checks_of(c.args)))
          missing[name].insert(c.file);
    for (const auto &[name, files] : missing)
    {
      const bool library = name == HARDENED;
      const bool loops = name == ENDLESS;
      const bool probes = name == PROBES || name == FRAMES;
      const std::string more = files.size() == 1 ? "" : " (and " + std::to_string(files.size() - 1) + " more)";
      results.diagnostics.push_back(
          {*files.begin(),
           1,
           1,
           true,
           library  ? "unhardened"
           : loops  ? "finite-loops"
           : probes ? "stack-probes"
                    : "unchecked-arithmetic",
           "this believed file" + more + " is built without a check that the project has: " +
               (library || loops || probes ? name : "-fsanitize=" + name) +
               ". It may have been checked with it, so build the library with the same flags as the project",
           {}});
    }
  }
} // namespace av
