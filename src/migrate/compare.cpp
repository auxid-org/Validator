// auxid-migrate: compares the machine code of a project before and after a change.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#include "compare.hpp"

#include "system.hpp"

#include <llvm/Support/FileSystem.h>
#include <llvm/Support/JSON.h>
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/Program.h>
#include <llvm/Support/ThreadPool.h>
#include <llvm/Support/raw_ostream.h>

#include <filesystem>
#include <mutex>
#include <set>

using namespace llvm;
namespace fs = std::filesystem;

namespace migrate
{
  auto read(const std::string &file) -> std::optional<std::string>
  {
    const auto text = MemoryBuffer::getFile(file);
    return text ? std::optional((*text)->getBuffer().str()) : std::nullopt;
  }

  auto write(const std::string &file, StringRef text) -> bool
  {
    std::error_code failed;
    raw_fd_ostream out(file, failed);
    if (failed)
      return false;
    out << text;
    out.close();
    const bool bad = out.has_error();
    out.clear_error();
    return !bad;
  }

  auto counted(size_t n, const char *what) -> std::string
  {
    return std::to_string(n) + " " + what + (n == 1 ? "" : "s");
  }

  auto print_list(const std::vector<std::string> &lines) -> void
  {
    for (size_t i = 0; i < lines.size() && i < 20; ++i)
      outs() << "  " << lines[i] << "\n";
    if (lines.size() > 20)
      outs() << "  and " << lines.size() - 20 << " more\n";
  }

  namespace
  {
    struct Command
    {
      std::string file;
      std::string directory;
      std::vector<std::string> args; // The compiler first. Without what is about output files and debugging.
      bool makes_module = false;
    };

    auto read_commands(const std::string &build, std::string &why) -> std::vector<Command>
    {
      const std::string database = build + "/compile_commands.json";
      const auto text = read(database);
      Expected<json::Value> v = json::parse(text.value_or(""));
      if (!v || !v->getAsArray())
      {
        if (!v)
          consumeError(v.takeError());
        why = database + " is missing or cannot be read. The build directory is -p=<dir>";
        return {};
      }
      std::vector<Command> commands;
      for (const json::Value &e : *v->getAsArray())
      {
        const json::Object *o = e.getAsObject();
        if (!o)
          continue;
        std::vector<std::string> words;
        if (const json::Array *a = o->getArray("arguments"))
        {
          for (const json::Value &w : *a)
            words.push_back(w.getAsString().value_or("").str());
        }
        else
          words = av::split_command(o->getString("command").value_or(""));
        Command c;
        c.directory = o->getString("directory").value_or(".").str();
        const fs::path file = o->getString("file").value_or("").str();
        c.file = av::shorten((file.is_absolute() ? file : fs::path(c.directory) / file).string());
        if (!words.empty() && StringRef(av::file_name(words[0])).contains("ccache"))
          words.erase(words.begin());
        for (size_t i = 0; i < words.size(); ++i)
        {
          const StringRef w = words[i];
          if (w == "-o" || w == "-MF" || w == "-MT" || w == "-MQ")
            ++i;
          else if (w != "-MD" && w != "-MMD" && w != "-MP" && !w.starts_with("-fmodule-output"))
            c.args.push_back(words[i]);
          c.makes_module = c.makes_module || w.starts_with("-fmodule-output") ||
                           (w.starts_with("@") &&
                            StringRef(read((fs::path(c.directory) / w.drop_front().str()).string()).value_or(""))
                                .contains("-fmodule-output"));
        }
        if (!c.args.empty())
          commands.push_back(std::move(c));
      }
      if (commands.empty())
        why = database + " has no files in it";
      return commands;
    }

    // Runs a compiler in the directory of its command.
    auto run(const Command &c, const std::vector<std::string> &more, const std::string &log) -> bool
    {
#if defined(_WIN32)
      // Few computers with Windows have a shell for this. A program starts in the current directory, and all threads
      // share that. Nothing else here uses it.
      static std::mutex current;
      const auto program = av::find_program(c.args[0]);
      if (!program)
        return false;
      std::vector<StringRef> args(c.args.begin(), c.args.end());
      args.insert(args.end(), more.begin(), more.end());
      av::start_log(log);
      const std::optional<StringRef> redirects[] = {StringRef(""), StringRef(log), StringRef(log)};
      sys::ProcessInfo started;
      {
        const std::lock_guard lock(current);
        std::error_code failed;
        const fs::path before = fs::current_path(failed);
        fs::current_path(c.directory, failed);
        if (failed)
          return false;
        started = sys::ExecuteNoWait(*program, args, std::nullopt, redirects);
        fs::current_path(before, failed);
      }
      return started.Pid != sys::ProcessInfo::InvalidPid && sys::Wait(started, std::nullopt).ReturnCode == 0;
#else
      const auto shell = av::find_program("sh");
      if (!shell)
        return false;
      std::vector<StringRef> args = {*shell, "-c", "cd \"$0\" && exec \"$@\"", c.directory};
      args.insert(args.end(), c.args.begin(), c.args.end());
      args.insert(args.end(), more.begin(), more.end());
      av::start_log(log);
      return sys::ExecuteAndWait(*shell, args, std::nullopt, {StringRef(""), StringRef(log), StringRef(log)}) == 0;
#endif
    }

    // The files in what -MD writes.
    auto read_dependencies(const std::string &file) -> std::vector<std::string>
    {
      const std::string text = read(file).value_or("");
      std::vector<std::string> names;
      std::string name;
      const size_t start = text.find(": ");
      for (size_t i = start == std::string::npos ? text.size() : start + 2; i <= text.size(); ++i)
      {
        const char c = i < text.size() ? text[i] : '\n';
        const char next = i + 1 < text.size() ? text[i + 1] : '\0';
        if (c == '\\' && (next == '\n' || next == '\r'))
          continue;
        if ((c == '\\' && (next == ' ' || next == '#')) || (c == '$' && next == '$'))
          name += text[++i];
        else if (c != ' ' && c != '\n' && c != '\r' && c != '\t')
          name += c;
        else if (!name.empty())
          names.push_back(std::exchange(name, ""));
      }
      return names;
    }

    enum class Outcome
    {
      Untouched, // It has no annotations.
      Same,
      Different,
      Unknown,
    };

    struct Compared
    {
      Outcome outcome = Outcome::Unknown;
      std::string why;
      std::set<std::string> files; // The changed files in it.
    };

    auto first_error(const std::string &log) -> std::string
    {
      const std::string text = read(log).value_or("");
      SmallVector<StringRef> lines;
      StringRef(text).split(lines, '\n');
      for (const StringRef l : lines)
        if (l.contains("error: "))
          return l.split("error: ").second.str();
      return lines.empty() ? "" : lines[0].str();
    }

    // `changed` has the place of the new text for every file that changes.
    auto compare(const Command &c, const std::map<std::string, std::string> &changed, const std::string &base,
                 const std::string &how) -> Compared
    {
      Compared result;
      const auto unknown = [&](std::string why) {
        result.outcome = Outcome::Unknown;
        result.why = std::move(why);
        return result;
      };
      const std::string log = base + ".log";
      const auto options = [&](const std::string &name) {
        std::vector<std::string> more = {"-g0", "-U__auxid_validator__", "-Wno-unused-command-line-argument", "-o",
                                         base + name + ".o"};
#if defined(_WIN32) // Without this, the time is in every object file.
        more.push_back("-mno-incremental-linker-compatible");
#endif
        if (c.makes_module)
          more.push_back("-fmodule-output=" + base + name + ".pcm");
        return more;
      };
      std::vector<std::string> more = options("1");
      more.insert(more.end(), {"-MD", "-MF", base + ".d"});
      if (!run(c, more, log))
        return unknown("it does not compile as it is: " + first_error(log));

      // The compiler finds files by the names that it uses itself, so these are the names to replace.
      json::Array roots;
      std::set<std::string> expected;
      for (const std::string &d : read_dependencies(base + ".d"))
      {
        const fs::path path = fs::path(d).is_absolute() ? fs::path(d) : fs::path(c.directory) / d;
        const std::string file = av::shorten(path.string());
        const auto it = changed.find(file);
        if (it == changed.end())
          continue;
        result.files.insert(file);
        expected.insert(it->second);
        roots.push_back(json::Object{
            {"type", "file"}, {"name", path.lexically_normal().generic_string()}, {"external-contents", it->second}});
      }
      if (result.files.empty())
      {
        result.outcome = Outcome::Untouched;
        return result;
      }
      const auto overlay = [&](bool real_names) {
        const std::string file = base + (real_names ? ".names.yaml" : ".yaml");
        std::string text;
        raw_string_ostream(text) << json::Value(
            json::Object{{"version", 0}, {"use-external-names", real_names}, {"roots", json::Array(roots)}});
        write(file, text);
        return "-ivfsoverlay" + file;
      };
      // If the compiler read the old text after all, both would be the same for the wrong reason.
      more = {"-U__auxid_validator__",
              "-Wno-unused-command-line-argument",
              overlay(true),
              "-M",
              "-MF",
              base + ".new.d",
              "-o",
              base + ".new.d"};
      if (!run(c, more, log))
        return unknown("it does not compile " + how + ": " + first_error(log));
      std::set<std::string> seen;
      for (const std::string &d : read_dependencies(base + ".new.d"))
        seen.insert(fs::path(d).lexically_normal().generic_string());
      for (const std::string &e : expected)
        if (!seen.count(fs::path(e).lexically_normal().generic_string()))
          return unknown("the compiler did not read the new text");
      more = options("2");
      more.push_back(overlay(false));
      if (!run(c, more, log))
        return unknown("it does not compile " + how + ": " + first_error(log));
      const auto one = read(base + "1.o");
      const auto two = read(base + "2.o");
      if (!one || !two)
        return unknown("the compiler wrote no object file");
      result.outcome = *one == *two ? Outcome::Same : Outcome::Different;
      return result;
    }
  } // namespace

  auto compare_code(const std::string &build, unsigned jobs, const std::map<std::string, std::string> &texts,
                    const std::string &how) -> int
  {
    std::string why;
    const std::vector<Command> commands = read_commands(build, why);
    if (commands.empty())
    {
      errs() << "auxid-migrate: " << why << "\n";
      return 2;
    }
    SmallString<128> dir;
    if (sys::fs::createUniqueDirectory("auxid-compare", dir))
    {
      errs() << "auxid-migrate: cannot create a temporary directory\n";
      return 2;
    }
    av::set_env("SOURCE_DATE_EPOCH", "0"); // For __DATE__ and __TIME__.
    std::map<std::string, std::string> changed;
    for (const auto &[file, text] : texts)
    {
      const std::string place = (dir + "/" + Twine(changed.size()) + "." + av::file_name(file)).str();
      write(place, text);
      changed.emplace(file, place);
    }
    std::vector<Compared> results(commands.size());
    {
      DefaultThreadPool pool(hardware_concurrency(jobs));
      for (size_t i = 0; i < commands.size(); ++i)
        if (StringRef(commands[i].file).ends_with(".c"))
          results[i].outcome = Outcome::Untouched;
        else
          pool.async([&, i] { results[i] = compare(commands[i], changed, (dir + "/c" + Twine(i)).str(), how); });
      pool.wait();
    }
    sys::fs::remove_directories(dir);

    std::set<std::string> seen;
    std::vector<std::string> different;
    std::vector<std::string> unknown;
    size_t same = 0;
    for (size_t i = 0; i < results.size(); ++i)
    {
      const Compared &c = results[i];
      seen.insert(c.files.begin(), c.files.end());
      same += c.outcome == Outcome::Same;
      if (c.outcome == Outcome::Different)
        different.push_back(commands[i].file);
      else if (c.outcome == Outcome::Unknown)
        unknown.push_back(commands[i].file + ": " + c.why);
    }
    std::vector<std::string> alone;
    for (const auto &[file, _] : texts)
      if (!seen.count(file))
        alone.push_back(file);

    outs() << counted(same, "compiled file") << (same == 1 ? " has" : " have") << " exactly the same machine code "
           << how << "\n";
    if (!different.empty())
    {
      outs() << counted(different.size(), "compiled file") << (different.size() == 1 ? " has" : " have")
             << " other machine code " << how << ":\n";
      print_list(different);
    }
    if (!unknown.empty())
    {
      outs() << counted(unknown.size(), "file") << " could not be compared:\n";
      print_list(unknown);
    }
    if (!alone.empty())
    {
      outs() << counted(alone.size(), "file") << (alone.size() == 1 ? " is" : " are") << " not in any comparison:\n";
      print_list(alone);
    }
    return !different.empty() ? 1 : !unknown.empty() ? 2 : 0;
  }
} // namespace migrate
