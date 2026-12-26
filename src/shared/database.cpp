// auxid: which files a build compiles.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#include "database.hpp"

#include <llvm/Support/JSON.h>
#include <llvm/Support/MemoryBuffer.h>

#include <filesystem>

using namespace llvm;
namespace fs = std::filesystem;

namespace av
{
  // CMake also lists the modules of the standard library: std.ixx, std.cppm or std.cc, and the same with std.compat.
  static auto is_standard_module(const fs::path &file) -> bool
  {
    const std::string stem = file.stem().string();
    const std::string end = file.extension().string();
    return (stem == "std" || stem == "std.compat") && (end == ".ixx" || end == ".cppm" || end == ".cc");
  }

  auto compiled_files(const std::string &build, std::string &why) -> std::set<std::string>
  {
    const std::string database = build + "/compile_commands.json";
    const auto text = MemoryBuffer::getFile(database);
    if (!text)
    {
      std::set<std::string> files = files_of_ninja(build);
      if (!files.empty())
        return files;
      why = database + " is missing. With CMake, configure with -DCMAKE_EXPORT_COMPILE_COMMANDS=ON";
      return {};
    }
    Expected<json::Value> commands = json::parse((*text)->getBuffer());
    if (!commands || !commands->getAsArray())
    {
      if (!commands)
        consumeError(commands.takeError());
      why = database + " cannot be read";
      return {};
    }
    std::set<std::string> files;
    for (const json::Value &v : *commands->getAsArray())
      if (const json::Object *o = v.getAsObject())
      {
        const fs::path file = o->getString("file").value_or("").str();
        if (is_standard_module(file))
          continue;
        files.insert(file.is_absolute() ? file.string()
                                        : (fs::path(o->getString("directory").value_or("").str()) / file).string());
      }
    if (files.empty())
      why = database + " has no files in it";
    return files;
  }
} // namespace av
