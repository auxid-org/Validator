// auxid: the manual, and the documentation of Auxid itself.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#include "help.hpp"

#include "library.hpp"
#include "packages.hpp"
#include "paint.hpp"
#include "places.hpp"
#include "rules.hpp"

#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/StringExtras.h>
#include <llvm/Support/raw_ostream.h>

#include <algorithm>
#include <map>
#include <set>

using namespace llvm;
namespace fs = std::filesystem;
using av::Color, av::paint;

namespace cli
{
  namespace
  {
    // ---- The docs

    struct Section
    {
      std::string guide; // The name of its file.
      std::string title;
      size_t level = 0;
      std::string text; // With its title, and without the sections in it.
      std::string all;  // With them.
    };

    struct Guide
    {
      const char *name;
      const char *what;
      const char *program; // It is the manual of this one.
    };

    constexpr Guide GUIDES[] = {{"auxid", "one command for writing safer C++", "auxid"},
                                {"validator", "what the validator checks, and its options", "auxid-validator"},
                                {"rules", "what Strict code may do, rule by rule", ""},
                                {"migrate", "moving an existing project to Strict", "auxid-migrate"},
                                {"debug", "asking why a program crashes or hangs", ""},
                                {"library", "Auxid itself: containers, errors, memory, threads", ""},
                                {"os-contract", "what the library promises about the operating system", ""},
                                {"freestanding", "the library without an operating system", ""}};

    // The library of this project, so that the answer fits the code. Otherwise, the one these tools were tested with.
    auto library_dir() -> std::string
    {
      std::string why;
      if (const auto p = read_project(why); p && fs::exists(p->root / "libauxid/src/ixx"))
        return (p->root / "libauxid").string();
      return av::library_dir();
    }

    auto sections() -> const std::vector<Section> &
    {
      static const std::vector<Section> all = [] {
        std::vector<Section> found;
        const std::string library = library_dir();
        for (const Guide &g : GUIDES)
        {
          const StringRef name = g.name;
          const std::string file = name == "library"        ? library + "/README.md"
                                   : name == "os-contract"  ? library + "/docs/OS-CONTRACT.md"
                                   : name == "freestanding" ? library + "/docs/FREESTANDING.md"
                                                            : av::docs_dir() + "/" + g.name + ".md";
          const std::string text = read(file).value_or("");
          SmallVector<StringRef> lines;
          StringRef(text).split(lines, '\n');
          bool code = false;
          const size_t first = found.size();
          for (const StringRef l : lines)
          {
            code ^= l.ltrim().starts_with("```");
            const size_t level = l.take_while([](char c) { return c == '#'; }).size();
            if (!code && level > 0 && l.drop_front(level).starts_with(" "))
              found.push_back({g.name, l.drop_front(level).trim().str(), level, "", ""});
            else if (found.size() == first)
            {
              // Pictures and badges come before the first title.
              if (name == "library" && l.trim() == "</div>")
                found.push_back({g.name, "Auxid", 1, "# Auxid\n", ""});
              continue;
            }
            found.back().text += l.str() + "\n";
          }
          for (size_t i = first; i < found.size(); ++i)
          {
            found[i].all = found[i].text;
            for (size_t k = i + 1; k < found.size() && found[k].level > found[i].level; ++k)
              found[i].all += found[k].text;
          }
        }
        return found;
      }();
      return all;
    }

    auto print_text(StringRef text) -> void
    {
      SmallVector<StringRef> lines;
      text.rtrim().split(lines, '\n');
      bool code = false;
      for (const StringRef l : lines)
      {
        const bool fence = l.ltrim().starts_with("```");
        code ^= fence;
        outs() << (fence                              ? paint(Color::Dim, l)
                   : code                             ? paint(Color::Cyan, l)
                   : l.starts_with("#") && !l.empty() ? paint(Color::Bold, l)
                                                      : l.str())
               << "\n";
      }
    }

    // A title without its number and signs: "3. Borrows" is found as "borrows".
    auto simple(StringRef text) -> std::string
    {
      std::string out;
      for (const char c : text)
        if (isAlnum(c) || c == '_')
          out += toLower(c);
        else if (!out.empty() && out.back() != ' ')
          out += ' ';
      StringRef s = StringRef(out).trim();
      if (const auto [number, rest] = s.split(' '); !rest.empty() && all_of(number, isDigit))
        s = rest;
      return s.str();
    }

    auto has_words(StringRef text, StringRef words) -> bool
    {
      SmallVector<StringRef> all;
      words.split(all, ' ', -1, false);
      const std::string padded = " " + text.str();
      // The start of a word is enough, so "lambda" finds "Lambdas".
      return !all.empty() && all_of(all, [&](StringRef w) { return StringRef(padded).contains((" " + w).str()); });
    }

    // ---- The library

    auto declarations() -> const std::vector<Declaration> &
    {
      static const std::vector<Declaration> all = [] {
        std::vector<Declaration> found;
        const fs::path root = library_dir();
        std::set<std::string> files;
        std::error_code failed;
        for (const char *folder : {"src/ixx", "include/auxid"})
          for (const auto &e : fs::directory_iterator(root / folder, failed))
            if (e.is_regular_file())
              files.insert(e.path().string());
        for (const std::string &f : files)
          for (Declaration &d :
               declarations_in(fs::path(f).lexically_relative(root).generic_string(), read(f).value_or("")))
            found.push_back(std::move(d));
        // The packages of the project, with whole paths.
        std::string why;
        if (const auto p = read_project(why); p && p->found)
          for (const auto &e : fs::directory_iterator(p->root / "packages", failed))
          {
            std::set<std::string> modules;
            // One library has its source in src/. A repository with several has one in the folder of each.
            std::vector<fs::path> sources = {e.path() / "src"};
            for (const auto &part : fs::directory_iterator(e.path(), failed))
              if (part.path().filename() != "libauxid")
                sources.push_back(part.path() / "src");
            for (const fs::path &source : sources)
              for (const auto &m : fs::recursive_directory_iterator(source, failed))
                if (m.path().extension() == ".cppm" || m.path().extension() == ".ixx")
                  modules.insert(m.path().string());
            for (const std::string &m : modules)
              for (Declaration &d : declarations_in(m, read(m).value_or("")))
                found.push_back(std::move(d));
          }
        return found;
      }();
      return all;
    }

    auto full_name(const Declaration &d) -> std::string
    {
      return d.scope.empty() ? d.name : d.scope + "::" + d.name;
    }

    auto is_named(const std::string &full, StringRef name) -> bool
    {
      return full == name || StringRef(full).ends_with(("::" + name).str());
    }

    // A String is a BasicString, and that is where its functions are.
    auto resolve(std::string name) -> std::string
    {
      const auto last = [](StringRef full) {
        return full.rsplit("::").second.empty() ? full : full.rsplit("::").second;
      };
      for (int i = 0; i < 5; ++i)
      {
        const auto &all = declarations();
        if (any_of(all, [&](const Declaration &d) { return d.is_class && is_named(full_name(d), name); }))
          break;
        // `using String = containers::String` is only another place for the same name.
        const auto alias = find_if(all, [&](const Declaration &d) {
          return !d.alias.empty() && is_named(full_name(d), name) && last(d.alias) != last(name);
        });
        if (alias == all.end())
          break;
        name = alias->alias;
      }
      return name;
    }

    auto print_comment(const Declaration &d, StringRef before) -> void
    {
      SmallVector<StringRef> lines;
      StringRef(d.comment).split(lines, '\n', -1, false);
      for (const StringRef l : lines)
        outs() << before << l << "\n";
    }

    auto place_of(const Declaration &d) -> std::string
    {
      if (fs::path(d.file).is_absolute())
        return fs::path(d.file).lexically_proximate(fs::current_path()).generic_string() + ":" + std::to_string(d.line);
      const std::string root = fs::path(library_dir()).lexically_proximate(fs::current_path()).generic_string();
      // A path through many folders above is harder to read than a whole one.
      return (StringRef(root).starts_with("../../..") ? fs::path(library_dir()).generic_string() : root) + "/" +
             d.file + ":" + std::to_string(d.line);
    }

    // Lines that use it, from the tests of the library: they compile, and are known to work.
    auto examples(StringRef scope, StringRef name) -> std::vector<std::string>
    {
      std::vector<std::pair<int, std::string>> found;
      std::set<std::string> seen;
      std::error_code failed;
      const std::string owner = scope.rsplit("::").second.str();
      std::string file_words; // BasicString is tested in string_test.cpp.
      for (const char c : StringRef(owner).starts_with("Basic") ? StringRef(owner).drop_front(5) : StringRef(owner))
        file_words += toLower(c);
      for (const auto &e : fs::recursive_directory_iterator(fs::path(library_dir()) / "tests/cpp", failed))
      {
        if (!e.is_regular_file())
          continue;
        const std::string text = read(e.path().string()).value_or("");
        std::string stem;
        for (const char c : e.path().stem().string())
          if (c != '_')
            stem += toLower(c);
        const bool own = !file_words.empty() && StringRef(stem).contains(file_words);
        SmallVector<StringRef> lines;
        StringRef(text).split(lines, '\n');
        for (const StringRef raw : lines)
        {
          const StringRef l = raw.trim();
          const size_t at = l.find((name + "(").str());
          if (at == StringRef::npos || at == 0 || l.size() > 110 || l.starts_with("//") ||
              l.starts_with("return check") || l.contains("->") || l.contains("add_test") ||
              !(l[at - 1] == '.' || l[at - 1] == ':' || l[at - 1] == ' '))
            continue;
          if (l.ends_with(";") && seen.insert(l.str()).second)
            found.emplace_back((own ? 0 : 1000) + static_cast<int>(l.size()), l.str());
        }
      }
      std::sort(found.begin(), found.end());
      std::vector<std::string> best;
      // Only from the tests of this class if there are any: other classes have functions of the same name.
      for (const auto &[score, line] : found)
        if (best.size() < 2 && score < 1000)
          best.push_back(line);
      return best;
    }

    auto print_library(StringRef asked) -> bool
    {
      std::string name = asked.str();
      const auto &all = declarations();
      std::vector<const Declaration *> found;
      const auto look = [&](StringRef wanted) {
        for (const Declaration &d : all)
          if (is_named(full_name(d), wanted))
            found.push_back(&d);
      };
      look(name);
      // A constructor has the name of its class, and is one of its members.
      erase_if(found, [&](const Declaration *d) {
        return any_of(found, [&](const Declaration *c) { return c->is_class && full_name(*c) == d->scope; });
      });
      // `using containers::String;` only says where else it is.
      const auto again = [](const Declaration *d) {
        return StringRef(d->text).starts_with("using ") && d->alias.empty();
      };
      if (!all_of(found, again))
        erase_if(found, again);
      if (const auto [owner, member] = asked.rsplit("::"); found.empty() && !member.empty())
      {
        // String::size is BasicString::size.
        name = resolve(owner.str()) + "::" + member.str();
        look(name);
      }
      if (found.empty())
        return false;

      std::set<std::string> said;
      std::string scope;
      for (const Declaration *d : found)
      {
        if (!said.insert(d->text + d->comment).second)
          continue;
        if (d->scope != scope || d == found.front())
          outs() << paint(Color::Bold, full_name(*d)) << "  " << paint(Color::Dim, place_of(*d)) << "\n";
        scope = d->scope;
        print_comment(*d, "  // ");
        outs() << "  " << paint(Color::Cyan, d->text) << "\n";
      }
      const std::string owner = resolve(name);
      std::set<std::string> classes;
      for (const Declaration &c : all)
      {
        const std::string whole = full_name(c);
        if (!c.is_class || !is_named(whole, owner) || !classes.insert(whole + c.text).second)
          continue;
        if (!said.count(c.text + c.comment))
        {
          outs() << "\n" << paint(Color::Bold, whole) << "  " << paint(Color::Dim, place_of(c)) << "\n";
          print_comment(c, "  // ");
          outs() << "  " << paint(Color::Cyan, c.text) << "\n";
        }
      }
      // Its members, in the order of the source. Their comments are one question away.
      bool first = true;
      for (const Declaration &m : all)
      {
        if (m.is_class || !any_of(all, [&](const Declaration &c) {
              return c.is_class && is_named(full_name(c), owner) && full_name(c) == m.scope;
            }))
          continue;
        static const std::set<StringRef> dull = {"value_type",     "size_type",        "difference_type",
                                                 "reference",      "const_reference",  "pointer",
                                                 "const_pointer",  "iterator",         "const_iterator",
                                                 "allocator_type", "reverse_iterator", "const_reverse_iterator"};
        if (dull.count(m.name) || StringRef(m.name).starts_with("~") || !said.insert(m.scope + m.text).second)
          continue;
        if (first)
          outs() << "\nMembers. 'auxid help " << asked << "::<name>' says more about one:\n";
        first = false;
        StringRef text = m.text;
        text.consume_front("[[nodiscard]] ");
        outs() << "  " << text << "\n";
      }
      if (first && found.front()->alias.empty())
        if (const auto lines = examples(found.front()->scope, found.front()->name); !lines.empty())
        {
          outs() << "\nIn the tests of Auxid:\n";
          for (const std::string &l : lines)
            outs() << "  " << l << "\n";
        }
      return true;
    }

    // What has the word somewhere in its name.
    auto similar(StringRef asked) -> std::vector<std::string>
    {
      std::set<std::string> names;
      const std::string wanted = asked.rsplit("::").second.empty() ? asked.str() : asked.rsplit("::").second.str();
      for (const Declaration &d : declarations())
        if (StringRef(d.name).contains_insensitive(wanted))
        {
          StringRef full = d.scope;
          full.consume_front("au::");
          full.consume_front("containers::");
          names.insert((full == "au" || full.empty() || full == "containers" ? "" : full.str() + "::") + d.name);
        }
      return {names.begin(), names.end()};
    }

    auto print_list(const char *what, const std::vector<std::string> &names) -> void
    {
      constexpr size_t MOST = 30;
      if (names.empty())
        return;
      outs() << what << "\n";
      for (size_t i = 0; i < names.size() && i < MOST; ++i)
        outs() << "  auxid help " << names[i] << "\n";
      if (names.size() > MOST)
        outs() << "  and " << names.size() - MOST << " more\n";
    }

    // ---- Pages for `man`

    // Only what the docs use: titles, paragraphs, lists, tables and code.
    auto man_page(const std::string &name, StringRef what, StringRef text) -> std::string
    {
      std::string out = ".TH " + StringRef(name).upper() + " 1 \"\" \"auxid " AUXID_VERSION "\"\n.SH NAME\n" + name +
                        " \\- " + what.str() + "\n";
      const auto plain = [](StringRef l) {
        std::string s;
        for (size_t i = 0; i < l.size(); ++i)
        {
          if (l[i] == '`' || (l[i] == '*' && i + 1 < l.size() && l[i + 1] == '*'))
          {
            i += l[i] == '*';
            continue;
          }
          // [text](link) is only the text.
          if (l[i] == '[')
            if (const size_t end = l.find("](", i); end != StringRef::npos)
              if (const size_t close = l.find(')', end); close != StringRef::npos)
              {
                s += l.slice(i + 1, end);
                i = close;
                continue;
              }
          s += l[i];
        }
        std::string safe;
        for (const char c : s)
          safe += c == '\\' ? std::string("\\e") : c == '-' ? std::string("\\-") : std::string(1, c);
        return (StringRef(safe).starts_with(".") || StringRef(safe).starts_with("'") ? "\\&" : "") + safe;
      };
      SmallVector<StringRef> lines;
      text.split(lines, '\n');
      bool code = false;
      for (const StringRef l : lines)
      {
        if (l.ltrim().starts_with("```"))
        {
          code = !code;
          out += code ? ".PP\n.RS 4\n.nf\n" : ".fi\n.RE\n";
          continue;
        }
        if (code)
        {
          std::string safe;
          for (const char c : l)
            safe += c == '\\' ? std::string("\\e") : c == '-' ? std::string("\\-") : std::string(1, c);
          out += "\\&" + safe + "\n";
          continue;
        }
        const size_t level = l.take_while([](char c) { return c == '#'; }).size();
        StringRef rest = l;
        if (level > 0 && l.drop_front(level).starts_with(" "))
          out += (level <= 2 ? ".SH \"" : ".SS \"") + plain(l.drop_front(level).trim()) + "\"\n";
        else if (l.trim().empty())
          out += ".PP\n";
        else if (rest = l.ltrim(); rest.consume_front("- ") || rest.consume_front("* "))
          out += ".IP \\(bu 2\n" + plain(rest) + "\n";
        else if (l.starts_with("|"))
        {
          if (l.find_first_not_of("|-: ") == StringRef::npos)
            continue;
          SmallVector<StringRef> cells;
          l.trim().trim('|').split(cells, " | ");
          out += ".TP\n" + plain(cells[0].trim()) + "\n";
          for (size_t i = 1; i < cells.size(); ++i)
            out += plain(cells[i].trim()) + "\n";
          if (cells.size() == 1)
            out += "\\&\n";
        }
        else
          out += plain(l) + "\n";
      }
      return out;
    }

    auto write_man(const std::string &dir) -> int
    {
      for (const Guide &g : GUIDES)
        if (*g.program)
          if (const auto s = find_if(sections(), [&](const Section &x) { return x.guide == g.name; });
              s == sections().end() ||
              !write(fs::path(dir) / (std::string(g.program) + ".1"), man_page(g.program, g.what, s->all)))
            return fail("cannot write to " + dir);
      return 0;
    }
  } // namespace

  auto help(const Args &given) -> int
  {
    const std::string asked = join(given, " ");
    if (StringRef(asked).starts_with("--man="))
      return write_man(StringRef(asked).drop_front(6).str());
    if (sections().empty() || declarations().empty())
      return fail("the docs are missing. Install auxid again");
    if (asked == "topics")
    {
      for (const Guide &g : GUIDES)
      {
        outs() << paint(Color::Bold, g.name) << ": " << g.what << "\n";
        for (const Section &s : sections())
          if (s.guide == g.name && s.level > 1)
            outs() << std::string(s.level * 2 - 2, ' ') << s.title << "\n";
      }
      return 0;
    }
    const std::string wanted = simple(asked);

    if (const av::Rule *r = av::find_rule(asked))
    {
      outs() << paint(Color::Bold, r->name) << ", a rule of the validator\n  " << r->why << "\n  Fix: " << r->fix
             << "\n";
      return 0;
    }
    if (print_package(asked))
    {
      // What it has, one line for each. Functions of classes are one question away.
      std::string why;
      const auto p = read_project(why);
      const std::string dir = p ? code_of_package(*p, asked) : "";
      std::set<std::string> said;
      for (const Declaration &d : declarations())
        if (!dir.empty() && StringRef(fs::path(d.file).generic_string()).starts_with(dir) &&
            !any_of(declarations(), [&](const Declaration &c) { return c.is_class && full_name(c) == d.scope; }) &&
            said.insert(d.scope + d.text).second)
          outs() << (said.size() == 1 ? "\nWhat it has. 'auxid help <name>' says more about one:\n" : "") << "  "
                 << paint(Color::Dim, d.scope + ":") << " " << d.text << "\n";
      return 0;
    }
    if (print_library(asked))
      return 0;
    for (const Guide &g : GUIDES)
      if (asked == g.name)
      {
        // The long ones are only an introduction and what else there is.
        const auto s = find_if(sections(), [&](const Section &x) { return x.guide == g.name; });
        if (s == sections().end())
          break;
        if (StringRef(s->all).count('\n') < 150)
        {
          print_text(s->all);
          return 0;
        }
        print_text(s->text);
        outs() << "\nSections. 'auxid help <title>' prints one:\n";
        for (const Section &x : sections())
          if (x.guide == g.name && x.level > 1)
            outs() << std::string(x.level * 2 - 2, ' ') << x.title << "\n";
        return 0;
      }
    std::vector<const Section *> exact;
    std::vector<const Section *> some;
    for (const Section &s : sections())
    {
      const std::string title = simple(s.title);
      if (title == wanted)
        exact.push_back(&s);
      else if (has_words(title, wanted) || has_words(s.guide + " " + title, wanted))
        some.push_back(&s);
    }
    if (exact.empty() && some.size() == 1)
      exact = some;
    for (const Section *s : exact)
    {
      outs() << paint(Color::Dim, "From the guide '" + s->guide + "':") << "\n";
      print_text(s->all);
    }
    if (!exact.empty())
      return 0;

    std::vector<std::string> titles;
    for (const Section *s : some)
      titles.push_back("\"" + s->guide + " " + simple(s->title) + "\"");
    if (titles.empty()) // The words may only be in the text.
      for (const Section &s : sections())
        if (!wanted.empty() && has_words(simple(s.text), wanted))
          titles.push_back("\"" + s.guide + " " + simple(s.title) + "\"");
    const std::vector<std::string> names =
        asked.find(' ') == std::string::npos ? similar(asked) : std::vector<std::string>();
    if (titles.empty() && names.empty())
      return fail("there is nothing about '" + asked + "'. 'auxid help topics' lists what there is");
    print_list("In the docs:", titles);
    print_list("In the library:", names);
    return 0;
  }
} // namespace cli
