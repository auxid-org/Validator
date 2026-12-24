// auxid: one command for every Auxid tool, and for new projects.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// Only a front end. It finds out what to pass to the other programs, which all work without it.

#include "database.hpp"
#include "places.hpp"
#include "system.hpp"
#include "toml.hpp"

#include <clang/Basic/Version.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/ADT/StringSwitch.h>
#include <llvm/Config/llvm-config.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/InitLLVM.h>
#include <llvm/Support/JSON.h>
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/Path.h>
#include <llvm/Support/Program.h>
#include <llvm/Support/Regex.h>
#include <llvm/Support/raw_ostream.h>

#include <algorithm>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

using namespace llvm;
namespace fs = std::filesystem;
using av::shorten;

namespace
{
  using Args = std::vector<std::string>;

  constexpr const char *PROJECT_FILE = "auxid.toml";

  auto fail(const Twine &why) -> int
  {
    errs() << "auxid: " << why << "\n";
    return 2;
  }

  auto read(const std::string &path) -> std::optional<std::string>
  {
    const auto text = MemoryBuffer::getFile(path);
    return text ? std::optional((*text)->getBuffer().str()) : std::nullopt;
  }

  auto write(const fs::path &path, StringRef text) -> bool
  {
    std::error_code failed;
    fs::create_directories(path.parent_path(), failed);
    raw_fd_ostream out(path.string(), failed);
    if (failed)
      return false;
    out << text;
    return true;
  }

  // Runs a program. With a log, everything that it prints goes there.
  auto run(const std::string &program, Args args, const std::string &log = "") -> int
  {
    const auto found = av::find_program(program);
    if (!found)
      return 127;
    args.insert(args.begin(), *found);
    const std::vector<StringRef> refs(args.begin(), args.end());
    outs().flush();
    if (log.empty())
      return sys::ExecuteAndWait(*found, refs);
    av::start_log(log);
    return sys::ExecuteAndWait(*found, refs, std::nullopt, {StringRef(), StringRef(log), StringRef(log)});
  }

  auto print_end(const std::string &log) -> void
  {
    const std::string text = read(log).value_or("");
    SmallVector<StringRef> lines;
    StringRef(text).rtrim().split(lines, '\n');
    // The first error, or else the end.
    size_t from = lines.size() > 40 ? lines.size() - 40 : 0;
    for (size_t i = 0; i < lines.size(); ++i)
      if (lines[i].contains("error: ") || lines[i].starts_with("CMake Error"))
      {
        from = i;
        break;
      }
    // Without what CMake and Ninja say about steps that went well.
    static const Regex step("^\\[ *[0-9]+[/%]");
    for (size_t i = from; i < lines.size() && i < from + 40; ++i)
      if (!step.match(lines[i]))
        errs() << lines[i] << "\n";
  }

  // The other programs are next to this one.
  auto tool(const char *program, const std::string &name) -> std::string
  {
    const std::string self = sys::fs::getMainExecutable(program, reinterpret_cast<void *>(&print_end));
    return (fs::path(self).parent_path() / (name + av::EXE)).string();
  }

  // ---- The project file

  struct Project
  {
    fs::path root;
    std::string build; // Empty if auxid makes its own.
    Args cmake;        // For configuring its own.
    Args paths;
    Args exclude; // Other libraries,
    Args believe; // and those that are checked in a project of their own.
    std::string profile;
    std::string compliance;
    Args sanitize_cmake; // For --sanitize.
    Args sanitize_ctest;
    bool found = false; // Whether there is a project file.
  };

  // Reads auxid.toml, here or above. It may be missing, because everything in it has a default.
  auto read_project(std::string &why) -> std::optional<Project>
  {
    Project p;
    p.root = fs::current_path();
    for (fs::path d = p.root;; d = d.parent_path())
    {
      if (fs::exists(d / PROJECT_FILE))
      {
        p.root = d;
        p.found = true;
        break;
      }
      if (d == d.parent_path())
        break;
    }
    if (!p.found)
      return p;
    const std::string file = (p.root / PROJECT_FILE).string();
    const auto text = read(file);
    if (!text)
    {
      why = "cannot read " + file;
      return std::nullopt;
    }
    const auto settings = cli::read_toml(*text, why);
    if (!settings)
    {
      why = file + ":" + why;
      return std::nullopt;
    }
    const std::map<std::string, std::string *> texts = {
        {"build.directory", &p.build}, {"validate.profile", &p.profile}, {"validate.compliance", &p.compliance}};
    const std::map<std::string, Args *> lists = {{"build.cmake", &p.cmake},
                                                 {"validate.paths", &p.paths},
                                                 {"libraries.believe", &p.believe},
                                                 {"libraries.exclude", &p.exclude},
                                                 {"sanitize.cmake", &p.sanitize_cmake},
                                                 {"sanitize.ctest", &p.sanitize_ctest}};
    for (const cli::Setting &s : *settings)
    {
      const std::string name = s.table + "." + s.key;
      const auto as_text = texts.find(name);
      const auto as_list = lists.find(name);
      if (as_text == texts.end() && as_list == lists.end())
      {
        // A typing mistake would turn off what it was meant to turn on.
        std::string all;
        for (const auto &[n, _] : texts)
          all += (all.empty() ? "" : ", ") + n;
        for (const auto &[n, _] : lists)
          all += ", " + n;
        why = file + ":" + std::to_string(s.line) + ": there is no setting '" + (s.table.empty() ? s.key : name) +
              "'. There are " + all;
        return std::nullopt;
      }
      if (s.is_list != (as_list != lists.end()))
      {
        why = file + ":" + std::to_string(s.line) + ": '" + s.key + "' has to be " +
              (s.is_list ? "one text" : "a list of texts, in [ ]");
        return std::nullopt;
      }
      if (s.is_list)
        *as_list->second = s.values;
      else
        *as_text->second = s.values[0];
    }
    if (!p.build.empty() && !p.cmake.empty())
    {
      why =
          file + ": 'cmake' in [build] is for the build directory that auxid makes, and 'directory' names another one";
      return std::nullopt;
    }
    return p;
  }

  // ---- The build directory

  // Makes sure that there is one that the validator can read. Its own is configured with the compiler that the
  // validator was built with, and with the lifetimes in the modules. Everything is built, because modules and generated
  // files have to be up to date.
  auto prepare(Project &p) -> bool
  {
    if (!p.build.empty())
    {
      std::string why;
      if (!av::compiled_files(p.build, why).empty())
        return true;
      fail(why);
      return false;
    }
    if (!fs::exists("CMakeLists.txt"))
    {
      fail("there is no CMakeLists.txt in " + p.root.string() + ". With another build system, make a build directory " +
           "with a compile_commands.json, and name it as 'directory' in [build] in " + PROJECT_FILE);
      return false;
    }
    p.build = "out/auxid";
    const std::string dir = fs::absolute(p.build).generic_string();
    const std::string log = dir + "/auxid.log";
    Args args = {"-S",
                 ".",
                 "-B",
                 p.build,
                 "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON",
                 "-DCMAKE_PROJECT_TOP_LEVEL_INCLUDES=" + dir + "/auxid.cmake"};
    const auto given = [&](StringRef text) {
      return std::any_of(p.cmake.begin(), p.cmake.end(),
                         [&](const std::string &a) { return StringRef(a).contains(text); });
    };
    if (!given("CMAKE_CXX_COMPILER") && !given("--preset") && !given("TOOLCHAIN"))
    {
      args.push_back("-DCMAKE_CXX_COMPILER=" + av::clang());
      const std::string cxx = av::clang();
      if (const size_t at = cxx.rfind("clang++"); at != std::string::npos && !given("CMAKE_C_COMPILER"))
        args.push_back("-DCMAKE_C_COMPILER=" + cxx.substr(0, at) + "clang" + cxx.substr(at + 7));
    }
    if (!given("-G") && !given("--preset"))
      args.insert(args.end(), {"-G", "Ninja"});
    if (!given("CMAKE_BUILD_TYPE") && !given("--preset"))
      args.push_back("-DCMAKE_BUILD_TYPE=Release");
    args.insert(args.end(), p.cmake.begin(), p.cmake.end());

    std::string wanted;
    for (const std::string &a : args)
      wanted += a + "\n";
    const bool known = read(dir + "/auxid.txt") == wanted && fs::exists(dir + "/compile_commands.json");
    if (!known)
    {
      errs() << "configuring " << p.build << "\n";
      if (!write(dir + "/auxid.cmake", "# Written by auxid. Keeps the lifetimes in compiled modules.\n"
                                       "add_compile_definitions(__auxid_validator__)\n"
                                       "set(AUXID_VALIDATING ON)\n"))
      {
        fail("cannot write to " + dir);
        return false;
      }
      args.push_back("--fresh");
      if (const int code = run("cmake", args, log); code != 0)
      {
        if (code == 127)
          fail("CMake was not found");
        else
        {
          print_end(log);
          fail("the project could not be configured. Settings for CMake go to 'cmake' in [build] in " +
               Twine(PROJECT_FILE));
        }
        return false;
      }
      if (!write(dir + "/auxid.txt", wanted))
        return false;
    }
    errs() << "building " << p.build << "\n";
    if (run("cmake", {"--build", p.build}, log) != 0)
    {
      print_end(log);
      fail("the project does not build, so it cannot be checked");
      return false;
    }
    return true;
  }

  // ---- Commands that check

  auto is_below(StringRef file, const std::string &folder) -> bool
  {
    const std::string f = shorten(folder);
    return file == f || file.starts_with(f + "/") || f == shorten(".");
  }

  // Runs the validator on what was asked for, or else on every file of the project.
  auto validate(const std::string &validator, const char *command, Project &p, const Args &given, const fs::path &from)
      -> int
  {
    Args options;
    Args files;
    bool agent = false;
    for (const std::string &a : given)
    {
      agent = agent || a == "--agent";
      if (a == "--")
        return fail("compiler flags come from the build directory. Use auxid-validator itself to pass your own");
      if (a == "-p" || StringRef(a).starts_with("-p="))
        return fail(Twine("the build directory is 'directory' in [build] in ") + PROJECT_FILE);
      if (StringRef(a).starts_with("-"))
        options.push_back(a);
      else
        files.push_back((fs::path(a).is_absolute() ? fs::path(a) : from / a).string());
    }
    for (const std::string &f : files)
      if (!fs::exists(f))
        return fail(f + " does not exist");
    if (!prepare(p))
    {
      if (agent)
        outs() << "validator: INCOMPLETE, nothing was checked, because the project does not build\n";
      return 2;
    }
    std::string why;
    const std::set<std::string> all = av::compiled_files(p.build, why);
    const Args &wanted = files.empty() ? p.paths : files;
    std::map<std::string, std::string> chosen;
    std::set<std::string> used;
    for (const std::string &f : all)
    {
      const std::string name = shorten(f);
      if (StringRef(name).ends_with(".c") || StringRef(name).starts_with("/") || is_below(name, p.build) ||
          av::is_in(name, p.exclude) || av::is_in(name, p.believe))
        continue;
      bool in = wanted.empty();
      for (const std::string &w : wanted)
        if (is_below(name, w))
        {
          in = true;
          used.insert(w);
        }
      if (in)
        chosen.emplace(name, f);
    }
    for (const std::string &f : files)
      if (!used.count(f))
        return fail(shorten(f) +
                    " is not compiled by this project, or it is excluded. A header is checked together with " +
                    "the files that include it");
    if (chosen.empty())
      return fail("the project has no C++ files to check");

    Args args = {command, "-p=" + p.build};
    const auto pass = [&](const std::string &name, const std::string &value) {
      const std::string option = "--" + name + "=";
      if (!value.empty() && std::none_of(options.begin(), options.end(),
                                         [&](const std::string &o) { return StringRef(o).starts_with(option); }))
        args.push_back(option + value);
    };
    pass("profile", p.profile);
    pass("compliance", p.compliance);
    for (const std::string &e : p.exclude)
      args.push_back("--exclude=" + e);
    for (const std::string &b : p.believe)
      args.push_back("--believe=" + b);
    if (std::any_of(options.begin(), options.end(), [](const std::string &o) {
          return StringRef(o).starts_with("--sanitize") || StringRef(o).starts_with("--failures") ||
                 StringRef(o).starts_with("--orders");
        }))
    {
      for (const std::string &c : p.sanitize_cmake)
        args.push_back("--sanitize-cmake=" + c);
      for (const std::string &c : p.sanitize_ctest)
        args.push_back("--sanitize-ctest=" + c);
    }
    args.insert(args.end(), options.begin(), options.end());
    for (const auto &[_, f] : chosen)
      args.push_back(f);
    const int code = run(validator, args);
    return code == 127 ? fail(validator + " was not found") : code < 0 ? fail("the validator crashed") : code;
  }

  auto migrate(const std::string &program, Project &p, const Args &given) -> int
  {
    if (given.empty() || StringRef(given[0]).starts_with("-"))
      return fail("usage: auxid migrate report|baseline|check|fix|remove [options] [files or folders]");
    if (!prepare(p))
      return 2;
    Args args = {given[0], "-p=" + p.build};
    for (const std::string &e : p.exclude)
      args.push_back("--exclude=" + e);
    for (const std::string &b : p.believe)
      args.push_back("--believe=" + b);
    args.insert(args.end(), given.begin() + 1, given.end());
    if (std::none_of(given.begin() + 1, given.end(),
                     [](const std::string &a) { return !StringRef(a).starts_with("-"); }))
      args.insert(args.end(), p.paths.begin(), p.paths.end());
    const int code = run(program, args);
    return code == 127 ? fail(program + " was not found") : code < 0 ? fail("auxid-migrate crashed") : code;
  }

  // ---- debug

  // The LLDB that belongs to the Clang that builds the project, or else any other.
  auto find_lldb() -> std::string
  {
    const std::string clang = av::clang();
    const size_t at = clang.rfind("clang++");
    for (const std::string &name : {at == std::string::npos ? "" : clang.substr(0, at) + "lldb" + clang.substr(at + 7),
                                    std::string("lldb"), "lldb-" + std::to_string(LLVM_VERSION_MAJOR)})
      if (const auto found = name.empty() ? std::nullopt : av::find_program(name);
          found && sys::fs::can_execute(*found))
        return *found;
    return "";
  }

  // On macOS without developer mode, LLDB waits without a word for somebody to answer a dialog of the system.
  auto may_debug() -> bool
  {
#if defined(__APPLE__)
    SmallString<128> log;
    if (sys::fs::createTemporaryFile("auxid", "txt", log))
      return true;
    const int code = run("/usr/sbin/DevToolsSecurity", {"-status"}, log.str().str());
    const bool off = code == 0 && StringRef(read(log.str().str()).value_or("")).contains("disabled");
    sys::fs::remove(log);
    return !off;
#else
    return true;
#endif
  }

  constexpr const char *NO_DEBUGGING = "macOS only lets a debugger run programs in developer mode, which is off. "
                                       "To turn it on: sudo DevToolsSecurity -enable";

  auto debug_usage() -> int
  {
    errs() << "usage: auxid debug why [--seconds=N] <program> [arguments]\n"
              "       auxid debug hang [--seconds=N] <program> [arguments]\n"
              "       auxid debug who [--seconds=N] <value> <file>:<line> <program> [arguments]\n"
              "\n"
              "  why    where and with what values it crashes\n"
              "  hang   what every thread waits for, if it is still running after N seconds\n"
              "  who    which code changes a value, from the first time that the program gets to that line\n"
              "\n"
              "N is 10 if it is not given. The program has to be built with -g.\n";
    return 2;
  }

  // Runs a program once in LLDB, and prints the answer to one question.
  auto debug(Args given) -> int
  {
    if (given.empty() || (given[0] != "why" && given[0] != "hang" && given[0] != "who"))
      return debug_usage();
    const std::string ask = given[0];
    given.erase(given.begin());
    unsigned seconds = 10;
    while (!given.empty() && StringRef(given[0]).starts_with("-"))
    {
      StringRef option = given[0];
      if (!option.consume_front("--seconds=") || option.getAsInteger(10, seconds) || seconds == 0 || seconds > 86400)
        return debug_usage();
      given.erase(given.begin());
    }
#if defined(__APPLE__)
    // On the Macs where this was tried, LLDB saw only some of the changes. No answer is better than a wrong one.
    if (ask == "who")
      return fail("'debug who' does not work on macOS yet, because LLDB misses changes there. It works on Linux");
#endif
    const size_t before = ask == "who" ? 2 : 0;
    if (given.size() <= before || (before && !Regex(".:[0-9]+$").match(given[1])))
      return debug_usage();
    const std::string program = fs::absolute(given[before]).string();
    if (!fs::is_regular_file(program) || !sys::fs::can_execute(program))
      return fail(program + " is not a program");
    const std::string lldb = find_lldb();
    if (lldb.empty())
      return fail("LLDB was not found. It comes with LLVM and with Xcode");
    if (!may_debug())
      return fail(NO_DEBUGGING);
    std::string why;
    const auto project = read_project(why);
    if (!project)
      return fail(why);

    SmallString<128> dir;
    if (sys::fs::createUniqueDirectory("auxid-debug", dir))
      return fail("cannot create a temporary directory");
    const fs::path temp = dir.str().str();
    json::Array args;
    for (size_t i = before + 1; i < given.size(); ++i)
      args.push_back(given[i]);
    json::Object question{{"ask", ask},
                          {"program", program},
                          {"args", std::move(args)},
                          {"seconds", seconds},
                          {"root", project->root.string()},
                          {"output", (temp / "output.txt").string()},
                          {"answer", (temp / "answer.txt").string()}};
    if (before)
    {
      question["value"] = given[0];
      question["at"] = given[1];
    }
    std::string text;
    raw_string_ostream(text) << json::Value(std::move(question));
    av::set_env("AUXID_ASK", text);
    write(temp / "output.txt", "");
    const std::string log = (temp / "lldb.txt").string();
    const std::string script = av::debug_script();
    const std::vector<std::string> line = {lldb, "--no-lldbinit", "--batch", "-o",
                                           "command script import '" + script + "'"};
    const std::vector<StringRef> refs(line.begin(), line.end());
    std::string answer;
    std::string problem;
    // LLDB sometimes crashes while it reads types. That says nothing about the program, so it gets a second chance.
    for (int attempt = 0; attempt < 2 && answer.empty(); ++attempt)
    {
      if (attempt != 0)
        errs() << "auxid: LLDB crashed, so the program is run a second time\n";
      // The script ends by itself. The limit is for an LLDB that is stuck.
      problem.clear();
      av::start_log(log);
      const int code = sys::ExecuteAndWait(lldb, refs, std::nullopt, {StringRef(""), StringRef(log), StringRef(log)},
                                           seconds + 60, 0, &problem);
      answer = read((temp / "answer.txt").string()).value_or("");
      if (code != -2 || StringRef(problem).contains("timed out"))
        break;
    }
    const auto [first, rest] = StringRef(answer).split('\n');
    int result = 2;
    if (answer.empty())
    {
      print_end(log);
      fail("LLDB did not answer" + (problem.empty() ? "" : ": " + problem));
    }
    else
    {
      outs() << rest;
      first.getAsInteger(10, result);
    }
    std::error_code failed;
    fs::remove_all(temp, failed);
    return result;
  }

  // ---- doctor

  auto doctor(const char *program) -> int
  {
    SmallString<128> log;
    if (sys::fs::createTemporaryFile("auxid", "txt", log))
      return fail("cannot create a temporary file");
    bool good = true;
    const auto line = [&](bool ok, bool needed, const std::string &name, const std::string &text) {
      outs() << (ok ? "ok       " : needed ? "MISSING  " : "not here ") << name << ": " << text << "\n";
      good = good && (ok || !needed);
    };
    // The first number that a program prints is its version.
    const auto version = [&](const std::string &name, const Args &args) -> std::string {
      if (run(name, args, log.str().str()) != 0)
        return "";
      static const Regex number("[0-9]+\\.[0-9]+(\\.[0-9]+)?");
      SmallVector<StringRef> m;
      const std::string text = read(log.str().str()).value_or("");
      return number.match(text, &m) ? m[0].str() : "?";
    };
    for (const char *name : {"auxid-validator", "auxid-migrate"})
    {
      const std::string path = tool(program, name);
      line(sys::fs::can_execute(path), true, name, path);
    }
    const std::string clang = version(av::clang(), {"--version"});
    line(!clang.empty(), true, "Clang",
         (clang.empty() ? "" : clang + ", ") + av::clang() +
             (clang.empty() || clang == CLANG_VERSION_STRING ? ""
                                                             : ". The validator has " CLANG_VERSION_STRING
                                                               " inside, so it compiles modules again"));
    const std::string cmake = version("cmake", {"--version"});
    int major = 0;
    int minor = 0;
    StringRef(cmake).split('.').first.getAsInteger(10, major);
    StringRef(cmake).split('.').second.split('.').first.getAsInteger(10, minor);
    line(std::pair(major, minor) >= std::pair(3, 28), true, "CMake",
         cmake.empty()
             ? "install 3.28 or newer"
             : cmake + (std::pair(major, minor) >= std::pair(3, 28) ? "" : " is too old. Install 3.28 or newer"));
    const std::string ninja = version("ninja", {"--version"});
    line(!ninja.empty(), true, "Ninja", ninja.empty() ? "CMake needs it for modules" : ninja);
    const std::string git = version("git", {"--version"});
    line(!git.empty(), false, "git", git.empty() ? "only for 'auxid new' and --since" : git);
    const std::string lean = version("lean", {"--version"});
    line(!lean.empty(), false, "Lean", lean.empty() ? "only for proofs. See https://lean-lang.org" : lean);
    const std::string lldb = find_lldb();
    line(!lldb.empty() && may_debug(), false, "LLDB",
         lldb.empty()  ? "only for 'auxid debug'"
         : may_debug() ? lldb
                       : NO_DEBUGGING);
    sys::fs::remove(log);

    std::string why;
    const auto p = read_project(why);
    if (!p)
      line(false, true, "Project", why);
    else if (p->found)
      line(true, true, "Project", (p->root / PROJECT_FILE).string());
    else
      line(false, false, "Project",
           "no " + std::string(PROJECT_FILE) + " here or above, so every setting has its default");
    return good ? 0 : 1;
  }

  // ---- new

  struct Type
  {
    const char *name;
    const char *what;
    std::vector<const char *> folders; // Later ones replace files of earlier ones.
    const char *library;
  };

  auto types() -> const std::vector<Type> &
  {
    static const std::vector<Type> all = {
        {"executable", "a program", {"common", "executable"}, ""},
        {"static_lib", "a static library", {"common", "library"}, "STATIC"},
        {"shared_lib", "a shared library", {"common", "library"}, "SHARED"},
        {"wasm_lib", "a library for WebAssembly", {"common", "library", "wasm"}, "STATIC"},
        {"legacy_executable", "a program without a module of its own", {"common", "legacy_executable"}, ""},
        {"legacy_static_lib", "a static library with headers", {"common", "legacy_library"}, "STATIC"},
        {"legacy_shared_lib", "a shared library with headers", {"common", "legacy_library"}, "SHARED"},
        {"legacy_wasm_lib",
         "a library with headers for WebAssembly",
         {"common", "legacy_library", "legacy_wasm"},
         "STATIC"},
    };
    return all;
  }

  auto new_usage() -> int
  {
    errs() << "usage: auxid new <type> <name> [--no-git] [--auxid=<url or path>[#<tag or commit>]]\n\n";
    for (const Type &t : types())
      errs() << "  " << left_justify(t.name, 19) << t.what << "\n";
    return 2;
  }

  auto make_project(const Args &given) -> int
  {
    // The Auxid that these tools were built and tested with, and not the newest.
    std::string source = "https://github.com/auxid-org/libauxid";
    std::string at = AUXID_LIBRARY_REF;
    bool git = true;
    Args names;
    for (const std::string &a : given)
      if (a == "--no-git")
        git = false;
      else if (StringRef(a).starts_with("--auxid="))
      {
        source = a.substr(8);
        at.clear();
        if (const size_t sharp = source.rfind('#'); sharp != std::string::npos && !fs::exists(source))
        {
          at = source.substr(sharp + 1);
          source.resize(sharp);
        }
      }
      else if (StringRef(a).starts_with("-"))
        return new_usage();
      else
        names.push_back(a);
    if (names.size() != 2)
      return new_usage();
    const auto type = std::find_if(types().begin(), types().end(), [&](const Type &t) { return names[0] == t.name; });
    if (type == types().end())
      return new_usage();
    const std::string &name = names[1];
    // It becomes a namespace, a module and a CMake target.
    static const std::set<std::string> taken = {
        "au",     "std",    "auxid",  "libauxid", "test",      "auto",   "bool",    "case",   "char",    "class",
        "const",  "do",     "double", "else",     "enum",      "export", "float",   "for",    "if",      "import",
        "int",    "long",   "main",   "module",   "namespace", "new",    "private", "public", "short",   "static",
        "struct", "switch", "this",   "union",    "void",      "while",  "all",     "clean",  "install", "TestSuite"};
    if (!Regex("^[A-Za-z][A-Za-z0-9_]*$").match(name) || StringRef(name).contains("__") || taken.count(name))
      return fail("'" + name + "' cannot be the name of a namespace, a module and a target. Use letters, digits and _");
    const fs::path root = fs::absolute(name);
    std::error_code failed;
    if (fs::exists(root) && !fs::is_empty(root, failed))
      return fail(root.string() + " exists, and is not empty");

    std::string prefix = StringRef(name).lower();
    std::string exported = "create";
    SmallVector<StringRef> words;
    StringRef(name).split(words, '_', -1, false);
    for (const StringRef w : words)
      exported += w.take_front(1).upper() + w.drop_front(1).str();
    exported += "Module";
    const std::vector<std::pair<std::string, std::string>> replace = {
        {"@NAME@", name}, {"@LIB@", type->library}, {"@PREFIX@", prefix}, {"@EXPORT@", exported}};
    const auto fill = [&](std::string text) {
      for (const auto &[from, to] : replace)
        for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size()))
          text.replace(at, from.size(), to);
      return text;
    };
    for (const char *folder : type->folders)
    {
      const fs::path base = fs::path(av::templates_dir()) / folder;
      if (!fs::exists(base))
        return fail(base.string() + " is missing. Install auxid again");
      for (const auto &e : fs::recursive_directory_iterator(base))
      {
        if (!e.is_regular_file())
          continue;
        // A name like .gitignore would already work where the templates are.
        fs::path to = root;
        for (const fs::path &part : e.path().lexically_relative(base))
          to /= StringRef(part.string()).starts_with("dot.") ? part.string().substr(3) : fill(part.string());
        const auto text = read(e.path().string());
        if (!text || !write(to, fill(*text)))
          return fail("cannot write " + to.string());
      }
    }
    outs() << "made " << name << ", " << type->what << "\n";
    if (!git)
    {
      outs() << "Auxid itself has to be in " << name << "/libauxid";
      if (!at.empty())
        outs() << ", from " << source << " at " << at;
      outs() << "\n";
      return 0;
    }
    Args add = {"-C", root.string()};
    if (fs::exists(source))
    {
      source = fs::absolute(source).string();
      add.insert(add.end(), {"-c", "protocol.file.allow=always"});
    }
    add.insert(add.end(), {"submodule", "--quiet", "add", source, "libauxid"});
    if (run("git", {"init", "--quiet", root.string()}) != 0 || run("git", add) != 0)
      return fail("the files are there, but git could not add Auxid from " + source + ". In " + name +
                  ", run: git submodule add " + source + " libauxid");
    const std::string library = (root / "libauxid").string();
    if (!at.empty() && (run("git", {"-C", library, "checkout", "--quiet", "--detach", at}) != 0 ||
                        run("git", {"-C", root.string(), "add", "libauxid"}) != 0))
      return fail("the files are there, but " + source + " has no " + at + ". Choose another version in " + name +
                  "/libauxid");
    outs() << "Next: cd " << name << ", and auxid validate\n";
    return 0;
  }

  constexpr const char *USAGE =
      "usage: auxid <command>\n"
      "\n"
      "  new <type> <name>   make a new project\n"
      "  validate [files]    check the project, or some of its files, with the validator\n"
      "  prove [files]       also check the proofs\n"
      "  report [files]      also list trusted code and what needs a proof\n"
      "  explain [rules]     say what rules want\n"
      "  migrate <command>   move a project to Strict: report, baseline, check, fix, remove\n"
      "  debug <question>    ask about one run of a program: why, hang or who\n"
      "  doctor              say what is missing on this computer\n"
      "  version             say which version this is\n"
      "\n"
      "Options of auxid-validator and auxid-migrate, such as --agent, work here too. Settings of the\n"
      "project are in auxid.toml.\n";
} // namespace

auto main(int argc, const char **argv) -> int
{
  const InitLLVM init(argc, argv);
  const std::string command = argc > 1 ? argv[1] : "";
  const Args given(argv + std::min(argc, 2), argv + argc);
  if (command == "--version" || command == "version")
  {
    outs() << "auxid " AUXID_VERSION ", with Clang " CLANG_VERSION_STRING " and libauxid " AUXID_LIBRARY_VERSION
              " (" AUXID_LIBRARY_REF ")\n";
    return 0;
  }
  if (command == "new")
    return make_project(given);
  if (command == "doctor")
    return doctor(argv[0]);
  if (command == "debug")
    return debug(given);
  const std::string validator = tool(argv[0], "auxid-validator");
  if (command == "explain")
  {
    Args args = {"explain"};
    args.insert(args.end(), given.begin(), given.end());
    const int code = run(validator, args);
    return code == 127 ? fail(validator + " was not found") : code;
  }
  const char *passed = StringSwitch<const char *>(command)
                           .Case("validate", "check")
                           .Case("prove", "prove")
                           .Case("report", "report")
                           .Default(nullptr);
  if (!passed && command != "migrate")
  {
    const bool help = command == "help" || command == "--help" || command == "-h";
    (help ? outs() : errs()) << USAGE;
    return help ? 0 : 2;
  }

  std::string why;
  std::optional<Project> project = read_project(why);
  if (!project)
    return fail(why);
  const std::string migrator = tool(argv[0], "auxid-migrate");
  const fs::path from = fs::current_path();
  std::error_code failed;
  fs::current_path(project->root, failed);
  if (failed)
    return fail("cannot enter " + project->root.string());
  return passed ? validate(validator, passed, *project, given, from) : migrate(migrator, *project, given);
}
