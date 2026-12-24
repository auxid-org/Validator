// auxid: says where a program spends its time and its memory.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.
#include "profile.hpp"
#include "build.hpp"
#include "paint.hpp"
#include "places.hpp"
#include "system.hpp"

#include <llvm/ADT/StringExtras.h>
#include <llvm/DebugInfo/Symbolize/Symbolize.h>
#include <llvm/Demangle/Demangle.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/Format.h>
#include <llvm/Support/Program.h>
#include <llvm/Support/raw_ostream.h>

#include <algorithm>
#include <csignal>
#include <map>
#include <set>

#if !defined(_WIN32)
#  include <unistd.h>
extern char **environ;
#endif

using namespace llvm;
namespace fs = std::filesystem;
using av::Color, av::paint;

namespace cli
{
  namespace
  {
    struct Module
    {
      uint64_t begin;
      uint64_t end;
      uint64_t moved; // By how much it was not loaded where the file says.
      std::string path;
    };

    struct Stack
    {
      int64_t weight = 0; // Nanoseconds, or bytes in total.
      int64_t count = 0;
      int64_t live = 0;
      int64_t peak = 0;
      std::vector<uint64_t> frames; // The innermost first.
    };

    struct Results
    {
      int64_t wall = 0;
      int64_t used = 0;
      int64_t lost = 0;
      std::vector<Module> modules;
      std::vector<Stack> stacks;
      std::map<uint64_t, std::string> symbols;
      bool complete = false;
    };

    struct Place
    {
      std::string function;
      std::string file; // From the root of the project, or empty if that is not known.
      unsigned line = 0;
      unsigned start = 0; // Of the function.
      bool own = false;   // In the project, and not in one of its libraries.
    };

    constexpr uint64_t NOT_SURE = uint64_t{1} << 63; // See sampler.cpp.

    auto parse(const std::string &text) -> Results
    {
      Results r;
      SmallVector<StringRef> lines;
      StringRef(text).split(lines, '\n', -1, false);
      for (const StringRef l : lines)
      {
        auto [what, rest] = l.split(' ');
        const auto next = [&rest = rest](unsigned base) {
          uint64_t n = 0;
          const auto [first, others] = rest.split(' ');
          first.getAsInteger(base, n);
          rest = others;
          return n;
        };
        if (what == "wall")
          r.wall = static_cast<int64_t>(next(10));
        else if (what == "used")
          r.used = static_cast<int64_t>(next(10));
        else if (what == "lost")
          r.lost = static_cast<int64_t>(next(10));
        else if (what == "module")
        {
          Module m{next(16), next(16), next(16), ""};
          m.path = rest.str();
          r.modules.push_back(std::move(m));
        }
        else if (what == "symbol")
        {
          const uint64_t at = next(16);
          r.symbols[at] = rest.str();
        }
        else if (what == "stack")
        {
          Stack s;
          for (int64_t *n : {&s.weight, &s.count, &s.live, &s.peak})
            *n = static_cast<int64_t>(next(10));
          while (!rest.empty())
            s.frames.push_back(next(16));
          r.stacks.push_back(std::move(s));
        }
        else if (what == "end")
          r.complete = true;
      }
      return r;
    }

    // Without the parts that nobody wrote: modules, as in String@auxid.containers, and versions of the library.
    auto without_marks(StringRef full) -> std::string
    {
      std::string s;
      for (size_t i = 0; i < full.size(); ++i)
      {
        const StringRef rest = full.substr(i);
        if (rest.starts_with("[abi:"))
          i += rest.find(']');
        else if (rest.starts_with("std::__1::") || rest.starts_with("std::__cxx11::"))
        {
          s += "std::";
          i += rest.find("::", 5) + 1;
        }
        else if (full[i] == '@')
          while (i + 1 < full.size() && (isAlnum(full[i + 1]) || full[i + 1] == '.' || full[i + 1] == '_'))
            ++i;
        else
          s += full[i];
      }
      return s;
    }

    // "au::Vec<int>::push_back" out of what the demangler says, which has the arguments, the module and more.
    auto short_name(StringRef marked) -> std::string
    {
      const std::string clean = without_marks(marked);
      const StringRef full = clean;
      std::string s;
      int angles = 0;
      std::string inside;
      for (size_t i = 0; i < full.size(); ++i)
      {
        const char c = full[i];
        // operator<, operator(), operator-> and so on.
        if (full.substr(i).starts_with("operator") && angles == 0)
        {
          size_t end = i + 8;
          if (full.substr(end).starts_with("()"))
            end += 2;
          while (end < full.size() && full[end] != '(' && !isAlnum(full[end]) && full[end] != ' ')
            ++end;
          s += full.slice(i, end);
          i = end - 1;
          continue;
        }
        if (c == '<')
        {
          if (angles++ == 0)
            inside.clear();
        }
        else if (c == '>' && angles > 0 && full[i - 1] != '-')
        {
          // A long list of types says less than the name.
          if (--angles == 0)
          {
            s += inside.size() > 40 ? "<...>" : inside + ">";
            continue;
          }
        }
        if (angles > 0)
        {
          inside += c;
          continue;
        }
        if (c == '(')
        {
          const StringRef rest = full.substr(i);
          if (rest.starts_with("(anonymous namespace)::"))
          {
            i += StringRef("(anonymous namespace)::").size() - 1;
            continue;
          }
          // The arguments. After those of a function around it, more of the name can come: f(int)::{lambda()#1}.
          int depth = 0;
          size_t end = i;
          for (; end < full.size(); ++end)
          {
            depth += full[end] == '(' ? 1 : full[end] == ')' ? -1 : 0;
            if (depth == 0)
              break;
          }
          i = end;
          if (const size_t more = full.find("::", i); more != StringRef::npos && more <= i + 7)
            i = more - 1;
          else
            break;
          continue;
        }
        if (c == '{' || c == '\'') // {lambda(int)#1}, or 'lambda'(int).
        {
          const size_t end = full.find(c == '{' ? '}' : '\'', i + 1);
          s += "lambda";
          i = end == StringRef::npos ? full.size() : end;
          continue;
        }
        s += c;
      }
      // Functions made from templates also have their return type.
      if (StringRef(s).contains("operator"))
        return s;
      size_t begin = 0;
      int depth = 0;
      for (size_t i = 0; i < s.size(); ++i)
      {
        depth += s[i] == '<' ? 1 : s[i] == '>' ? -1 : 0;
        if (s[i] == ' ' && depth == 0)
          begin = i + 1;
      }
      return s.substr(begin);
    }

    class Names
    {
      const Project &m_project;
      const Results &m_results;
      symbolize::LLVMSymbolizer m_symbolizer;
      std::map<uint64_t, std::vector<Place>> m_known;

      auto module_of(uint64_t at) const -> const Module *
      {
        for (const Module &m : m_results.modules)
          if (at >= m.begin && at < m.end)
            return &m;
        return nullptr;
      }

  public:
      Names(const Project &p, const Results &r) : m_project(p), m_results(r)
      {
      }

      // The functions at this address: more than one if they were compiled into each other. The innermost is first.
      auto at(uint64_t address, bool innermost) -> const std::vector<Place> &
      {
        const auto [known, is_new] = m_known.try_emplace(address * 2 + innermost);
        std::vector<Place> &places = known->second;
        if (!is_new)
          return places;
        // For a caller, it is where the call returns to. The call is before that.
        const uint64_t wanted = address - (innermost ? 0 : 1);
        const Module *m = module_of(address);
        std::error_code failed;
        if (m && fs::exists(m->path, failed))
        {
          auto found =
              m_symbolizer.symbolizeInlinedCode(m->path, {wanted - m->moved, object::SectionedAddress::UndefSection});
          if (!found)
            consumeError(found.takeError());
          else
            for (uint32_t i = 0; i < found->getNumberOfFrames(); ++i)
            {
              const DILineInfo &info = found->getFrame(i);
              Place p;
              if (info.FunctionName != DILineInfo::BadString)
                p.function = short_name(demangle(info.FunctionName));
              if (info.FileName != DILineInfo::BadString)
              {
                std::string file = fs::path(info.FileName).lexically_normal().generic_string();
                std::string inside = fs::path(file).lexically_relative(m_project.root).generic_string();
                // What CMake has downloaded is in the build directory.
                p.own = !inside.empty() && !StringRef(inside).starts_with("..") &&
                        !StringRef(inside).starts_with("out/") && !av::is_in(inside, {"_deps/"}) &&
                        !av::is_in(inside, m_project.exclude) && !av::is_in(inside, m_project.believe);
                p.file = inside.empty() || StringRef(inside).starts_with("..") ? file : inside;
                p.line = info.Line;
                p.start = info.StartLine;
              }
              places.push_back(std::move(p));
            }
        }
        if (places.empty())
          places.emplace_back();
        if (const auto s = m_results.symbols.find(address); places[0].function.empty() && s != m_results.symbols.end())
          places[0].function = short_name(demangle(s->second));
        return places;
      }

      // The whole stack, with everything that was compiled into something else.
      auto stack(const Stack &s) -> std::vector<Place>
      {
        std::vector<Place> all;
        for (size_t i = 0; i < s.frames.size(); ++i)
        {
          const uint64_t address = s.frames[i] & ~NOT_SURE;
          const std::vector<Place> &here = at(address, i == 0);
          // On ARM64, the caller of a function without a frame is only known if the register still has it. If not, it
          // is a place in the same function, or the next caller.
          if ((s.frames[i] & NOT_SURE) != 0)
          {
            const std::string name = here.back().function;
            const auto same = [&](uint64_t other, bool first) {
              return name.empty() || at(other & ~NOT_SURE, first).back().function == name;
            };
            if (same(s.frames[0], true) || (i + 1 < s.frames.size() && same(s.frames[i + 1], false)))
              continue;
          }
          all.insert(all.end(), here.begin(), here.end());
        }
        return all;
      }
    };

    auto time_text(int64_t nanoseconds) -> std::string
    {
      std::string s;
      raw_string_ostream(s) << format("%.2f s", static_cast<double>(nanoseconds) / 1e9);
      return s;
    }

    auto size_text(int64_t bytes) -> std::string
    {
      const char *units[] = {"bytes", "KiB", "MiB", "GiB", "TiB"};
      auto n = static_cast<double>(bytes);
      size_t unit = 0;
      for (; n >= 1024 && unit < 4; ++unit)
        n /= 1024;
      std::string s;
      raw_string_ostream(s) << format(unit == 0 ? "%.0f " : "%.1f ", n) << units[unit];
      return s;
    }

    auto percent(int64_t part, int64_t all) -> std::string
    {
      std::string s;
      raw_string_ostream(s) << format("%5.1f%%",
                                      all > 0 ? 100.0 * static_cast<double>(part) / static_cast<double>(all) : 0.0);
      return s;
    }

    struct Cost
    {
      int64_t own = 0; // In it, and in what it calls in libraries.
      int64_t all = 0; // Also in what it calls in the project.
      int64_t count = 0;
      std::string place;
      std::map<std::string, int64_t> calls; // Into libraries.
    };

    auto sorted(const std::map<std::string, Cost> &costs, bool by_all) -> std::vector<std::pair<std::string, Cost>>
    {
      std::vector<std::pair<std::string, Cost>> v(costs.begin(), costs.end());
      stable_sort(v, [&](const auto &a, const auto &b) {
        return by_all ? a.second.all > b.second.all : a.second.own > b.second.own;
      });
      return v;
    }

    // One line of the code.
    auto code_at(const Project &p, const std::string &file, unsigned line) -> std::string
    {
      static std::map<std::string, std::string> known;
      const auto [at, is_new] = known.try_emplace(file);
      if (is_new)
        at->second = read((p.root / file).string()).value_or("");
      StringRef rest = at->second;
      for (unsigned i = 1; i < line && !rest.empty(); ++i)
        rest = rest.split('\n').second;
      const StringRef l = rest.split('\n').first.trim();
      return l.size() > 90 ? l.take_front(87).str() + "..." : l.str();
    }

    // What most of this went to in a library, if that is worth a word.
    auto most_called(const Cost &c) -> std::string
    {
      const auto most = llvm::max_element(c.calls, [](const auto &a, const auto &b) { return a.second < b.second; });
      if (most == c.calls.end() || most->second * 10 < c.own)
        return "";
      const std::string part = StringRef(percent(most->second, c.own)).trim().str();
      return (part == "100.0%" ? "" : part + " of it ") + "in " + most->first;
    }

    auto print(const Project &p, const Results &r, const ProfileOptions &o) -> void
    {
      Names names(p, r);
      std::map<std::string, Cost> functions;
      std::map<std::string, Cost> lines;
      std::map<std::string, Cost> outside;
      int64_t total = r.lost;
      int64_t blocks = 0;
      int64_t peak = 0;
      int64_t left = 0;
      int64_t elsewhere = 0;
      for (const Stack &s : r.stacks)
      {
        // For memory, what counts is what was there when the program used the most.
        const int64_t weight = o.memory ? s.peak : s.weight;
        total += s.weight;
        blocks += s.count;
        peak += s.peak;
        left += s.live;
        const std::vector<Place> stack = names.stack(s);
        const auto own = llvm::find_if(stack, [](const Place &x) { return x.own; });
        if (own == stack.end())
        {
          elsewhere += weight;
          const auto named = llvm::find_if(stack, [](const Place &x) { return !x.function.empty(); });
          Cost &c = outside[named == stack.end() ? "unknown" : named->function];
          c.own += weight;
          c.count += s.count;
          continue;
        }
        const std::string called = own == stack.begin() ? "" : std::prev(own)->function;
        std::set<std::string> seen; // A function that calls itself counts once.
        for (auto x = own; x != stack.end(); ++x)
          if (x->own && seen.insert(x->function + x->file).second)
          {
            Cost &c = functions[x->function + "\n" + x->file];
            c.all += weight;
            if (x == own)
            {
              c.own += weight;
              c.count += s.count;
            }
            if (c.place.empty())
              c.place = x->file + ":" + std::to_string(x->start != 0 ? x->start : x->line);
          }
        Cost &c = lines[own->file + ":" + std::to_string(own->line)];
        c.own += weight;
        c.count += s.count;
        c.place = own->function;
        if (!called.empty())
          c.calls[called] += weight;
      }
      const int64_t whole = o.memory ? peak : total;
      raw_ostream &out = outs();
      const std::string title = o.agent ? "profile: " : paint(Color::Bold, "profile") + ": ";
      if (o.memory)
        out << title << size_text(peak) << " at the peak. " << size_text(total) << " in " << blocks
            << " allocations in total, and " << size_text(left) << " not freed at the end\n";
      else
      {
        out << title << time_text(r.wall) << ", and " << time_text(r.used) << " of processor time";
        if (r.used * 2 < r.wall)
          out << ". It mostly waited, which is not in here";
        out << "\n";
        if (r.used > 100000000 && total * 10 < r.used * 8)
          out << "only " << percent(total, r.used)
              << " of it could be seen, for example because threads ended quickly\n";
      }
      if (whole <= 0)
      {
        out << (o.memory ? "it did not allocate anything\n" : "it ran too short to say where. Give it more to do\n");
        return;
      }

      const auto heading = [&](StringRef text) { out << "\n" << paint(Color::Cyan, text) << "\n"; };
      if (!functions.empty())
        heading(o.memory ? "functions: own memory at the peak, with what they call, how often"
                         : "functions: own time, and with what they call");
      size_t shown = 0;
      for (const bool by_all : {false, true})
        for (const auto &[key, c] : sorted(functions, by_all))
        {
          // First those that cost much themselves, and then a few that only call others.
          const int64_t cost = by_all ? c.all : c.own;
          if (shown >= (by_all ? o.most + 3 : o.most) || cost * 200 < whole)
            break;
          if (by_all && c.own * 200 >= whole)
            continue;
          ++shown;
          out << percent(c.own, whole) << " " << percent(c.all, whole) << "  ";
          if (o.memory)
            out << c.count << "x  ";
          out << paint(Color::Bold, StringRef(key).split('\n').first) << "  " << c.place << "\n";
        }
      if (!lines.empty())
        heading("lines");
      shown = 0;
      for (const auto &[at, c] : sorted(lines, false))
      {
        if (shown++ == o.most || c.own * 200 < whole)
          break;
        const auto [file, line] = StringRef(at).rsplit(':');
        unsigned number = 0;
        line.getAsInteger(10, number);
        out << percent(c.own, whole) << "  ";
        if (o.memory)
          out << c.count << "x  ";
        out << at << "  " << paint(Color::Bold, code_at(p, file.str(), number)) << "\n";
        if (const std::string called = most_called(c); !called.empty())
          out << "          " << paint(Color::Dim, called) << "\n";
      }
      // Many small allocations cost time, also if they never need much memory together.
      if (o.memory)
      {
        std::vector<std::pair<std::string, Cost>> often(lines.begin(), lines.end());
        stable_sort(often, [](const auto &a, const auto &b) { return a.second.count > b.second.count; });
        heading("lines that allocate most often");
        shown = 0;
        for (const auto &[at, c] : often)
        {
          if (shown++ == std::min<size_t>(o.most, 5) || c.count * 50 < blocks)
            break;
          const auto [file, line] = StringRef(at).rsplit(':');
          unsigned number = 0;
          line.getAsInteger(10, number);
          out << "  " << c.count << "x  " << at << "  " << paint(Color::Bold, code_at(p, file.str(), number)) << "\n";
        }
      }
      if (elsewhere * 50 > whole)
      {
        heading("not called by the project, or without debug info");
        shown = 0;
        for (const auto &[name, c] : sorted(outside, false))
        {
          if (shown++ == 5 || c.own * 100 < whole)
            break;
          out << percent(c.own, whole) << "  " << name << "\n";
        }
      }
    }

    // Compiled again if it, the compiler or the kind has changed.
    auto sampler(bool memory, const fs::path &dir) -> std::string
    {
      const std::string source = av::sampler_source();
      const std::string library = (dir / (memory ? "sampler-memory.so" : "sampler.so")).string();
      Args args = {"-std=c++20",  "-O2",
                   "-w",          "-shared",
                   "-fPIC",       "-g0",
                   "-nostdlib++", "-fno-exceptions",
                   "-fno-rtti",   "-fno-threadsafe-statics",
                   source,        "-o",
                   library};
      if (memory)
        args.push_back("-DAUXID_MEMORY");
      const std::string wanted = av::clang() + "\n" + join(args, "\n") + "\n" + read(source).value_or("");
      if (read(library + ".txt") == wanted && fs::exists(library))
        return library;
      std::error_code failed;
      fs::create_directories(dir, failed);
      const std::string log = library + ".log";
      if (run(av::clang(), args, log) != 0 || !write(library + ".txt", wanted))
      {
        print_end(log);
        return "";
      }
      return library;
    }
  } // namespace

  auto profile(const Project &p, const fs::path &program, const Args &args, const ProfileOptions &o,
               const fs::path &from) -> int
  {
#if defined(_WIN32)
    return fail("'auxid profile' does not work on Windows yet");
#else
    const fs::path dir = p.root / "out/auxid-profile";
    const std::string library = sampler(o.memory, dir);
    if (library.empty())
      return fail("the part that goes into the program does not compile");
#  if defined(__APPLE__)
    // Programs on macOS only say in which object files their lines are. This puts them together.
    const fs::path symbols = program.string() + ".dSYM";
    std::error_code none;
    if (!fs::exists(symbols, none) || fs::last_write_time(symbols, none) < fs::last_write_time(program, none))
    {
      fs::remove_all(symbols, none);
      if (run_shown("reading debug info", "dsymutil", {program.string()}, (dir / "dsymutil.log").string()) != 0)
        errs() << "auxid: dsymutil does not work here, so there are no lines\n";
    }
#  endif
    const fs::path results = dir / "results.txt";
    std::error_code failed;
    fs::remove(results, failed);
    fs::current_path(from, failed);
    // They only go to the program, because this one starts others later.
    std::vector<std::string> variables = {"AUXID_PROFILE=" + results.string(),
#  if defined(__APPLE__)
                                          "DYLD_INSERT_LIBRARIES=" + library
#  else
                                          "LD_PRELOAD=" + library
#  endif
    };
    if (o.memory)
      variables.push_back("AUXID_PROFILE_MEMORY=1");
    if (o.seconds != 0)
      variables.push_back("AUXID_PROFILE_SECONDS=" + std::to_string(o.seconds));
    std::vector<StringRef> environment(variables.begin(), variables.end());
    for (char **e = environ; *e; ++e)
      environment.push_back(*e);
    const std::string file = program.string();
    std::vector<StringRef> command = {file};
    command.insert(command.end(), args.begin(), args.end());
    outs().flush();
    // Ctrl+C is for the program. What it did until then is shown.
    std::signal(SIGINT, SIG_IGN);
    std::string why;
    const int code = sys::ExecuteAndWait(file, command, ArrayRef<StringRef>(environment), {}, 0, 0, &why);
    std::signal(SIGINT, SIG_DFL);
    if (code == -1)
      return fail("cannot start " + file + ": " + why);
    fs::current_path(p.root, failed);
    const Results r = parse(read(results.string()).value_or(""));
    if (!r.complete)
      return fail(code < 0
                      ? "the program crashed" + (why.empty() ? "" : ": " + why) +
                            ". To find out where: auxid debug why " + file
                      : std::string("the program ended without saying what it did. That happens with _exit and with "
                                    "programs that are linked without shared libraries"));
    if (code != 0)
      outs() << "the program ended with exit code " << code << "\n";
    print(p, r, o);
    return 0;
#endif
  }
} // namespace cli
