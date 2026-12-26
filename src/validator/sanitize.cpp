// auxid-validator: builds the code again with sanitizers, in a directory of its own, and runs it.
//
// The other checks read the code. This one watches it run, so it also covers trusted code, but only finds what
// actually happens during that run.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#include "sanitize.hpp"
#include "places.hpp"
#include "system.hpp"

#include <llvm/ADT/ScopeExit.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/Path.h>
#include <llvm/Support/Program.h>
#include <llvm/Support/Regex.h>
#include <llvm/Support/VirtualFileSystem.h>
#include <llvm/Support/raw_ostream.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <thread>

using namespace llvm;
namespace fs = std::filesystem;

namespace av
{
  namespace
  {
    auto read(const std::string &path) -> std::string
    {
      auto file = MemoryBuffer::getFile(path);
      return file ? to_utf8((*file)->getBuffer()) : std::string();
    }

    auto tail(const std::string &text, size_t lines) -> std::string
    {
      size_t at = text.size();
      for (size_t i = 0; i <= lines && at != std::string::npos && at != 0; ++i)
        at = text.rfind('\n', at - 1);
      return at == std::string::npos || at == 0 ? text : text.substr(at + 1);
    }

    // Runs a program with everything it prints going to a file.
    auto run(const std::string &program, std::vector<std::string> args, const std::string &log, unsigned seconds = 0)
        -> int
    {
      const auto found = find_program(program);
      if (!found)
      {
        errs() << "'" << program << "' was not found\n";
        return 127;
      }
      args.insert(args.begin(), program);
      const std::vector<StringRef> refs(args.begin(), args.end());
      std::string why;
      av::start_log(log);
      const int code = run_limited(*found, refs, {StringRef(), StringRef(log), StringRef(log)}, seconds, &why);
      if (code < 0)
      {
        std::error_code ec;
        raw_fd_ostream(log, ec, sys::fs::OF_Append) << "\n" << why << "\n";
      }
      return code;
    }

    // Adds to an option variable that the sanitizers read, keeping what the user set there. The last one wins.
    auto set_options(const char *name, const std::string &options) -> void
    {
      static std::map<std::string, std::string> before;
      const char *now = std::getenv(name);
      const auto user = before.emplace(name, now ? now : "").first->second;
      set_env(name, options + (user.empty() ? "" : ":" + user));
    }

    struct Cached
    {
      std::string name;
      std::string type;
      std::string value;
    };

    auto read_cache(const std::string &path) -> std::vector<Cached>
    {
      std::vector<Cached> all;
      const std::string text = read(path);
      SmallVector<StringRef> lines;
      StringRef(text).split(lines, '\n');
      for (StringRef line : lines)
      {
        line.consume_back("\r");
        if (line.starts_with("#") || line.starts_with("//"))
          continue;
        const auto [key, value] = line.split('=');
        const auto [name, type] = key.rsplit(':');
        if (!type.empty() && line.contains('='))
          all.push_back({name.trim('"').str(), type.str(), value.str()});
      }
      return all;
    }

    // Turns what the sanitizers wrote into diagnostics.
    class Reader
    {
  public:
      Reader(Results &results, std::string root, bool project, const std::vector<std::string> &files)
          : m_results(results), m_root(std::move(root))
      {
        // Some symbolizers only give the name of a file. These are the files it can be.
        std::error_code ec;
        const auto index = [&](const fs::path &p) { m_files[p.filename().string()].insert(p.string()); };
        if (!project)
          for (const auto &f : files)
            for (const auto &e : fs::directory_iterator(fs::path(f).parent_path(), ec))
              index(e.path());
        else
          for (auto it = fs::recursive_directory_iterator(m_root, ec); !ec && it != fs::recursive_directory_iterator();
               it.increment(ec))
            if (it->is_directory(ec) &&
                (it->path().filename().string().starts_with(".") || fs::exists(it->path() / "CMakeCache.txt", ec)))
              it.disable_recursion_pending();
            else if (it->is_regular_file(ec))
              index(it->path());
      }

      auto count() const -> unsigned
      {
        return m_count;
      }

      // `printed` is what a failed test or the program printed, unlike the files that sanitizers write. A panic only
      // counts there, because a test that passes may have wanted it.
      auto add(const std::string &text, bool printed) -> void
      {
        SmallVector<StringRef> lines;
        StringRef(text).split(lines, '\n');
        static const Regex undefined("([A-Za-z]:[^:]+|[^ ]+):([0-9]+):([0-9]+): runtime error: (.*)$");
        static const Regex starts("(ERROR|WARNING): (Address|Leak|Thread|Memory)Sanitizer:? (.*)$");
        static const Regex frame("#[0-9]+ .* ([A-Za-z]:[^:]+|[^ ():]+):([0-9]+)(:([0-9]+))?( \\(.*)?$");
        static const Regex summary("SUMMARY: (Address|Leak|Thread|Memory)Sanitizer: (.*)$");
        static const Regex panic("([A-Za-z]:[^:]+|[^:]+):([0-9]+): panic: (.*)$");
        SmallVector<StringRef> m;
        for (size_t i = 0; i < lines.size(); ++i)
        {
          const StringRef line = lines[i].rtrim();
          if (panic.match(line, &m))
          {
            const Panic at{m[1].trim().str(), m[2].str(), m[3].str()};
            // The first two lines of this project in the trace are the check itself, and who called its function.
            std::vector<Note> notes;
            unsigned found = 0;
            for (; i + 1 < lines.size() && lines[i + 1].ltrim().starts_with("#"); ++i)
              if (lines[i + 1].contains("au::validator::ensured_")) // What comes next is the function itself.
                found = 0;
              else if (frame.match(lines[i + 1].rtrim(), &m) && ours(m[1]) && ++found == 2)
              {
                unsigned number = 0;
                m[2].getAsInteger(10, number);
                notes.push_back(
                    {locate(m[1]), number,
                     StringRef(at[2]).starts_with("AU_INVARIANT") ? "after this function" : "called from here"});
              }
            auto &known = m_panics[at];
            if (known.empty())
              known = notes;
            if (printed)
              put_panic(at);
            continue;
          }
          if (undefined.match(line, &m))
          {
            put(m[1], m[2], m[3], m[4].str(), {});
            continue;
          }
          if (!starts.match(line, &m))
            continue;
          std::string what = m[3].str();
          // One report goes on until its summary. The first line of this project in it is where it happened, and
          // those of the later stacks, such as where the memory was freed, are the notes.
          std::vector<Note> places;
          std::string heading;
          bool taken = false;
          for (++i; i < lines.size(); ++i)
          {
            const StringRef next = lines[i].rtrim();
            if (summary.match(next, &m))
            {
              // Its first word is the kind of mistake. The rest names a place, which may be inside the library.
              what = m[2].str();
              if (const size_t at = StringRef(what).find_first_of(" /(");
                  at != std::string::npos && at != 0 && m[1] != "Thread" && m[1] != "Leak")
                what.resize(at);
              if (m[1] == "Thread")
                what = StringRef(what).split(" /").first.split(" (").first.str();
              break;
            }
            if (next.ltrim().starts_with("#"))
            {
              if (!taken && frame.match(next, &m) && ours(m[1]))
              {
                unsigned number = 0;
                m[2].getAsInteger(10, number);
                places.push_back({locate(m[1]), number, heading.empty() ? "it happens here" : heading});
                taken = true;
              }
            }
            else if (!next.trim().empty())
            {
              heading = next.trim().rtrim(':').str();
              if (places.empty())
                heading.clear();
              taken = StringRef(heading).starts_with("As if synchronized via sleep"); // Often the pauses of --orders.
            }
          }
          for (Note &n : places) // Addresses change from run to run.
            n.text = Regex("0x[0-9a-f]+").sub("an address", n.text);
          if (places.empty())
            put("", "0", "0", what, {});
          else
            put(places[0].file, std::to_string(places[0].line), "1", what, {places.begin() + 1, places.end()});
        }
      }

      // Reports the checks of the validator that failed, apart from those that failed before too. For runs in which
      // something fails on purpose: a panic is a good answer to that, but a broken promise is not.
      auto put_new_checks(const Reader &before) -> void
      {
        for (const auto &[at, notes] : m_panics)
          if (StringRef(at[2]).starts_with("AU_") && !before.m_panics.count(at))
            put_panic(at);
      }

      // How many checks failed without being reported, because no failed test printed them.
      auto quiet_panics() const -> size_t
      {
        return m_panics.size() - m_reported.size();
      }

      // For a test that failed, but hides what it prints.
      auto put_panics() -> void
      {
        for (const auto &[at, notes] : m_panics)
          put_panic(at);
      }

      auto put(StringRef file, StringRef line, StringRef column, const std::string &text, std::vector<Note> notes,
               const std::string &rule = "sanitizer", bool error = true) -> void
      {
        unsigned at = 0;
        unsigned col = 0;
        line.getAsInteger(10, at);
        column.getAsInteger(10, col);
        Diagnostic d{
            file.empty() ? "the program" : locate(file), at, col, error, rule, "while running: " + text, notes};
        // The same mistake is often reached by many tests.
        if (m_results.seen.insert(rule + "|" + d.file + "|" + line.str() + "|" + text).second)
        {
          m_results.diagnostics.push_back(std::move(d));
          ++m_count;
        }
      }

  private:
      using Panic = std::array<std::string, 3>; // The file, the line and the text.

      Results &m_results;
      std::string m_root;
      std::map<Panic, std::vector<Note>> m_panics;
      std::set<Panic> m_reported;
      unsigned m_count = 0;

      std::map<std::string, std::set<std::string>> m_files;

      auto put_panic(const Panic &at) -> void
      {
        m_reported.insert(at);
        put(at[0], at[1], "1", at[2], m_panics[at], "runtime");
      }

      auto ours(StringRef file) const -> bool
      {
        const std::string path = sys::path::convert_to_slash(file);
        const StringRef p = path;
        if (p.contains("/c++/v1/") || p.contains("/include/c++/") || p.contains("compiler-rt"))
          return false;
        if (!sys::path::is_absolute(file))
          return m_files.count(file_name(file));
        const std::string root = sys::path::convert_to_slash(m_root);
#if defined(_WIN32)
        return p.starts_with_insensitive(root);
#else
        return p.starts_with(root);
#endif
      }

      auto locate(StringRef file) const -> std::string
      {
        const fs::path path = file.str();
        const auto it = m_files.find(path.filename().string());
        if (!path.is_absolute() && it != m_files.end() && it->second.size() == 1)
          return *it->second.begin();
        return path.lexically_normal().string();
      }
    };

    struct Kind
    {
      std::string name; // For -fsanitize=
      bool thread;
    };

    // Sanitizers that cannot be in one program are run one after the other.
    auto kinds_of(const std::string &wanted) -> std::vector<Kind>
    {
      std::string memory;
      bool thread = false;
      SmallVector<StringRef> parts;
      StringRef(wanted).split(parts, ',', -1, false);
      for (const StringRef p : parts)
        if (p == "thread")
          thread = true;
        else if (p == "address" || p == "undefined")
          memory += (memory.empty() ? "" : ",") + p.str();
        else
        {
          errs() << "--sanitize does not know '" << p << "'. It knows address, undefined, thread and off\n";
          return {};
        }
#if defined(_WIN32)
      if (thread)
      {
        errs() << "--sanitize=thread does not work on Windows, because Clang has no ThreadSanitizer there\n";
        return {};
      }
#endif
      std::vector<Kind> all;
      if (!memory.empty())
        all.push_back({memory, false});
      if (thread)
        all.push_back({"thread", true});
      return all;
    }

    auto flags_of(const Kind &k, bool orders) -> std::vector<std::string>
    {
      std::string names = k.name;
      if (StringRef(names).contains("undefined"))
        names += ",float-cast-overflow"; // Undefined behavior too, but not part of the group.
      // The project may ask for some checks to stop without a word. Here they have to say what they found.
      std::vector<std::string> flags = {"-fsanitize=" + names,
                                        "-fno-sanitize-trap=all",
                                        "-fno-sanitize-recover=all",
                                        "-fno-omit-frame-pointer",
                                        "-DRIGID_RUNTIME_VALIDATION=1", // AU_REQUIRES and AU_ASSERT are checked too.
                                        "-g"};
      if (orders && k.thread)
        flags.push_back("-fsanitize-coverage=edge,trace-pc,trace-stores"); // Where PAUSES gets called.
      return flags;
    }

    // On Windows, AddressSanitizer is a library next to Clang that programs only find through PATH. Visual Studio has
    // another one, which does not fit. -print-runtime-dir can name a directory without it, so ask for the file.
    auto find_runtime(const std::string &compiler, const std::string &scratch) -> void
    {
#if defined(_WIN32)
      static const std::string before = std::getenv("PATH") ? std::getenv("PATH") : "";
      if (run(compiler, {"-print-file-name=clang_rt.asan_dynamic-x86_64.dll"}, scratch) != 0)
        return;
      const fs::path directory = fs::path(StringRef(read(scratch)).trim().str()).parent_path();
      if (!directory.empty()) // Clang gives back only the name if it has no such file.
        set_env("PATH", directory.string() + ";" + before);
#else
      static_cast<void>(compiler);
      static_cast<void>(scratch);
#endif
    }

    auto quote(const std::string &s) -> std::string
    {
      return "[==[" + s + "]==]";
    }

    // Configures the project again as it was configured before, with the sanitizers added.
    auto build_project(const Kind &kind, const SanitizeOptions &o, const std::string &dir, const std::string &log,
                       const std::string &overlay, const std::string &object, std::string &source) -> bool
    {
      const std::string old = fs::absolute(o.build_dir).lexically_normal().string();
      std::string flags;
      for (const auto &f : flags_of(kind, o.orders != 0))
        flags += (flags.empty() ? "" : " ") + f;
      const std::string checked = overlay.empty() ? "" : " -w -ivfsoverlay \"" + overlay + "\"";
      std::string script;
      std::string generator = "Ninja";
      static const std::set<std::string> compile = {"CMAKE_C_FLAGS", "CMAKE_CXX_FLAGS"};
      static const std::set<std::string> link = {"CMAKE_EXE_LINKER_FLAGS", "CMAKE_SHARED_LINKER_FLAGS",
                                                 "CMAKE_MODULE_LINKER_FLAGS"};
      std::set<std::string> done;
      const auto set = [&](const std::string &name, const std::string &type, const std::string &value) {
        script += "set(" + name + " " + quote(value) + " CACHE " + type + " \"\" FORCE)\n";
      };
      const std::vector<Cached> cache = read_cache(old + "/CMakeCache.txt");
#if defined(_WIN32)
      set("CMAKE_MSVC_RUNTIME_LIBRARY", "STRING", "MultiThreadedDLL"); // The sanitizers do not support the debug one.
#endif
      // C and C++ code can only be sanitized together by one toolchain, so use the C compiler next to the C++ one.
      std::string c_compiler;
      for (const Cached &c : cache)
        if (c.name == "CMAKE_CXX_COMPILER")
        {
          find_runtime(c.value, dir + "/runtime.txt");
          c_compiler = c.value;
          for (const auto &[cxx, plain] : {std::pair{"clang++", "clang"}, std::pair{"g++", "gcc"}})
            if (const size_t at = c_compiler.rfind(cxx); at != std::string::npos)
            {
              c_compiler.replace(at, StringRef(cxx).size(), plain);
              break;
            }
          if (c_compiler == c.value || !fs::exists(c_compiler))
            c_compiler.clear();
        }
      for (const Cached &c : cache)
      {
        if (c.name == "CMAKE_HOME_DIRECTORY")
          source = c.value;
        else if (c.name == "CMAKE_GENERATOR")
          generator = c.value;
        if (c.type == "INTERNAL" || c.type == "STATIC")
          continue;
        std::string value = c.value;
        if (compile.count(c.name) || link.count(c.name))
        {
          // This checks the program, so build what the program is built from.
          if (const size_t at = value.find("-D__auxid_validator__"); at != std::string::npos)
            value.erase(at, StringRef("-D__auxid_validator__").size());
          value += " " + flags;
          if (link.count(c.name) && !object.empty())
            value += " \"" + object + "\"";
          if (compile.count(c.name))
            value += checked;
          done.insert(c.name);
        }
        else if (StringRef(value).contains(old))
          continue; // Something that the first build made for itself.
        if (c.name == "CMAKE_C_COMPILER" && !c_compiler.empty())
          value = c_compiler;
#if !defined(_WIN32)
        // To be fast, this tool takes the directives of the original files and looks for them in the changed copies.
        if (c.name == "CMAKE_CXX_COMPILER_CLANG_SCAN_DEPS" && !overlay.empty() && fs::exists(value))
        {
          const std::string wrapper = dir + "/scan-deps.sh";
          std::error_code ec;
          raw_fd_ostream(wrapper, ec) << "#!/bin/sh\nexec \"" << value << "\" -mode=preprocess \"$@\"\n";
          fs::permissions(wrapper, fs::perms::owner_all, ec);
          if (!ec)
            value = wrapper;
        }
#endif
        set(c.name, c.type == "UNINITIALIZED" ? "STRING" : c.type, value);
      }
      for (const auto &names : {compile, link})
        for (const auto &name : names)
          if (!done.count(name))
            set(name, "STRING", flags + (compile.count(name) ? checked : object.empty() ? "" : " \"" + object + "\""));
      std::error_code ec;
      {
        raw_fd_ostream out(dir + "/sanitize.cmake", ec);
        if (ec)
          return false;
        // Auxid's own allocator takes the place of malloc, and starts before the sanitizers can. So use that of the
        // system.
        out << "set(AUXID_USE_SYSTEM_MALLOC ON CACHE BOOL \"\" FORCE)\n" << script;
      }
      std::vector<std::string> args = {"-S", source,    "-B", dir + "/build",
                                       "-G", generator, "-C", dir + "/sanitize.cmake"};
      args.insert(args.end(), o.cmake_args.begin(), o.cmake_args.end());
      if (run("cmake", args, log) != 0)
      {
        errs() << tail(read(log), 30) << "the project could not be configured with sanitizers\n";
        return false;
      }
      const unsigned jobs = std::clamp(std::thread::hardware_concurrency(), 1U, 8U);
      if (run("cmake", {"--build", dir + "/build", "--parallel", std::to_string(jobs)}, log) != 0)
      {
        errs() << tail(read(log), 40) << "the project could not be built with sanitizers\n";
        return false;
      }
      return true;
    }

    auto compiler_for_files() -> std::string
    {
      const char *own = std::getenv("CXX");
      return own && *own ? own : clang();
    }

    auto build_files(const Kind &kind, const SanitizeOptions &o, const std::string &dir, const std::string &log,
                     const std::string &overlay, const std::string &object) -> bool
    {
      std::vector<std::string> args = o.flags;
      for (const auto &f : flags_of(kind, o.orders != 0))
        args.push_back(f);
      if (!overlay.empty())
        args.insert(args.end(), {"-w", "-ivfsoverlay", overlay});
      args.insert(args.end(), o.files.begin(), o.files.end());
      if (!object.empty())
        args.push_back(object);
      args.insert(args.end(), {"-o", dir + "/program" + EXE});
      const std::string compiler = compiler_for_files();
      find_runtime(compiler, dir + "/runtime.txt");
      if (run(compiler, args, log) == 0)
        return true;
      errs() << tail(read(log), 30) << "these files could not be built into one program with sanitizers\n";
      return false;
    }
  } // namespace

  namespace
  {
    // A new directory that the sanitizers can work in, or nothing.
    auto make_scratch() -> std::string
    {
      SmallString<128> temporary;
      sys::path::system_temp_directory(true, temporary);
      std::vector<std::string> parents = {temporary.str().str()};
      if (const char *shared = std::getenv("ProgramData")) // For users whose own directory is not plain.
        parents.push_back(shared);
      for (const std::string &parent : parents)
      {
        SmallString<128> made;
        if (is_plain_path(parent) && !sys::fs::createUniqueDirectory(parent + "/auxid-sanitize", made))
          return made.str().str();
      }
      return "";
    }
  } // namespace

  namespace
  {
    // Copies of the files with AU_ENSURES or AU_INVARIANT in which it is checked, and a list that makes Clang read them
    // instead of the originals. Returns the path of the list, or nothing if there is nothing to check.
    auto check_promises(Results &results, const std::string &dir) -> std::string
    {
      std::error_code ec;
      vfs::YAMLVFSWriter list;
      list.setUseExternalNames(false); // Reports name the originals.
      unsigned count = 0;
      for (const auto &[path, file] : results.promised)
      {
        std::map<unsigned, Edit> edits;
        for (const auto &[at, f] : file.functions)
          if (f.problem.empty())
            edits.insert(f.edits.begin(), f.edits.end());
          else
            results.diagnostics.push_back(
                {path, f.line, 1, false, "runtime", "this AU_ENSURES is not checked while running: " + f.problem, {}});
        for (const auto &[at, f] : file.members)
          if (f.problem.empty())
            edits.insert(f.edits.begin(), f.edits.end());
          else
            results.diagnostics.push_back({path,
                                           f.line,
                                           1,
                                           false,
                                           "runtime",
                                           "AU_INVARIANT is not checked after this function: " + f.problem,
                                           {}});
        for (const auto &[at, e] : file.calls)
          if (const auto [it, added] = edits.try_emplace(at, e); !added)
            it->second.text = e.text == ")" ? e.text + it->second.text : it->second.text + e.text;
        const auto original = MemoryBuffer::getFile(path);
        if (edits.empty() || !original)
          continue;
        std::string text = (*original)->getBuffer().str();
        for (auto e = edits.rbegin(); e != edits.rend(); ++e)
          if (e->first + e->second.length <= text.size())
            text.replace(e->first, e->second.length, e->second.text);
        fs::create_directories(dir, ec);
        const std::string copy = dir + "/" + std::to_string(count++) + "-" + file_name(path);
        raw_fd_ostream(copy, ec) << text;
        if (ec)
          return "";
        list.addFileMapping(path, copy);
        if (!file.real.empty() && file.real != path)
          list.addFileMapping(file.real, copy);
      }
      if (count == 0)
        return "";
      const std::string all = dir + "/overlay.yaml";
      raw_fd_ostream out(all, ec);
      if (ec)
        return "";
      list.write(out);
      return all;
    }

    // Decides whether the call at `site` fails now. AUXID_FAIL is "2 site" for the second time that it is reached, and
    // AUXID_SITES is a file that gets the same for every call that is reached.
    constexpr const char *SWITCH = R"code(
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

int au_validator_fails(const char *site, unsigned *hits, const char *error) __asm__("au_validator_fails");

__attribute__((no_sanitize("address", "undefined", "thread"))) int au_validator_fails(const char *site, unsigned *hits, const char *error)
{
  static const char *const chosen = std::getenv("AUXID_FAIL");
  static const char *const sites = std::getenv("AUXID_SITES");
  const int before = errno;
  const unsigned hit = __atomic_add_fetch(hits, 1, __ATOMIC_RELAXED);
  if (sites && *sites && (hit <= 2 || ((hit - 1) & (hit - 2)) == 0))
    if (std::FILE *file = std::fopen(sites, "a"))
    {
      std::fprintf(file, "%u %s\n", hit, site);
      std::fclose(file);
    }
  errno = before;
  if (!chosen || !*chosen)
    return 0;
  char *rest = nullptr;
  if (std::strtoul(chosen, &rest, 10) != hit || std::strcmp(rest + 1, site) != 0)
  {
    errno = before;
    return 0;
  }
  const struct { const char *name; int value; } errors[] = {
      {"ENOMEM", ENOMEM}, {"EMFILE", EMFILE}, {"EIO", EIO}, {"EAGAIN", EAGAIN}, {"ENOSPC", ENOSPC},
      {"EADDRINUSE", EADDRINUSE}, {"ECONNREFUSED", ECONNREFUSED}};
  for (const auto &e : errors)
    if (std::strcmp(e.name, error) == 0)
      errno = e.value;
  return 1;
}
)code";

    // Lets threads pause at branches and before they store something. AUXID_ORDER says how often, how long and where.
    // ThreadSanitizer does not see this code, so it is no synchronization that could hide a race.
    constexpr const char *PAUSES = R"code(
#include <cerrno>
#include <cstdlib>
#include <time.h>

static unsigned g_threads = 0;
static __thread unsigned t_random = 0; // 0 before the first call of a thread.
static __thread unsigned char t_pauses[256]; // At each place, by the hash of it.
static __thread unsigned t_left = 0;   // Microseconds that this thread may still pause.

static void pause_for(unsigned microseconds)
{
  const int before = errno;
  const unsigned cost = microseconds + 50; // A short pause takes longer than asked for.
  t_left -= cost < t_left ? cost : t_left;
  const timespec time = {0, static_cast<long>(microseconds) * 1000};
  nanosleep(&time, nullptr);
  errno = before;
}

static void maybe_pause(void *place)
{
  static const char *const chosen = std::getenv("AUXID_ORDER");
  static const unsigned order = chosen ? static_cast<unsigned>(std::atoi(chosen)) : 0;
  if (order == 0)
    return;
  if (t_random == 0)
  {
    const unsigned id = __atomic_add_fetch(&g_threads, 1, __ATOMIC_RELAXED);
    t_random = (order * 2654435761u ^ id * 2246822519u) | 1;
    t_left = 200000;
    if (id > 1 && (t_random >> 8) % 4 == 0)
      pause_for((t_random >> 10) % 3000); // Threads also start in another order.
  }
  if (t_left == 0 || __atomic_load_n(&g_threads, __ATOMIC_RELAXED) < 2)
    return;
  // Every order has a few places of its own where all threads pause. Programs are loaded at other addresses each time,
  // but always at the start of a page, so what is below that is the same.
  unsigned hash = (static_cast<unsigned>(reinterpret_cast<unsigned long>(place)) & 4095) * 2654435761u ^ order * 40503u;
  hash = (hash ^ hash >> 15) * 2246822519u;
  if ((hash >> 16 & ((2u << order % 4) - 1)) != 0)
    return;
  t_random ^= t_random << 13;
  t_random ^= t_random >> 17;
  t_random ^= t_random << 5;
  // Less and less often at the same place, so that a loop does not use up all of the time. Counting all places together
  // would leave nothing for the program's own code, because the library's code that starts a thread comes first.
  unsigned char &pauses = t_pauses[hash % 256];
  if ((t_random >> 4) % (1 + pauses / 4) != 0)
    return;
  if (pauses < 255)
    ++pauses;
  pause_for((t_random >> 16) % (order % 3 == 0 ? 100 : 2000));
}

extern "C"
{
  void __sanitizer_cov_trace_pc() { maybe_pause(__builtin_return_address(0)); }
  void __sanitizer_cov_store1(unsigned char *) { maybe_pause(__builtin_return_address(0)); }
  void __sanitizer_cov_store2(unsigned short *) { maybe_pause(__builtin_return_address(0)); }
  void __sanitizer_cov_store4(unsigned *) { maybe_pause(__builtin_return_address(0)); }
  void __sanitizer_cov_store8(unsigned long long *) { maybe_pause(__builtin_return_address(0)); }
  void __sanitizer_cov_store16(__int128 *) { maybe_pause(__builtin_return_address(0)); }
}
)code";

    // Without anything from the C++ library, because it is linked into C programs too.
    auto compile_helper(const std::string &compiler, const std::string &dir, bool orders, std::string &object) -> bool
    {
      std::error_code ec;
      fs::create_directories(dir, ec);
      raw_fd_ostream(dir + "/helper.cpp", ec) << SWITCH << (orders ? PAUSES : "");
      object = dir + "/helper.o";
      if (!ec && run(compiler,
                     {"-std=c++20", "-fPIC", "-w", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics", "-c",
                      dir + "/helper.cpp", "-o", object},
                     dir + "/helper.txt") == 0)
        return true;
      errs() << tail(read(dir + "/helper.txt"), 30)
             << "what --failures and --orders link into the program could not be compiled\n";
      return false;
    }

    auto ran_too_long(const std::string &printed) -> bool
    {
      return StringRef(printed).contains("***Timeout") || StringRef(printed).contains("timed out");
    }

    // The names of the tests that failed, from what ctest printed.
    auto failed_tests(const std::string &printed) -> std::string
    {
      std::string failed;
      SmallVector<StringRef> lines;
      SmallVector<StringRef> m;
      StringRef(printed).split(lines, '\n');
      const Regex one("^[ \t]+[0-9]+ - ([^ ]+) \\(");
      const Regex written("^(failed|error) (tests/cases/[^ ]+:[0-9]+):? "); // The second is one that nobody can read.
      for (const StringRef l : lines)
        if (one.match(l, &m) || written.match(l, &m))
          failed += (failed.empty() ? "" : ", ") + m.back().str();
      return failed;
    }

    // Runs the tests again and again, with another call failing each time. Returns what to say about it.
    auto fail_calls(Results &results, const SanitizeOptions &o, bool project, const std::string &source,
                    const std::string &reports, const std::string &sites, const std::string &dir, const Reader &before,
                    const std::function<int(const std::string &)> &run_tests) -> std::string
    {
      // First every call the first time, then the second time, and so on.
      std::set<std::pair<unsigned, std::string>> todo;
      const std::string reached = read(sites);
      SmallVector<StringRef> lines;
      StringRef(reached).split(lines, '\n', -1, false);
      std::set<std::string> calls;
      for (const StringRef line : lines)
      {
        const auto [hit, site] = line.split(' ');
        unsigned n = 0;
        if (hit.getAsInteger(10, n))
          continue;
        todo.emplace(n, site.str());
        calls.insert(site.str());
      }
      unsigned runs = 0;
      unsigned problems = 0;
      std::set<std::string> hangs;
      for (const auto &[hit, site] : todo)
      {
        if (runs == o.failures)
          break;
        if (hangs.count(site))
          continue;
        ++runs;
        std::error_code ec;
        for (const auto &e : fs::directory_iterator(reports, ec))
          fs::remove(e.path(), ec);
        set_env("AUXID_FAIL", std::to_string(hit) + " " + site);
        const std::string log = dir + "/failing.txt";
        run_tests(log);
        set_env("AUXID_FAIL", "");

        const auto [place, name] = StringRef(site).rsplit(':');
        const auto [file, line] = place.rsplit(':');
        unsigned number = 0;
        line.getAsInteger(10, number);
        const size_t found = results.diagnostics.size();
        Reader reader(results, source, project, o.files);
        for (const auto &e : fs::directory_iterator(reports, ec))
          reader.add(read(e.path().string()), false);
        reader.put_new_checks(before);
        if (ran_too_long(read(log)))
        {
          // Only a warning, because a test may wait for a thread that has given up, as it should.
          reader.put(file, line, "1", "the tests do not end if this " + name.str() + " fails", {}, "sanitizer", false);
          hangs.insert(site);
        }
        for (size_t i = found; i < results.diagnostics.size(); ++i)
          results.diagnostics[i].notes.push_back(
              {file.str(), number, "when this " + name.str() + " fails, call " + std::to_string(hit) + " of it"});
        problems += reader.count();
      }
      return "failures: " + std::to_string(calls.size()) + (calls.size() == 1 ? " call" : " calls") +
             " that can fail reached, " + std::to_string(runs) + " of " + std::to_string(todo.size()) +
             " runs with one failing done, " + std::to_string(problems) + " problems";
    }

    // Runs the tests again and again, with threads that pause at other places. Returns what to say about it.
    auto try_orders(Results &results, const SanitizeOptions &o, bool project, const std::string &source,
                    const std::string &reports, const std::string &dir, const Reader &before, bool passed,
                    const std::function<int(const std::string &)> &run_tests) -> std::string
    {
      unsigned problems = 0;
      std::set<std::string> failed;
      for (unsigned order = 1; order <= o.orders; ++order)
      {
        std::error_code ec;
        for (const auto &e : fs::directory_iterator(reports, ec))
          fs::remove(e.path(), ec);
        set_env("AUXID_ORDER", std::to_string(order));
        const std::string log = dir + "/order.txt";
        const int code = run_tests(log);
        set_env("AUXID_ORDER", "");

        const size_t found = results.diagnostics.size();
        Reader reader(results, source, project, o.files);
        for (const auto &e : fs::directory_iterator(reports, ec))
          reader.add(read(e.path().string()), false);
        const std::string printed = read(log);
        const bool silent = fs::is_empty(reports, ec) && !StringRef(printed).contains(": panic: ");
        reader.add(printed, false);
        reader.put_new_checks(before);
        if (ran_too_long(printed))
          reader.put("", "0", "0", "the tests do not end in time in another order of threads", {}, "sanitizer", false);
        else if (const std::string which = project ? failed_tests(printed) : "the program";
                 code != 0 && passed && silent && failed.insert(which).second)
          reader.put("", "0", "0",
                     (project ? "these tests fail" : "the program ends with an error") +
                         std::string(" when threads run in another order, such as AUXID_ORDER=") +
                         std::to_string(order) + (project ? ": " + which : ""),
                     {});
        for (size_t i = found; i < results.diagnostics.size(); ++i)
          if (Diagnostic &d = results.diagnostics[i]; d.line != 0)
            d.notes.push_back(
                {d.file, d.line, "threads had to pause for this. The order was AUXID_ORDER=" + std::to_string(order)});
        problems += reader.count();
      }
      return "orders: the tests ran " + std::to_string(o.orders) + " times more with threads in other orders, " +
             std::to_string(problems) + " new problems";
    }
  } // namespace

  auto sanitize(Results &results, const SanitizeOptions &o) -> SanitizeResult
  {
    const auto kinds = kinds_of(o.kinds);
    if (kinds.empty())
      return {false, ""};
    const bool project = !o.build_dir.empty();
    if (project && !fs::exists(o.build_dir + "/CMakeCache.txt"))
    {
      errs() << o.build_dir << " is not a CMake build directory, so --sanitize cannot build the project again\n";
      return {false, ""};
    }

    if (!o.keep_dir.empty() && !is_plain_path(fs::absolute(o.keep_dir).string()))
    {
      errs() << "on Windows, the sanitizers only find line numbers in a directory whose path is plain ASCII, unlike "
             << o.keep_dir << "\n";
      return {false, ""};
    }
    const std::string scratch = o.keep_dir.empty() ? make_scratch() : "";
    if (o.keep_dir.empty() && scratch.empty())
    {
      errs() << "cannot create a temporary directory\n";
      return {false, ""};
    }
    // Only what was made here is removed.
    const scope_exit clean([&] {
      if (!scratch.empty())
        sys::fs::remove_directories(scratch);
    });

    SanitizeResult out{true, ""};
    const std::string base = o.keep_dir.empty() ? scratch : fs::absolute(o.keep_dir).string();
    std::error_code failed;
    fs::create_directories(base, failed);
    if (failed)
    {
      errs() << "cannot make " << base << ": " << failed.message() << "\n";
      return {false, ""};
    }
    std::string overlay = check_promises(results, base + "/checked");
    std::string unchecked;
    std::string object; // What decides which call fails, and where threads pause.
    if (!overlay.empty() || o.orders != 0)
    {
      std::string compiler = compiler_for_files();
      if (project)
        for (const Cached &c : read_cache(o.build_dir + "/CMakeCache.txt"))
          if (c.name == "CMAKE_CXX_COMPILER")
            compiler = c.value;
      if (run(compiler, {"--version"}, base + "/version.txt") != 0 ||
          !StringRef(read(base + "/version.txt")).contains("clang"))
      {
        if (o.orders != 0)
        {
          errs() << "--orders needs Clang, but this is built with " << compiler << "\n";
          return {false, ""};
        }
        overlay.clear();
        unchecked = "AU_ENSURES and AU_INVARIANT were not checked while running, because that needs Clang";
      }
      else if (o.failures + o.orders != 0 && !compile_helper(compiler, base, o.orders != 0, object))
        return {false, ""};
    }
    for (const Kind &kind : kinds)
    {
      const std::string dir = base + "/" + (kind.thread ? "thread" : "memory");
      const std::string reports = dir + "/reports";
      const std::string log = dir + "/log.txt";
      std::error_code ec;
      fs::create_directories(reports, ec);
      if (ec)
      {
        errs() << "cannot create " << reports << ": " << ec.message() << "\n";
        return {false, ""};
      }
      // From an earlier run in the same directory.
      for (const auto &e : fs::directory_iterator(reports, ec))
        if (e.path().filename().string().starts_with("report."))
          fs::remove(e.path(), ec);

      std::string source = fs::current_path().string();
      if (project && !o.cases.empty()) // CMake answers with the programs that there are.
      {
        fs::create_directories(dir + "/build/.cmake/api/v1/query", ec);
        raw_fd_ostream(dir + "/build/.cmake/api/v1/query/codemodel-v2", ec);
      }
      const auto build = [&] {
        return project ? build_project(kind, o, dir, log, overlay, object, source)
                       : build_files(kind, o, dir, log, overlay, object);
      };
      if (!build())
      {
        if (overlay.empty())
          return {false, ""};
        errs() << "trying again without checking AU_ENSURES and AU_INVARIANT\n";
        overlay.clear();
        unchecked = "AU_ENSURES and AU_INVARIANT were not checked while running, because the program could not be "
                    "built with them";
        if (!build())
          return {false, ""};
      }

      // Reports go to files as well, because a test may hide what it prints.
      std::string common = "log_path=\"" + reports + "/report\"";
#if !defined(__APPLE__) // There, only the system's own symbolizer finds debug information in object files.
      if (const std::string s = fs::path(clang()).parent_path().string() + "/llvm-symbolizer" + EXE; fs::exists(s))
        common += ":external_symbolizer_path=\"" + s + "\"";
#endif
      set_options("ASAN_OPTIONS", common + ":detect_stack_use_after_return=1:strict_string_checks=1");
      set_options("UBSAN_OPTIONS", common + ":print_stacktrace=1");
      set_options("TSAN_OPTIONS", common + ":halt_on_error=0");

      unsigned ran = 1;
      unsigned cases = 0;
      const std::string output = dir + "/tests.txt";
      std::vector<std::string> args = {"--test-dir",
                                       dir + "/build",
                                       "--output-on-failure",
                                       "--no-tests=error",
                                       "--timeout",
                                       std::to_string(o.seconds),
                                       "-C",
                                       "Debug"};
      for (const StringRef a : o.ctest_args)
        if (const auto [name, value] = a.split('='); name.starts_with("--") && name.ends_with("-regex"))
          args.insert(args.end(), {name.str(), value.str()}); // Before version 4, ctest only took these in two parts.
        else
          args.push_back(a.str());
      const auto run_tests = [&](const std::string &log) {
        if (!project)
          return run(dir + "/program" + EXE, {}, log, o.seconds);
        const int code = run("ctest", args, log);
        if (o.cases.empty())
          return code;
        const int second = run(o.cases, {"run-cases", dir + "/build"}, log + ".cases");
        std::error_code ec;
        raw_fd_ostream(log, ec, sys::fs::OF_Append) << read(log + ".cases");
        // Without tests, the cases alone decide.
        return code != 0 && !StringRef(read(log)).contains("No tests were found") ? code : second;
      };
      const std::string sites = dir + "/sites.txt";
      const bool failing = o.failures != 0 && !object.empty() && !overlay.empty() && !kind.thread;
      if (failing)
      {
        fs::remove(sites, ec);
        set_env("AUXID_SITES", sites);
      }
      const int code = run_tests(output);
      set_env("AUXID_SITES", "");
      const std::string printed = read(output);
      Reader reader(results, source, project, o.files);
      for (const auto &e : fs::directory_iterator(reports, ec))
        reader.add(read(e.path().string()), false);
      reader.add(printed, true);
      if (project)
      {
        SmallVector<StringRef> m;
        ran = 0;
        if (Regex("tests passed.* out of ([0-9]+)").match(printed, &m))
          m[1].getAsInteger(10, ran);
        if (Regex("\ncases: ([0-9]+) ran").match(printed, &m))
          m[1].getAsInteger(10, cases);
        if (ran + cases == 0)
          reader.put("", "0", "0", "the project has no tests that ctest can run, so nothing was checked", {});
      }
      if (code != 0 && ran + cases != 0 && reader.count() == 0)
        reader.put_panics();
      // A test that fails for another reason may have stopped before the interesting part.
      if (code != 0 && ran + cases != 0 && reader.count() == 0)
      {
        errs() << tail(printed, 40);
        reader.put(
            "", "0", "0",
            (project ? "these tests fail with " + kind.name + ", although it reports nothing: " + failed_tests(printed)
                     : "the program ended with an error with " + kind.name),
            {});
      }
      out.summary += (out.summary.empty() ? "" : "\n") + std::string("sanitizers (") + kind.name +
                     "): " + (project ? std::to_string(ran) + " tests" : std::string("the program")) +
                     (cases != 0 ? " and " + std::to_string(cases) + " cases" : "") + " ran, " +
                     std::to_string(reader.count()) + " problems";
      if (const size_t quiet = reader.quiet_panics(); quiet != 0)
        out.summary += ", and " + std::to_string(quiet) + " runtime checks failed in tests that passed";
      if (o.orders != 0 && kind.thread)
        out.summary += "\n" + try_orders(results, o, project, source, reports, dir, reader, code == 0, run_tests);
      if (o.failures != 0 && !failing && (!kind.thread || kinds.size() == 1))
        out.summary += std::string("\nfailures: no call was made to fail, because ") +
                       (kind.thread         ? "that is only done with the other sanitizers"
                        : unchecked.empty() ? "the files have none that can"
                                            : "the program could not be built that way");
      if (failing)
        out.summary += "\n" + fail_calls(results, o, project, source, reports, sites, dir, reader, run_tests);
    }
    if (!unchecked.empty())
      out.summary += "\n" + unchecked;
    return out;
  }
} // namespace av
