// auxid-migrate: writes the annotations that follow from the code.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// The validator knows where a lifetime can be written, but not which is right. The body of the function does: with
// every source marked, it passes if the result comes from any of them. Then a source is not needed if it also passes
// without. That gives one answer, but only if nothing else is wrong in the function, because the validator stops
// looking at some mistakes. Everything else is left to a person. This never writes AU_TRUSTED, since nobody has checked
// a reason for it.

#include "fix.hpp"

#include "compare.hpp"
#include "system.hpp"

#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/StringExtras.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/JSON.h>
#include <llvm/Support/ThreadPool.h>
#include <llvm/Support/raw_ostream.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <optional>

using namespace llvm;
namespace fs = std::filesystem;

namespace migrate
{
  namespace
  {
    // ---- The lines at the top of a file

    struct Top
    {
      size_t include = 0;       // Where the include goes,
      size_t profile = 0;       // and the profile, which needs it.
      bool has_include = false; // Of Auxid, which brings the macros.
      bool has_profile = false; // Whatever it is, somebody decided it.
      bool is_module = false;   // Where an include can only go to one place, which may not exist.
      bool found_include = false;
    };

    auto line_end(StringRef text, size_t at) -> size_t
    {
      const size_t end = text.find('\n', at);
      return end == StringRef::npos ? text.size() : end + 1;
    }

    // Reads the comments and preprocessor lines before the first code.
    auto read_top(StringRef text) -> Top
    {
      Top top;
      top.has_profile = text.contains("AU_PROFILE(");
      bool in_comment = false;
      bool past_first = false; // The first group of includes has ended.
      int depth = 0;
      int base = 0; // Inside of an include guard, 1.
      size_t after_guard = 0;
      std::string guard;
      for (size_t at = 0; at < text.size();)
      {
        const size_t end = line_end(text, at);
        StringRef line = text.slice(at, end).trim();
        at = end;
        if (in_comment)
        {
          const size_t close = line.find("*/");
          if (close == StringRef::npos)
            continue;
          in_comment = false;
          line = line.substr(close + 2).trim();
        }
        while (line.starts_with("/*"))
        {
          const size_t close = line.find("*/", 2);
          in_comment = close == StringRef::npos;
          line = in_comment ? StringRef() : line.substr(close + 2).trim();
        }
        if (line.empty() || line.starts_with("//"))
        {
          past_first = past_first || top.found_include;
          if (!top.found_include && depth == 0 && after_guard == 0 && !in_comment)
            top.include = line.empty() ? top.include : end;
          continue;
        }
        if (!line.starts_with("#"))
        {
          top.is_module = line.starts_with("module") || line.starts_with("export module");
          break;
        }
        StringRef directive = line.drop_front().ltrim();
        while (at < text.size() && line.ends_with("\\"))
        {
          const size_t next = line_end(text, at);
          line = text.slice(at, next).trim();
          at = next;
        }
        if (directive.starts_with("if"))
        {
          if (depth == 0 && after_guard == 0 && !top.found_include && directive.consume_front("ifndef"))
            guard = directive.trim().str();
          ++depth;
        }
        else if (directive.starts_with("endif"))
          --depth;
        else if (directive.starts_with("define") && !guard.empty() && depth == 1 && base == 0 &&
                 directive.drop_front(6).trim() == guard)
        {
          base = 1;
          after_guard = at;
        }
        else if (directive.starts_with("pragma") && directive.contains("once"))
          after_guard = at;
        if (directive.starts_with("include") && depth == base)
        {
          if (!past_first)
            top.include = at;
          top.found_include = true;
          top.profile = at;
          top.has_include = top.has_include || directive.contains("auxid/");
        }
        else
          past_first = past_first || top.found_include;
      }
      if (!top.found_include && after_guard != 0)
        top.include = after_guard;
      return top;
    }

    struct Inserted
    {
      std::string text;
      size_t at = 0;
      size_t size = 0;
    };

    // Adds whole lines. If `numbers`, the lines after them keep their old number.
    auto add_lines(const std::string &text, size_t at, std::string lines, bool numbers, size_t line) -> Inserted
    {
      const bool dos = StringRef(text).contains("\r\n");
      if (at != 0 && text[at - 1] != '\n')
        lines = "\n" + lines;
      if (numbers)
        lines += "#line " + std::to_string(line) + "\n";
      if (dos)
      {
        std::string other;
        for (const char c : lines)
          other += c == '\n' ? "\r\n" : std::string(1, c);
        lines = other;
      }
      return {text.substr(0, at) + lines + text.substr(at), at, lines.size()};
    }

    auto lines_before(StringRef text, size_t at) -> size_t
    {
      return text.take_front(at).count('\n');
    }

    // ---- The files, with what was written so far

    struct Text
    {
      std::string original;
      std::string marked; // With what goes inside of lines.
      bool strict = false;

      auto changed() const -> bool
      {
        return strict || marked != original;
      }

      auto with_include(bool numbers) const -> Inserted
      {
        const Top top = read_top(marked);
        if (!changed() || top.has_include)
          return {marked};
        // Its own group, unless it follows other includes.
        const std::string blank = top.found_include ? "" : "\n";
        return add_lines(marked, top.include,
                         (top.include == 0 ? "" : blank) + "#include <auxid/validator.hpp>\n" +
                             (top.include == 0 ? blank : ""),
                         numbers, lines_before(marked, top.include) + 1);
      }

      auto full(bool numbers = false) const -> std::string
      {
        const std::string text = with_include(numbers).text;
        if (!strict)
          return text;
        const Top top = read_top(text);
        size_t at = top.profile;
        size_t line = 0;
        if (numbers)
        {
          // After the #line of the include, if that comes right here.
          StringRef rest = StringRef(text).substr(at);
          if (rest.starts_with("#line"))
            at = line_end(text, at);
          line = lines_before(marked,
                              read_top(marked).found_include ? read_top(marked).profile : read_top(marked).include) +
                 1;
        }
        const StringRef rest = StringRef(text).substr(at).ltrim(" \t\r");
        return add_lines(text, at,
                         rest.starts_with("\n") || rest.empty() ? "\nAU_PROFILE(strict);\n"
                                                                : "\nAU_PROFILE(strict);\n\n",
                         numbers, line)
            .text;
      }
    };

    using Texts = std::map<std::string, Text>;

    // Offsets are those of what the validator read, which has the include.
    auto insert(Texts &texts, std::vector<Insertion> places) -> bool
    {
      std::sort(places.begin(), places.end());
      places.erase(std::unique(places.begin(), places.end()), places.end());
      std::reverse(places.begin(), places.end());
      std::map<std::string, Inserted> read;
      for (const Insertion &i : places)
      {
        auto it = texts.find(i.file);
        if (it == texts.end())
        {
          const auto text = migrate::read(i.file);
          if (!text)
            return false;
          it = texts.emplace(i.file, Text{*text, *text}).first;
        }
        Text &t = it->second;
        if (!read.count(i.file))
          read[i.file] = t.with_include(false);
        const Inserted &before = read[i.file];
        const size_t offset =
            before.size != 0 && i.offset >= before.at + before.size ? i.offset - before.size : i.offset;
        const Top top = read_top(t.marked);
        if (offset > t.marked.size() || (top.is_module && !top.has_include))
          return false;
        t.marked.insert(offset, i.text);
      }
      return true;
    }

    // Lets Clang read other texts in place of the files. Empty if that is not possible.
    struct Overlay
    {
      SmallString<128> dir;
      std::string file;

      Overlay(const Fix &f, const Texts &texts)
      {
        if (texts.empty() || sys::fs::createUniqueDirectory("auxid-fix", dir))
          return;
        // The build can know the project by another path, if there is a link in it.
        std::set<std::string> tops;
        for (const std::string &source : f.sources)
        {
          const std::string path = fs::path(source).lexically_normal().generic_string();
          StringRef top = path;
          if (top.consume_back(av::shorten(source)) && top.ends_with("/"))
            tops.insert(top.str());
        }
        json::Array roots;
        for (const auto &[name, text] : texts)
        {
          const std::string place = (dir + "/" + Twine(roots.size())).str();
          write(place, text.full());
          // The compiler finds a file by any of its names.
          std::error_code failed;
          std::set<std::string> names = {fs::absolute(name).lexically_normal().generic_string()};
          if (const fs::path real = fs::canonical(name, failed); !failed)
            names.insert(real.generic_string());
          for (const std::string &top : tops)
            names.insert(top + name);
          for (const std::string &n : names)
            roots.push_back(json::Object{{"type", "file"}, {"name", n}, {"external-contents", place}});
        }
        std::string text;
        raw_string_ostream(text) << json::Value(
            json::Object{{"version", 0}, {"use-external-names", false}, {"roots", std::move(roots)}});
        file = (dir + "/overlay.yaml").str();
        write(file, text);
      }

      Overlay(const Overlay &) = delete;
      auto operator=(const Overlay &) -> Overlay & = delete;

      ~Overlay()
      {
        if (!dir.empty())
          sys::fs::remove_directories(dir);
      }
    };

    // ---- Decisions

    using Readings = std::map<std::string, Reading>;

    auto read_all(const Fix &f, const Texts &texts) -> Readings
    {
      const Overlay overlay(f, texts);
      Readings all;
      for (const std::string &s : f.sources)
        all[s];
      DefaultThreadPool pool(hardware_concurrency(f.jobs));
      for (auto &[source, reading] : all)
        pool.async([&] { reading = f.read(source, overlay.file); });
      pool.wait();
      return all;
    }

    // What the validator could not look into before may show more now, and that is no fault of the annotation.
    auto was_blocked(const Reading &r, const std::string &function) -> bool
    {
      const auto it = r.problems.find(function);
      return it != r.problems.end() && std::any_of(it->second.begin(), it->second.end(), [](const std::string &p) {
               return StringRef(p).contains(": missing-lifetime: ");
             });
    }

    auto new_problems(const Reading &before, const Reading &after, bool blocked) -> std::vector<std::string>
    {
      std::vector<std::string> all;
      for (const auto &[function, problems] : after.problems)
      {
        const auto old = before.problems.find(function);
        if (was_blocked(before, function) == blocked)
          for (const std::string &p : problems)
            if (old == before.problems.end() || !old->second.count(p))
              all.push_back(p);
      }
      return all;
    }

    auto passes(const Reading &before, const Reading &after, const Offered &o) -> bool
    {
      // Finding nothing only means something where the validator has looked.
      if (!std::includes(after.files.begin(), after.files.end(), before.files.begin(), before.files.end()) ||
          !std::includes(after.functions.begin(), after.functions.end(), before.functions.begin(),
                         before.functions.end()) ||
          (!o.function.empty() && !after.functions.count(o.function)))
        return false;
      if (!after.ok || !new_problems(before, after, false).empty())
        return false;
      if (!o.function.empty())
        return !after.problems.count(o.function);
      for (const auto &[function, problems] : after.problems)
      {
        if (StringRef(function).starts_with(o.about + "::") || StringRef(function).contains("::" + o.about + "::"))
          return false;
        for (const std::string &p : problems)
          if (StringRef(p).contains(": missing-lifetime: ") && StringRef(p).contains("Give '" + o.about + "' "))
            return false;
      }
      return true;
    }

    struct Open
    {
      Offered offer;
      std::vector<std::string> sources; // Every compiled file that sees it. All of them have to agree.
    };

    // Where a function is defined can only be seen in one of the compiled files.
    auto add_places(Offered &to, const Offered &from) -> void
    {
      const auto add = [](std::vector<Insertion> &all, const std::vector<Insertion> &more) {
        for (const Insertion &i : more)
          if (std::find(all.begin(), all.end(), i) == all.end())
            all.push_back(i);
      };
      for (size_t i = 0; i < to.sources.size() && i < from.sources.size(); ++i)
        add(to.sources[i], from.sources[i]);
      for (size_t i = 0; i < to.results.size() && i < from.results.size(); ++i)
        if (to.results[i].first == from.results[i].first)
          add(to.results[i].second, from.results[i].second);
    }

    auto as_static(std::vector<Insertion> places) -> std::vector<Insertion>
    {
      for (Insertion &i : places)
        if (const size_t at = i.text.find("AU_IN("); at != std::string::npos)
          i.text = i.text.substr(0, at) + "AU_IN(static)" + i.text.substr(i.text.find(')') + 1);
      return places;
    }

    auto decide(const Fix &f, const Texts &texts, const Readings &before, const Open &open)
        -> std::optional<std::vector<Insertion>>
    {
      const Offered &o = open.offer;
      const auto attempt = [&](const std::vector<bool> &used) -> std::optional<std::vector<Insertion>> {
        std::vector<Insertion> places = o.always;
        const bool any = std::find(used.begin(), used.end(), true) != used.end();
        if (!any && !o.function.empty())
          places = as_static(places);
        for (size_t i = 0; i < used.size(); ++i)
          if (used[i])
            places.insert(places.end(), o.sources[i].begin(), o.sources[i].end());
        std::set<std::string> marked;
        while (true)
        {
          Texts trial = texts;
          if (!insert(trial, places))
            return std::nullopt;
          const Overlay overlay(f, trial);
          bool ok = true;
          std::set<std::string> failed;
          for (const std::string &s : open.sources)
          {
            const Reading after = f.read(s, overlay.file);
            ok = ok && passes(before.at(s), after, o);
            for (const auto &[function, _] : after.problems)
              failed.insert(function);
          }
          if (ok)
            return places;
          // A function that returns what the class borrows fails until it says so.
          bool more = false;
          for (const auto &[function, result] : o.results)
            if (failed.count(function) && !marked.count(function))
            {
              places.insert(places.end(), result.begin(), result.end());
              more = true;
            }
          if (!more)
            return std::nullopt;
          marked.insert(failed.begin(), failed.end());
        }
      };
      std::vector<bool> used(o.sources.size(), true);
      auto best = attempt(used);
      for (size_t i = 0; best && i < used.size(); ++i)
      {
        used[i] = false;
        if (auto smaller = attempt(used))
          best = std::move(smaller);
        else
          used[i] = true;
      }
      return best;
    }

    // Lines that were added or changed. No line is ever taken away.
    auto print_changes(const Texts &texts, size_t limit) -> void
    {
      size_t n = 0;
      for (const auto &[file, t] : texts)
      {
        if (!t.changed())
          continue;
        const std::string full = t.full();
        SmallVector<StringRef> was;
        SmallVector<StringRef> marked;
        SmallVector<StringRef> now;
        StringRef(t.original).split(was, '\n');
        StringRef(t.marked).split(marked, '\n');
        StringRef(full).split(now, '\n');
        for (size_t i = 0, k = 0; k < now.size(); ++k)
        {
          const bool added =
              i >= marked.size() || now[k] != marked[i] ||
              // A blank line that was added in front of one that was there.
              (now[k].trim().empty() && k + 1 < now.size() && now[k + 1].starts_with("AU_PROFILE(strict)"));
          const bool changed = !added && marked[i] != was[i];
          if ((added && !now[k].trim().empty()) || changed)
          {
            if (limit == 0 || n < limit)
            {
              outs() << file << ":" << k + 1 << "\n";
              if (changed)
                outs() << "  - " << was[i].trim() << "\n";
              outs() << "  + " << now[k].trim() << "\n";
            }
            ++n;
          }
          i += added ? 0 : 1;
        }
      }
      if (limit != 0 && n > limit)
        outs() << "and " << n - limit << " more lines, use --limit=0 to see them\n";
    }
  } // namespace

  auto write_annotations(const Fix &f) -> int
  {
    Texts texts;
    const Readings first = read_all(f, texts);
    std::vector<std::string> unreadable;
    for (const auto &[source, r] : first)
      if (!r.ok)
        unreadable.push_back(av::shorten(source) + ": " + r.why);
    if (unreadable.size() == first.size())
    {
      errs() << "auxid-migrate: no file could be read. The first one: " << unreadable[0] << "\n";
      return 2;
    }

    size_t lifetimes = 0;
    Readings now = first;
    while (true)
    {
      std::map<std::vector<Insertion>, Open> open; // By where it is written.
      for (const auto &[source, r] : now)
        for (const Offered &o : r.offers)
        {
          Open &at = open.try_emplace(o.always, Open{o, {}}).first->second;
          add_places(at.offer, o);
          if (at.sources.empty() || at.sources.back() != source)
            at.sources.push_back(source);
        }
      std::vector<Open> todo;
      for (auto &[_, o] : open)
        todo.push_back(std::move(o));
      std::vector<std::optional<std::vector<Insertion>>> decided(todo.size());
      {
        DefaultThreadPool pool(hardware_concurrency(f.jobs));
        for (size_t i = 0; i < todo.size(); ++i)
          pool.async([&, i] { decided[i] = decide(f, texts, now, todo[i]); });
        pool.wait();
      }
      std::vector<Insertion> places;
      size_t n = 0;
      for (const auto &d : decided)
        if (d)
        {
          places.insert(places.end(), d->begin(), d->end());
          ++n;
        }
      if (n == 0 || !insert(texts, places))
        break;
      lifetimes += n;
      now = read_all(f, texts); // Those that were decided can make others possible.
    }

    std::set<std::string> ready;
    {
      const Overlay overlay(f, texts);
      ready = f.ready(overlay.file);
    }
    size_t strict = 0;
    for (const std::string &file : ready)
    {
      const auto text = migrate::read(file);
      if (!text)
        continue;
      Text &t = texts.try_emplace(file, Text{*text, *text}).first->second;
      const Top top = read_top(t.marked);
      if (top.has_profile || (top.is_module && !top.has_include))
        continue;
      t.strict = true;
      ++strict;
    }
    std::map<std::string, std::string> compared;
    for (const auto &[file, t] : texts)
      if (t.changed())
        compared.emplace(file, t.full(true));
    if (compared.empty())
    {
      outs() << "there is nothing that follows from the code alone. 'auxid-migrate report' says what to do\n";
      return unreadable.empty() ? 0 : 2;
    }

    now = read_all(f, texts);
    std::set<std::string> visible;
    std::set<std::string> wrong;
    std::set<std::string> left;
    for (const auto &[source, r] : now)
    {
      const Reading &before = first.at(source);
      if (before.ok && !r.ok)
        wrong.insert(av::shorten(source) + ": " + r.why);
      for (const std::string &p : new_problems(before, r, true))
        visible.insert(p);
      for (const std::string &p : new_problems(before, r, false))
        wrong.insert(p);
      for (const auto &[_, problems] : r.problems)
        for (const std::string &p : problems)
          if (StringRef(p).contains(": missing-lifetime: ") && !StringRef(p).contains("cannot be called from Strict"))
            left.insert(p);
    }

    print_changes(texts, f.limit);
    outs() << "\n"
           << counted(lifetimes, "lifetime") << (lifetimes == 1 ? " follows" : " follow") << " from the code, and "
           << counted(strict, "file") << " can be Strict\n";
    if (!wrong.empty())
    {
      outs() << "But with them, the validator finds new problems, so nothing was changed:\n";
      print_list({wrong.begin(), wrong.end()});
      return 2;
    }
    const int same = compare_code(f.build, f.jobs, compared, "with them");
    if (!left.empty())
    {
      outs() << counted(left.size(), "lifetime") << (left.size() == 1 ? " needs" : " need") << " a person:\n";
      print_list({left.begin(), left.end()});
    }
    if (!visible.empty())
    {
      outs() << counted(visible.size(), "problem")
             << " can be seen now, which the validator could not look into before:\n";
      print_list({visible.begin(), visible.end()});
    }
    if (!unreadable.empty())
    {
      outs() << counted(unreadable.size(), "file") << " could not be read, so nothing is known about them:\n";
      print_list(unreadable);
    }
    if (same != 0)
    {
      outs() << "Nothing was changed\n";
      return same;
    }
    if (lifetimes != 0)
      outs() << "The lifetimes say what the code does today, and callers will rely on them. If a function may return "
                "something else later, write that instead\n";
    if (!f.write)
    {
      outs() << "Nothing was changed. Add --write to do it\n";
      return unreadable.empty() ? 0 : 2;
    }
    for (const auto &[file, t] : texts)
      if (t.changed() && !write(file, t.full()))
      {
        errs() << "auxid-migrate: cannot write " << file << ". The files before it in the alphabet were changed\n";
        return 2;
      }
    outs() << "Done\n";
    return unreadable.empty() ? 0 : 2;
  }
} // namespace migrate
