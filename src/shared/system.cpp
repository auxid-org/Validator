// auxid: what differs between operating systems.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#include "system.hpp"

#include <llvm/Support/raw_ostream.h>
#include <llvm/ADT/StringExtras.h>
#include <llvm/Support/Path.h>
#include <llvm/Support/Program.h>

#include <cstdlib>
#include <filesystem>

#if defined(_WIN32)
#  include <llvm/Support/JSON.h>

#  define NOMINMAX
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>
#endif

using llvm::StringRef;

namespace av
{
  auto shorten(const std::string &file) -> std::string
  {
    std::error_code failed;
    static const std::string here = std::filesystem::weakly_canonical(".", failed).generic_string() + "/";
    const std::string path = std::filesystem::weakly_canonical(file, failed).generic_string();
    if (failed || path.empty())
      return file;
    return StringRef(path).starts_with(here) ? path.substr(here.size()) : path;
  }

  auto is_in(StringRef file, const std::vector<std::string> &places) -> bool
  {
    const std::string all = "/" + file.str() + "/";
    for (const std::string &p : places)
    {
      StringRef name = StringRef(p).trim("/");
      name.consume_front("./");
      if (!name.empty() && StringRef(all).contains("/" + name.str() + "/"))
        return true;
    }
    return false;
  }

  auto set_env(const char *name, const std::string &value) -> void
  {
#if defined(_WIN32)
    ::_putenv_s(name, value.c_str());
#else
    ::setenv(name, value.c_str(), 1);
#endif
  }

#if defined(_WIN32)
  namespace
  {
    // The tools themselves are set to UTF-8 by their manifest, so this asks for what the system uses.
    auto old_encoding() -> UINT
    {
      DWORD page = 0;
      const int got = ::GetLocaleInfoEx(LOCALE_NAME_SYSTEM_DEFAULT, LOCALE_IDEFAULTANSICODEPAGE | LOCALE_RETURN_NUMBER,
                                        reinterpret_cast<LPWSTR>(&page), sizeof(page) / sizeof(wchar_t));
      return got != 0 && page != 0 ? page : 1252;
    }
  } // namespace
#endif

  auto is_plain_path(const std::string &path) -> bool
  {
#if defined(_WIN32)
    return llvm::isASCII(path);
#else
    static_cast<void>(path);
    return true;
#endif
  }

  auto to_utf8(llvm::StringRef text) -> std::string
  {
#if defined(_WIN32)
    if (llvm::json::isUTF8(text))
      return text.str();
    const UINT page = old_encoding();
    std::string all;
    while (!text.empty())
    {
      const size_t end = text.find('\n');
      const llvm::StringRef line = text.take_front(end == llvm::StringRef::npos ? end : end + 1);
      text = text.drop_front(line.size());
      if (llvm::json::isUTF8(line))
      {
        all += line;
        continue;
      }
      std::wstring wide(line.size(), L'\0'); // Never more units than there were bytes.
      wide.resize(::MultiByteToWideChar(page, 0, line.data(), static_cast<int>(line.size()), wide.data(),
                                        static_cast<int>(wide.size())));
      std::string narrow(wide.size() * 3, '\0');
      narrow.resize(::WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), narrow.data(),
                                          static_cast<int>(narrow.size()), nullptr, nullptr));
      all += wide.empty() ? llvm::json::fixUTF8(line) : narrow;
    }
    return all;
#else
    return text.str();
#endif
  }

  auto file_name(llvm::StringRef path) -> std::string
  {
    return llvm::sys::path::filename(path).str();
  }

  auto start_log(const std::string &path) -> void
  {
    if (path.empty())
      return;
    std::error_code failed;
    llvm::sys::fs::create_directories(llvm::sys::path::parent_path(path));
    const llvm::raw_fd_ostream empty(path, failed);
  }

  auto find_program(const std::string &program) -> std::optional<std::string>
  {
    if (llvm::sys::path::has_parent_path(program))
      return llvm::sys::fs::can_execute(program) ? std::optional(program) : std::nullopt;
    const auto found = llvm::sys::findProgramByName(program);
    return found ? std::optional(*found) : std::nullopt;
  }
} // namespace av
