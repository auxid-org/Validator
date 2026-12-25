// auxid: says which code no test has run, with the coverage of Clang.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#include "untested.hpp"

#include "build.hpp"
#include "paint.hpp"
#include "system.hpp"

#include <llvm/ADT/StringExtras.h>
#include <llvm/Support/JSON.h>
#include <llvm/Support/Regex.h>
#include <llvm/Support/raw_ostream.h>

#include <algorithm>
#include <map>
#include <set>

using namespace llvm;
namespace fs = std::filesystem;
using av::Color, av::paint, av::shorten;

namespace cli
{
  namespace
  {
    constexpr size_t MOST = 40; // Places that are shown.

    struct Point
    {
      size_t line = 0;
      size_t column = 0;

      auto operator<=>(const Point &) const = default;
    };

    struct Range
    {
      Point from;
      Point to;
    };

    struct Place
    {
      std::string file;
      size_t line = 0;
      std::string what;
      bool function = false;
    };

    auto number(const json::Array &a, size_t i) -> size_t
    {
      return static_cast<size_t>(i < a.size() ? a[i].getAsInteger().value_or(0) : 0);
    }

    // The path of a tool that is called like the compiler: clang++-23 has llvm-cov-23. Empty for another compiler.
    auto with_name(const std::string &compiler, const std::string &tool) -> std::string
    {
      for (const char *name : {"clang++", "clang"})
        if (const size_t at = compiler.rfind(name); at != std::string::npos)
          return compiler.substr(0, at) + tool + compiler.substr(at + StringRef(name).size());
      return {};
    }

    // The tool of the same LLVM as the compiler, because the format of the counts changes between versions.
    auto beside(const std::string &compiler, const std::string &tool) -> std::string
    {
      // The compiler is often a link into LLVM's own directory. Next to the link can be tools of another version.
      std::error_code failed;
      const fs::path real = fs::canonical(compiler, failed);
      std::vector<std::string> places;
      if (!failed)
        places = {with_name(real.string(), tool), (real.parent_path() / tool).string()};
      places.push_back(with_name(compiler, tool));
      for (const std::string &x : places)
        if (!x.empty() && av::find_program(x))
          return x;
      return tool;
    }

    // The lines that are new since a commit, for each file. A file that Git does not know is new as a whole, and has
    // no lines here.
    auto changed_since(const std::string &commit, std::map<std::string, std::set<size_t>> &changed) -> bool
    {
      if (output_of("git", {"rev-parse", "--verify", "--quiet", "--end-of-options", commit + "^{commit}"}).empty())
        return false;
      const std::string diff = output_of("git", {"-c", "core.quotepath=off", "diff", "--no-ext-diff", "--no-color",
                                                 "--no-prefix", "--relative", "-U0", commit, "--", "."});
      static const Regex added("^@@ -[0-9,]+ [+]([0-9]+)(,([0-9]+))? @@");
      SmallVector<StringRef> lines;
      StringRef(diff).split(lines, '\n');
      std::string file;
      for (StringRef l : lines)
      {
        SmallVector<StringRef> m;
        if (l.consume_front("+++ "))
          file = l.rtrim().str();
        else if (added.match(l, &m))
        {
          size_t from = 0;
          size_t count = 1;
          m[1].getAsInteger(10, from);
          if (!m[3].empty())
            m[3].getAsInteger(10, count);
          for (size_t i = 0; i < count; ++i)
            changed[file].insert(from + i);
        }
      }
      const std::string others =
          output_of("git", {"-c", "core.quotepath=off", "ls-files", "--others", "--exclude-standard"});
      lines.clear();
      StringRef(others).split(lines, '\n', -1, false);
      for (const StringRef l : lines)
        changed[l.str()];
      return true;
    }

    // The part of a line that says what it is about: without the braces around it.
    auto text_of(const std::vector<StringRef> &lines, Range &r) -> std::string
    {
      for (; r.from.line <= r.to.line && r.from.line <= lines.size(); r.from = {r.from.line + 1, 1})
      {
        StringRef l = lines[r.from.line - 1];
        if (r.from.line == r.to.line)
          l = l.take_front(r.to.column - 1);
        l = l.drop_front(std::min(r.from.column - 1, l.size())).trim(" \t\r{}");
        if (l.find_first_not_of(" ;:") != StringRef::npos && !l.starts_with("//"))
        {
          // A part of a line, such as the 1 in `ok ? 0 : 1`, says little without the rest.
          const StringRef whole = lines[r.from.line - 1].trim(" \t\r{}");
          const bool all = l.size() + 4 >= whole.size() || !whole.contains(l); // Without a `;` or `{}`.
          const std::string part = all ? whole.str() : l.str() + "   in: " + whole.str();
          return part.size() > 120 ? part.substr(0, 117) + "..." : part;
        }
      }
      return {};
    }

    // What did not run in one file.
    auto read_file(const json::Object &data, const std::string &name, const std::map<Point, Range> &never,
                   std::vector<Place> &places) -> void
    {
      const std::string text = read(data.getString("filename").value_or("").str()).value_or("");
      SmallVector<StringRef> split;
      StringRef(text).split(split, '\n');
      const std::vector<StringRef> lines(split.begin(), split.end());
      for (const auto &[from, r] : never)
      {
        // A lambda in a function that never ran says nothing new.
        if (any_of(never, [&](const auto &x) { return x.second.from < from && r.to <= x.second.to; }))
          continue;
        const StringRef head = from.line <= lines.size() ? lines[from.line - 1] : StringRef();
        // The body starts at the brace, and the name is in front of it or in a line above.
        size_t line = from.line;
        while (line > 1 && (line > lines.size() || lines[line - 1].trim(" \t\r{").empty()))
          --line;
        const StringRef shown = line <= lines.size() ? lines[line - 1].trim(" \t\r{") : head;
        places.push_back({name, line, shown.take_front(100).str(), true});
      }
      const auto add = [&](Range r) {
        if (any_of(never, [&](const auto &x) { return x.second.from <= r.from && r.to <= x.second.to; }))
          return;
        const std::string what = text_of(lines, r);
        if (what.empty() || StringRef(what).contains("AU_UNREACHABLE") || StringRef(what).contains("std::unreachable"))
          return;
        if (places.empty() || places.back().file != name || places.back().line != r.from.line)
          places.push_back({name, r.from.line, what, false});
      };
      std::optional<Point> open;
      const json::Array *segments = data.getArray("segments");
      for (const json::Value &v : segments ? *segments : json::Array())
      {
        const json::Array *s = v.getAsArray();
        if (!s || s->size() < 6)
          continue;
        const Point at{number(*s, 0), number(*s, 1)};
        const bool counted = (*s)[3].getAsBoolean().value_or(false);
        const bool zero = counted && number(*s, 2) == 0;
        const bool gap = (*s)[5].getAsBoolean().value_or(false);
        if (open && !zero)
        {
          add({*open, at});
          open.reset();
        }
        else if (!open && zero && !gap)
          open = at;
      }
    }
  } // namespace

  auto untested_settings() -> std::string
  {
    return "set(auxid_counts \"$<$<CXX_COMPILER_ID:Clang,AppleClang>:-fprofile-instr-generate>\")\n"
           "add_compile_options(\"${auxid_counts}\" \"$<$<CXX_COMPILER_ID:Clang,AppleClang>:-fcoverage-mapping>\")\n"
           "add_link_options(\"${auxid_counts}\")\n";
  }

  auto start_counting(const fs::path &dir) -> bool
  {
    const fs::path counts = dir / "auxid-counts";
    std::error_code failed;
    fs::remove_all(counts, failed);
    fs::create_directories(counts, failed);
    // Four files for each program, which its runs share.
    av::set_env("LLVM_PROFILE_FILE", (counts / "%4m.profraw").string());
    return !failed;
  }

  auto show_untested(const Project &p, const std::vector<Program> &programs, const fs::path &dir,
                     const UntestedOptions &options) -> int
  {
    std::map<std::string, std::set<size_t>> changed;
    if (!options.since.empty() && !changed_since(options.since, changed))
      return fail("Git does not know a commit '" + options.since + "' here");
    const fs::path counts = dir / "auxid-counts";
    std::error_code failed;
    Args merge = {"merge", "-sparse", "-o", (counts / "all.profdata").string()};
    for (const auto &e : fs::directory_iterator(counts, failed))
      if (e.path().extension() == ".profraw")
        merge.push_back(e.path().string());
    if (merge.size() == 4)
      return fail("the tests counted nothing. This needs Clang, and tests that do not all crash");
    static const Regex compiler("CMAKE_CXX_COMPILER:[A-Z]+=([^\r\n]+)");
    SmallVector<StringRef> m;
    const std::string cache = read((dir / "CMakeCache.txt").string()).value_or("");
    const std::string cxx = compiler.match(cache, &m) ? m[1].str() : "";
    const std::string log = (counts / "log.txt").string();
    const std::string found = (counts / "all.json").string();
    Args show = {"export", "-skip-expansions", "-instr-profile=" + (counts / "all.profdata").string()};
    for (const Program &x : programs)
      if (fs::exists(x.file))
      {
        if (show.size() > 3)
          show.push_back("-object");
        show.push_back(x.file.string());
      }
    const std::string same_version =
        "It belongs to LLVM, and has to be of the same version as the compiler. On Debian and "
        "Ubuntu, clang-23 needs the package llvm-23 for it";
    for (const auto &[tool, args, to] :
         {std::tuple(std::string("llvm-profdata"), merge, log), std::tuple(std::string("llvm-cov"), show, found)})
      if (const int code = run(beside(cxx, tool), args, to); code == 127)
        return fail(tool + " was not found. " + same_version);
      else if (code != 0)
      {
        print_end(to);
        return fail(tool + " could not read what the tests counted. " + same_version);
      }
    // Warnings can stand in front of it.
    const std::string text = read(found).value_or("");
    auto parsed = json::parse(StringRef(text).substr(std::min(text.find('{'), text.size())));
    if (!parsed)
      return fail("llvm-cov could not read what the tests counted: " + toString(parsed.takeError()));
    const json::Object *top = parsed->getAsObject();
    const json::Array *data = top ? top->getArray("data") : nullptr;
    const json::Object *all = data && !data->empty() ? (*data)[0].getAsObject() : nullptr;
    if (!all)
      return fail("llvm-cov says nothing");

    // A template or an inline function can be there several times, and one that ran is enough.
    std::map<std::string, std::map<Point, std::pair<Range, bool>>> functions;
    const json::Array *list = all->getArray("functions");
    for (const json::Value &v : list ? *list : json::Array())
    {
      const json::Object *f = v.getAsObject();
      const json::Array *files = f ? f->getArray("filenames") : nullptr;
      const json::Array *regions = f ? f->getArray("regions") : nullptr;
      const json::Array *body = regions && !regions->empty() ? (*regions)[0].getAsArray() : nullptr;
      if (!body || !files || files->empty())
        continue;
      const Range r{{number(*body, 0), number(*body, 1)}, {number(*body, 2), number(*body, 3)}};
      auto &known = functions[(*files)[0].getAsString().value_or("").str()][r.from];
      known.first = r;
      known.second |= f->getInteger("count").value_or(0) != 0;
    }
    std::vector<Place> places;
    size_t looked = 0;
    list = all->getArray("files");
    for (const json::Value &v : list ? *list : json::Array())
    {
      const json::Object *f = v.getAsObject();
      const std::string full = f ? f->getString("filename").value_or("").str() : "";
      const std::string name = shorten(full);
      if (name.empty() || fs::path(name).is_absolute() || StringRef(name).starts_with("../") ||
          av::is_in(name, {"tests/", "out/"}) || av::is_in(name, p.exclude) || av::is_in(name, p.believe))
        continue;
      ++looked;
      const auto lines = changed.find(name);
      if (!options.since.empty() && lines == changed.end())
        continue;
      std::map<Point, Range> never;
      for (const auto &[at, x] : functions[full])
        if (!x.second)
          never.emplace(at, x.first);
      std::vector<Place> here;
      read_file(*f, name, never, here);
      for (Place &x : here)
        if (options.since.empty() || lines->second.empty() || lines->second.contains(x.line))
          places.push_back(std::move(x));
    }
    if (looked == 0)
      return fail("the tests ran no code of this project that is outside of tests/");
    std::stable_sort(places.begin(), places.end(), [](const Place &a, const Place &b) {
      return std::tie(a.file, a.line) < std::tie(b.file, b.line);
    });
    // The same check in many functions, such as one against deep recursion, is one line here.
    std::vector<std::pair<const Place *, std::string>> shown;
    for (const Place &x : places)
    {
      const auto same = find_if(shown, [&](const auto &s) {
        return !x.function && !s.first->function && s.first->file == x.file && s.first->what == x.what;
      });
      if (same == shown.end())
        shown.emplace_back(&x, std::to_string(x.line));
      else
        same->second += "," + std::to_string(x.line);
    }
    for (size_t i = 0; i < shown.size() && i < MOST; ++i)
      outs() << paint(Color::Yellow, "untested") << " " << shown[i].first->file << ":" << shown[i].second
             << (shown[i].first->function ? " never called: " : " never runs: ") << shown[i].first->what << "\n";
    if (shown.size() > MOST)
      outs() << "and " << shown.size() - MOST << " more\n";
    const std::string scope = options.since.empty() ? "" : " that changed since " + options.since;
    if (places.empty())
      outs() << "untested: nothing. The tests ran all code" << scope << "\n";
    else
      outs() << "untested: " << places.size() << (places.size() == 1 ? " place" : " places") << scope << "\n";
    return 0;
  }
} // namespace cli
