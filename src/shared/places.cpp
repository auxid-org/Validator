// auxid: where the tools find what they need while they run.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.
#include "places.hpp"
#include "system.hpp"

#include <clang/Basic/Version.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/MemoryBuffer.h>

#include <cstdlib>
#include <filesystem>
#include <vector>

namespace fs = std::filesystem;

namespace av
{
  namespace
  {
    // Empty if the program was not installed.
    auto installed() -> const std::string &
    {
      static const std::string found = [] {
        const std::string self = llvm::sys::fs::getMainExecutable("", reinterpret_cast<void *>(&installed));
        const fs::path share = fs::path(self).parent_path().parent_path() / "share/auxid";
        std::error_code failed;
        return fs::is_directory(share, failed) ? share.generic_string() : "";
      }();
      return found;
    }

    auto place(const char *there, const char *in_source) -> std::string
    {
      return installed().empty() ? std::string(AUXID_ROOT_DIR) + "/" + in_source : installed() + "/" + there;
    }
  } // namespace

  auto lean_dir() -> std::string
  {
    return place("lean", "src/validator/lean");
  }

  auto lean_version() -> std::string
  {
    const auto text = llvm::MemoryBuffer::getFile(place("lean-toolchain", "lean-toolchain"));
    return text ? (*text)->getBuffer().trim().str() : "";
  }

  auto templates_dir() -> std::string
  {
    return place("templates", "templates");
  }

  auto docs_dir() -> std::string
  {
    return place("docs", "docs");
  }

  auto packages_dir() -> std::string
  {
    const char *other = std::getenv("AUXID_PACKAGES");
    return other && *other ? other : place("packages", "packages");
  }

  auto library_dir() -> std::string
  {
    return place("library", "libauxid");
  }

  auto debug_script() -> std::string
  {
    return place("debug.py", "src/cli/debug.py");
  }

  auto sampler_source() -> std::string
  {
    return place("sampler.cpp", "src/cli/sampler.cpp");
  }

  auto resource_dir() -> std::string
  {
    return installed().empty() ? AUXID_RESOURCE_DIR : installed() + "/clang";
  }

  auto clang() -> std::string
  {
    static const std::string found = []() -> std::string {
      if (installed().empty())
        return AUXID_CLANG;
      std::vector<std::string> names = {"clang++-" + std::to_string(CLANG_VERSION_MAJOR)};
#if defined(__APPLE__)
      // The clang++ in PATH is mostly the one from Xcode, which cannot build Auxid.
      names.insert(names.end(), {"/opt/homebrew/opt/llvm/bin/clang++", "/usr/local/opt/llvm/bin/clang++"});
#endif
      names.push_back("clang++");
      std::error_code failed;
      for (const std::string &name : names)
        if (const auto path = find_program(name); path && fs::exists(*path, failed))
          return *path;
      return names.back();
    }();
    return found;
  }
} // namespace av
