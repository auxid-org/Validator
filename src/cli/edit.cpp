// auxid: replaces functions and renames things, and checks what came out.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// The validator says where names are declared and used, because it reads the project like a compiler. Here, only text
// changes. A rename is checked by asking again afterwards: every changed place has to mean the renamed thing, and
// nothing else may.

#include "edit.hpp"

#include "build.hpp"
#include "database.hpp"
#include "paint.hpp"
#include "system.hpp"

#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallString.h>
#include <llvm/ADT/StringExtras.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/JSON.h>
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/Process.h>
#include <llvm/Support/Program.h>
#include <llvm/Support/ThreadPool.h>
#include <llvm/Support/raw_ostream.h>

#include <algorithm>
#include <map>
#include <set>
#include <tuple>
#include <utility>

using namespace llvm;
namespace fs = std::filesystem;
using av::Color, av::paint;

namespace
{
  using cli::Args, cli::Project, cli::fail, cli::read;

  constexpr const char *USAGE =
      "usage: auxid edit show <name>               print a function or class by its name, such as String::append\n"
      "       auxid edit uses <name>               list every place that uses it\n"
      "       auxid edit replace <name> < new.txt  replace the whole definition. Or --file=new.txt\n"
      "       auxid edit rename <name> <new name>  change it everywhere, with its overloads and overrides\n"
      "       auxid edit undo                      take the last edit back\n\n"
      "Of several overloads, name one with its parameters, as in \"String::append(char)\". Afterwards, the project\n"
      "is compiled and the changed files are validated.\n";

  constexpr StringRef CODE[] = {".cpp", ".cc",  ".cxx", ".ixx", ".cppm", ".c",
                                ".h",   ".hpp", ".hh",  ".hxx", ".inl",  ".ipp"};

  // ---- What the validator knows

  struct Symbol
  {
    std::string name;
    std::string kind;
    std::string params;
    std::set<std::string> overrides;
  };

  struct Place
  {
    std::string file;
    size_t offset = 0;
    size_t line = 0;

    auto operator<=>(const Place &) const = default;
  };

  struct Extent
  {
    std::string file;
    size_t begin = 0;
    size_t end = 0;
    size_t line = 0;
    std::string symbol;
    bool definition = false;

    auto operator<=>(const Extent &) const = default;
  };

  struct Names
  {
    std::map<std::string, Symbol> symbols;
    std::map<Place, std::set<std::string>> places;
    std::map<Place, std::set<std::string>> hidden; // Uses whose name a macro puts together.
    std::set<Extent> extents;
    std::set<Extent> parts; // What they use. The symbol is the one that uses it.
    std::set<std::pair<std::string, std::string>> means;
    std::map<std::string, std::set<std::string>> files; // By the compiled file.
  };

  auto add(Names &all, const std::string &text) -> bool
  {
    auto parsed = json::parse(text);
    if (!parsed)
    {
      consumeError(parsed.takeError());
      return false;
    }
    const json::Object *o = parsed->getAsObject();
    if (!o)
      return false;
    const auto list = [](const json::Object &from, const char *name) -> const json::Array & {
      static const json::Array none;
      const json::Array *a = from.getArray(name);
      return a ? *a : none;
    };
    const auto text_of = [](const json::Object &from, const char *name) {
      return from.getString(name).value_or("").str();
    };
    const auto number = [](const json::Object &from, const char *name) {
      return static_cast<size_t>(from.getInteger(name).value_or(0));
    };
    for (const json::Value &v : list(*o, "symbols"))
    {
      const json::Object &s = *v.getAsObject();
      Symbol &to = all.symbols[text_of(s, "id")];
      to.name = text_of(s, "name");
      to.kind = text_of(s, "kind");
      to.params = text_of(s, "params");
      for (const json::Value &b : list(s, "overrides"))
        to.overrides.insert(b.getAsString().value_or("").str());
    }
    for (const json::Value &v : list(*o, "places"))
    {
      const json::Object &p = *v.getAsObject();
      all.places[{text_of(p, "file"), number(p, "offset"), number(p, "line")}].insert(text_of(p, "symbol"));
    }
    for (const json::Value &v : list(*o, "hidden"))
    {
      const json::Object &p = *v.getAsObject();
      all.hidden[{text_of(p, "file"), number(p, "offset"), number(p, "line")}].insert(text_of(p, "symbol"));
    }
    for (const auto &[name, to] : {std::pair("extents", &all.extents), std::pair("parts", &all.parts)})
      for (const json::Value &v : list(*o, name))
      {
        const json::Object &e = *v.getAsObject();
        to->insert({text_of(e, "file"), number(e, "begin"), number(e, "end"), number(e, "line"), text_of(e, "symbol"),
                    e.getBoolean("definition").value_or(false)});
      }
    for (const json::Value &v : list(*o, "means"))
      if (const json::Array &pair = *v.getAsArray(); pair.size() == 2)
        all.means.emplace(pair[0].getAsString().value_or("").str(), pair[1].getAsString().value_or("").str());
    if (const json::Object *files = o->getObject("files"))
      for (const auto &[compiled, seen] : *files)
        for (const json::Value &f : *seen.getAsArray())
          all.files[compiled.str()].insert(f.getAsString().value_or("").str());
    return true;
  }

  // Everything with this name in these compiled files. Nothing if one of them cannot be read, and Clang says why.
  auto find_names(const std::string &validator, const Project &p, const std::string &name,
                  const std::vector<std::string> &files, bool broken) -> std::optional<Names>
  {
    const size_t cores = hardware_concurrency().compute_thread_count();
    const size_t parts = std::clamp<size_t>((files.size() + 2) / 3, 1, std::min<size_t>(cores, 16));
    av::Progress progress;
    progress.show("reading " + std::to_string(files.size()) + (files.size() == 1 ? " file" : " files"));
    std::vector<SmallString<128>> logs(parts * 2);
    for (SmallString<128> &l : logs)
      if (sys::fs::createTemporaryFile("auxid-edit", "json", l))
        return std::nullopt;
    std::vector<int> codes(parts, -1);
    {
      DefaultThreadPool pool(hardware_concurrency(static_cast<unsigned>(parts)));
      for (size_t i = 0; i < parts; ++i)
        pool.async([&, i] {
          Args args = {validator, "names", "--name=" + name, "-p=" + p.build,
                       "--keep-modules=" + p.build + "/auxid-modules"};
          if (broken)
            args.push_back("--broken");
          for (const std::string &e : p.exclude)
            args.push_back("--exclude=" + e);
          for (size_t f = i; f < files.size(); f += parts)
            args.push_back(files[f]);
          const std::vector<StringRef> refs(args.begin(), args.end());
          codes[i] = sys::ExecuteAndWait(validator, refs, std::nullopt, {StringRef(), logs[i * 2], logs[i * 2 + 1]});
        });
      pool.wait();
    }
    progress.clear();
    std::optional<Names> all = Names();
    for (size_t i = 0; i < parts; ++i)
      if (all && (codes[i] != 0 || !add(*all, read(logs[i * 2].str().str()).value_or(""))))
      {
        errs() << read(logs[i * 2 + 1].str().str()).value_or("");
        all.reset();
      }
    for (const SmallString<128> &l : logs)
      sys::fs::remove(l);
    return all;
  }

  // ---- Text

  auto is_word(char c) -> bool
  {
    return isAlnum(c) || c == '_';
  }

  // Where the text has this as a whole word.
  auto find_words(StringRef text, StringRef word) -> std::vector<size_t>
  {
    std::vector<size_t> all;
    for (size_t at = text.find(word); at != StringRef::npos; at = text.find(word, at + word.size()))
      if ((at == 0 || !is_word(text[at - 1])) && (at + word.size() == text.size() || !is_word(text[at + word.size()])))
        all.push_back(at);
    return all;
  }

  auto line_at(StringRef text, size_t offset) -> StringRef
  {
    const size_t before = text.rfind('\n', offset); // Looks in front of it, unlike std::string.
    const size_t from = before == StringRef::npos ? 0 : before + 1;
    return text.slice(from, text.find('\n', offset)).trim();
  }

  auto shortened(StringRef line) -> std::string
  {
    return line.size() > 160 ? line.take_front(157).str() + "..." : line.str();
  }

  // Without comments, strings and characters.
  auto only_code(StringRef text) -> std::string
  {
    std::string out;
    for (size_t i = 0; i < text.size();)
    {
      const StringRef rest = text.substr(i);
      if (rest.starts_with("//"))
        i = std::min(text.size(), text.find('\n', i));
      else if (rest.starts_with("/*"))
        i = text.find("*/", i + 2) == StringRef::npos ? text.size() : text.find("*/", i + 2) + 2;
      else if (rest.starts_with("R\"") && rest.contains('('))
      {
        const std::string end = ")" + rest.slice(2, rest.find('(')).str() + "\"";
        const size_t to = rest.find(end);
        i = to == StringRef::npos ? text.size() : i + to + end.size();
        out += "\"\"";
      }
      else if (rest[0] == '"' || (rest[0] == '\'' && (i == 0 || !isAlnum(text[i - 1]))))
      {
        const char quote = rest[0];
        for (++i; i < text.size() && text[i] != quote; ++i)
          if (text[i] == '\\')
            ++i;
        ++i;
        out += "\"\"";
      }
      else
        out += text[i++];
    }
    return out;
  }

  // Whether every bracket in it is closed again.
  auto is_balanced(StringRef text) -> bool
  {
    std::string open;
    for (const char c : only_code(text))
      if (c == '(' || c == '[' || c == '{')
        open += c == '(' ? ')' : c == '[' ? ']' : '}';
      else if (c == ')' || c == ']' || c == '}')
      {
        if (open.empty() || open.back() != c)
          return false;
        open.pop_back();
      }
    return open.empty();
  }

  auto indent_of(StringRef line) -> size_t
  {
    return line.size() - line.ltrim(' ').size();
  }

  // Moves all lines to the right if the first one is written further left than the old text.
  auto indented(StringRef text, size_t wanted) -> std::string
  {
    text = text.rtrim();
    while (text.contains('\n') && text.split('\n').first.trim().empty())
      text = text.split('\n').second;
    const size_t own = indent_of(text);
    SmallVector<StringRef> lines;
    text.split(lines, '\n');
    std::string out;
    for (size_t i = 0; i < lines.size(); ++i)
    {
      const StringRef l = lines[i].rtrim('\r');
      if (i != 0)
        out += "\n";
      if (l.trim().empty())
        continue;
      if (l.starts_with("#"))
        out += l;
      else if (wanted >= own)
        out += std::string(i == 0 ? 0 : wanted - own, ' ') + (i == 0 ? l.ltrim(' ') : l).str();
      else
        out += l.drop_front(std::min(i == 0 ? own : own - wanted, indent_of(l)));
    }
    return out;
  }

  // ---- What was asked for

  struct Wanted
  {
    std::string name;    // Without the arguments of templates, and without a leading ::.
    std::string params;  // Without spaces. Empty if none were given.
    bool parens = false; // Whether they were.
  };

  auto without_spaces(StringRef text) -> std::string
  {
    std::string out;
    for (const char c : text)
      if (!isSpace(c))
        out += c;
    return out;
  }

  auto parse_name(StringRef text) -> Wanted
  {
    Wanted w;
    text = text.trim();
    const size_t paren = text.find('(');
    if (paren != StringRef::npos)
    {
      w.parens = true;
      w.params = without_spaces(text.substr(paren));
      text = text.take_front(paren).rtrim();
    }
    int depth = 0;
    for (const char c : text)
    {
      depth += c == '<' ? 1 : 0;
      if (depth == 0)
        w.name += c;
      depth -= c == '>' ? 1 : 0;
    }
    if (StringRef(w.name).starts_with("::"))
      w.name.erase(0, 2);
    return w;
  }

  auto last_of(StringRef name) -> StringRef
  {
    const size_t at = name.rfind("::");
    return at == StringRef::npos ? name : name.substr(at + 2);
  }

  auto ends_with_name(StringRef name, StringRef end) -> bool
  {
    return name == end || name.ends_with(("::" + end).str());
  }

  // The symbols that this can mean. Empty if there are none.
  auto choose(const Names &names, const Wanted &w) -> std::set<std::string>
  {
    const auto matches = [&](StringRef wanted) {
      std::set<std::string> all;
      for (const auto &[id, s] : names.symbols)
      {
        // `Vec` is the class. `Vec::Vec` are its constructors.
        if (s.kind == "special" && !wanted.contains("::"))
          continue;
        if (ends_with_name(s.name, wanted) &&
            (!w.parens || w.params == without_spaces(s.params) || w.params + "const" == without_spaces(s.params)))
          all.insert(id);
      }
      // A name with everything in front means only that one, not the same name inside of another namespace.
      std::set<std::string> exact;
      for (const std::string &id : all)
        if (names.symbols.at(id).name == wanted)
          exact.insert(id);
      return exact.empty() ? all : exact;
    };
    std::set<std::string> all = matches(w.name);
    if (!all.empty() || !StringRef(w.name).contains("::"))
      return all;
    const StringRef owner = StringRef(w.name).drop_back(last_of(w.name).size() + 2);
    for (const auto &[from, to] : names.means)
      if (last_of(owner) == from)
        for (const std::string &id : matches(to + "::" + last_of(w.name).str()))
          all.insert(id);
    return all;
  }

  // ---- The command

  struct Changed
  {
    std::string file;
    std::string before;
    std::string after;
  };

  class Edit
  {
public:
    Edit(Project &p, std::string validator, const std::function<int(Project &, const Args &)> &validate)
        : m_project(p), m_validator(std::move(validator)), m_validate(validate)
    {
      m_directory = p.build;
      m_state = (p.build.empty() ? std::string("out/auxid") : p.build) + "/auxid-edit.json";
    }

    auto show(const std::string &name) -> int
    {
      const Wanted w = parse_name(name);
      if (!find(w, false))
        return 2;
      const std::vector<Extent> all = texts();
      if (all.empty())
        return nothing_to_replace(w);
      if (all.size() > 3)
        return ambiguous(w, all);
      for (const Extent &e : all)
        outs() << paint(Color::Bold, e.file + ":" + std::to_string(e.line)) << "\n" << text_of(e) << "\n";
      print_parts();
      return 0;
    }

    auto uses(const std::string &name) -> int
    {
      const Wanted w = parse_name(name);
      if (!find(w, true) || !one_name(w))
        return 2;
      std::vector<Place> all;
      for (const auto &[place, symbols] : m_names.places)
        if (any_of(symbols, [&](const std::string &s) { return m_chosen.count(s) != 0; }))
          all.push_back(place);
      print_places(all, 0);
      outs() << count(all.size(), "place") << " in " << count(files_of(all).size(), "file") << "\n";
      return 0;
    }

    auto replace(const std::string &name, const std::string &text) -> int
    {
      const Wanted w = parse_name(name);
      if (find_words(only_code(text), last_of(w.name).ltrim('~')).empty())
        return fail("nothing was changed: the new text does not define '" + last_of(w.name) +
                    "'. It has to be the whole function, as 'auxid edit show' prints it");
      if (!is_balanced(text))
        return fail("nothing was changed: the brackets in the new text do not match");
      if (!find(w, false))
        return 2;
      std::vector<Extent> all = texts();
      if (all.empty())
        return nothing_to_replace(w);
      if (all.size() > 1)
        return ambiguous(w, all);
      const Extent &e = all.front();
      if (!is_ours(e.file))
        return fail("nothing was changed: " + e.file + " belongs to another library");
      const std::string old = text_of(e);
      if (!is_balanced(old))
        return fail("nothing was changed: the end of the old function is not clear, because the code around it does "
                    "not compile. Edit " +
                    e.file + ":" + Twine(e.line) + " by hand");
      const std::string before = *read(e.file);
      const size_t line = e.begin == 0 ? StringRef::npos : before.rfind('\n', e.begin - 1);
      const size_t start = line == std::string::npos ? 0 : line + 1;
      const std::string after =
          before.substr(0, e.begin) + indented(text, indent_of(StringRef(before).substr(start))) + before.substr(e.end);
      if (after == before)
      {
        outs() << "it is the same as before, so nothing was changed\n";
        return 0;
      }
      if (!write_all({{e.file, before, after}}))
        return 2;
      outs() << "replaced " << m_names.symbols.at(e.symbol).name << " in " << e.file << ":" << e.line << "\n";
      const int code = check({e.file});
      say_tests(last_of(w.name).ltrim('~'));
      return code;
    }

    auto rename(const std::string &name, const std::string &to) -> int
    {
      const Wanted w = parse_name(name);
      const std::string fresh = last_of(parse_name(to).name).str();
      const std::string old = last_of(w.name).str();
      if (fresh.empty() || isDigit(fresh[0]) || !all_of(fresh, is_word))
        return fail("'" + to + "' cannot be a name");
      if (fresh == old)
        return fail("that is its name already");
      if (StringRef(old).starts_with("~") || StringRef(old).starts_with("operator"))
        return fail("this has no name of its own. Name the class instead");
      if (!find(w, true) || !one_name(w))
        return 2;
      if (m_names.symbols.at(*m_chosen.begin()).kind == "special")
        return fail("constructors have the name of their class. Name the class instead");
      add_overrides();
      if (!may_rename())
        return 2;

      std::map<std::string, std::vector<Place>> files;
      for (const auto &[place, symbols] : m_names.places)
        if (any_of(symbols, [&](const std::string &s) { return m_chosen.count(s) != 0; }))
          files[place.file].push_back(place);
      std::vector<Changed> changes;
      std::set<std::pair<std::string, size_t>> expected; // Where the new name is.
      std::vector<Place> shown;
      for (const auto &[file, places] : files)
      {
        const auto before = read(file);
        if (!before)
          return fail("nothing was changed: cannot read " + file);
        std::string after;
        size_t done = 0;
        for (const Place &p : places)
        {
          if (StringRef(*before).substr(p.offset, old.size()) != old)
            return fail("nothing was changed: " + file + " was edited in the meantime");
          after += before->substr(done, p.offset - done);
          expected.emplace(file, after.size());
          shown.push_back({file, after.size(), p.line});
          after += fresh;
          done = p.offset + old.size();
        }
        after += before->substr(done);
        changes.push_back({file, *before, after});
      }
      const size_t uses = expected.size();
      std::set<std::string> new_names;
      for (const std::string &id : m_chosen)
      {
        const std::string &full = m_names.symbols.at(id).name;
        new_names.insert(full.substr(0, full.size() - old.size()) + fresh);
      }
      const std::vector<Place> left = same_word(old);
      if (!write_all(changes))
        return 2;
      outs() << "changed " << count(uses, "place") << " in " << count(files.size(), "file") << ":\n";
      print_places(shown, 60);
      if (!left.empty())
        outs() << "not changed, the same word in comments, text, or code that is not compiled or used here:\n";
      for (size_t i = 0; i < std::min<size_t>(left.size(), 10); ++i)
      {
        const std::string text = read(left[i].file).value_or("");
        size_t at = 0; // Lines keep their numbers, but not their places.
        for (size_t line = 1; line < left[i].line && at != std::string::npos; ++line)
          at = text.find('\n', at) == std::string::npos ? std::string::npos : text.find('\n', at) + 1;
        outs() << "  " << left[i].file << ":" << left[i].line << ": "
               << (at == std::string::npos ? "" : shortened(line_at(text, at))) << "\n";
      }
      if (left.size() > 10)
        outs() << "  and " << count(left.size() - 10, "more line") << "\n";
      Args names;
      for (const Changed &c : changes)
        names.push_back(c.file);
      const int code = check(names);
      return code == 0 || m_built ? std::max(code, compare_meaning(fresh, new_names, expected)) : code;
    }

    auto undo() -> int
    {
      const auto text = read(m_state);
      auto parsed = json::parse(text.value_or("[]"));
      json::Array *all = parsed ? parsed->getAsArray() : nullptr;
      if (!parsed)
        consumeError(parsed.takeError());
      if (!all || all->empty())
        return fail("there is no edit to take back");
      const json::Array files = *all->back().getAsArray();
      for (const json::Value &v : files)
      {
        const json::Object &f = *v.getAsObject();
        const std::string file = f.getString("file")->str();
        if (read(file) != f.getString("after")->str())
          return fail("nothing was changed: " + file + " was edited after that, and this would be lost");
      }
      for (const json::Value &v : files)
      {
        const json::Object &f = *v.getAsObject();
        const std::string file = f.getString("file")->str();
        if (!cli::write(file, *f.getString("before")))
          return fail("cannot write " + file);
        outs() << "took back the changes in " << file << "\n";
      }
      all->pop_back();
      std::string rest;
      raw_string_ostream(rest) << *parsed;
      return cli::write(m_state, rest) ? 0 : fail("cannot write " + m_state);
    }

private:
    Project &m_project;
    std::string m_validator;
    const std::function<int(Project &, const Args &)> &m_validate;
    std::string m_directory; // From the project file. prepare() fills it in, and then does not compile again.
    std::string m_state;
    Names m_names;
    std::set<std::string> m_chosen;
    bool m_built = false;

    // What the shown functions use: all of it if it is short, and otherwise how it begins.
    auto print_parts() const -> void
    {
      std::set<std::pair<std::string, size_t>> seen;
      bool first = true;
      for (const Extent &e : m_names.parts)
      {
        if (!m_chosen.count(e.symbol) || !is_ours(e.file) || !seen.emplace(e.file, e.begin).second)
          continue;
        if (seen.size() > 30)
          break;
        if (std::exchange(first, false))
          outs() << paint(Color::Bold, "it uses:") << "\n";
        const std::string text = text_of(e);
        SmallVector<StringRef> lines;
        StringRef(text).split(lines, '\n');
        size_t most = lines.size();
        if (most > 8)
        {
          const size_t body = static_cast<size_t>(
              find_if(lines, [](StringRef l) { return l.trim() == "{" || l.ends_with("{"); }) - lines.begin());
          most = std::clamp<size_t>(body, 1, 4);
        }
        outs() << e.file << ":" << e.line << ":" << (most == 1 ? " " : "\n");
        for (size_t i = 0; i < most; ++i)
          outs() << (most == 1 ? lines[i].trim() : lines[i]) << (i + 1 == most && most < lines.size() ? " ..." : "")
                 << "\n";
      }
    }

    static auto count(size_t n, const char *what) -> std::string
    {
      return std::to_string(n) + " " + what + (n == 1 ? "" : "s");
    }

    static auto files_of(const std::vector<Place> &places) -> std::set<std::string>
    {
      std::set<std::string> all;
      for (const Place &p : places)
        all.insert(p.file);
      return all;
    }

    // Whether a file belongs to the project, and not to a library or the build.
    auto is_ours(StringRef file) const -> bool
    {
      return !file.starts_with("/") && !file.starts_with("..") && !(file.size() > 1 && file[1] == ':') &&
             !file.starts_with(av::shorten(m_project.build) + "/") && !av::is_in(file, m_project.exclude) &&
             !av::is_in(file, m_project.believe);
    }

    auto text_of(const Extent &e) const -> std::string
    {
      const std::string text = read(e.file).value_or("");
      const size_t line = e.begin == 0 ? std::string::npos : text.rfind('\n', e.begin - 1);
      const size_t start = line == std::string::npos ? 0 : line + 1;
      const std::string space =
          StringRef(text).slice(start, e.begin).trim().empty() ? text.substr(start, e.begin - start) : "";
      return space + text.substr(e.begin, e.end - e.begin);
    }

    // The files that git knows, and those that the compiler read.
    auto project_files() const -> std::set<std::string>
    {
      std::set<std::string> all;
      const std::string known = cli::output_of("git", {"ls-files", "--cached", "--others", "--exclude-standard"});
      SmallVector<StringRef> lines;
      StringRef(known).split(lines, '\n', -1, false);
      for (const StringRef l : lines)
        if (is_ours(l))
          all.insert(l.str());
      for (const auto &[_, files] : m_names.files)
        for (const std::string &f : files)
          if (is_ours(f))
            all.insert(f);
      return all;
    }

    auto compiled() const -> std::vector<std::string>
    {
      std::string why;
      std::vector<std::string> all;
      for (const std::string &f : av::compiled_files(m_project.build, why))
        if (const std::string name = av::shorten(f); is_ours(name) && !StringRef(name).ends_with(".c"))
          all.push_back(f);
      return all;
    }

    // Finds the names, and the symbols that are meant. For `everywhere`, the project has to compile, because a use in
    // a file that does not compile would be missed.
    auto find(const Wanted &w, bool everywhere) -> bool
    {
      const std::string last = last_of(w.name).ltrim('~').str();
      if (last.empty())
      {
        fail("'" + w.name + "' is not a name");
        return false;
      }
      const bool builds = cli::prepare(m_project, !everywhere);
      if (!builds && (everywhere || !fs::exists(m_project.build + "/compile_commands.json")))
      {
        if (everywhere)
          fail("nothing was changed");
        else
          cli::prepare(m_project); // Says why.
        return false;
      }
      const std::vector<std::string> all = compiled();
      // A definition can only be where the name is written.
      std::vector<std::string> first;
      std::vector<std::string> rest;
      for (const std::string &f : all)
        (everywhere || !find_words(read(f).value_or(""), last).empty() ? first : rest).push_back(f);
      if (!first.empty())
      {
        auto names = find_names(m_validator, m_project, w.name, first, !builds);
        if (!names)
          return false;
        m_names = std::move(*names);
      }
      m_chosen = choose(m_names, w);
      if (!everywhere && !rest.empty())
      {
        // It can also be in a header that none of these reads.
        std::set<std::string> seen;
        for (const auto &[_, files] : m_names.files)
          seen.insert(files.begin(), files.end());
        const auto missing = [&](const std::string &f) {
          return !seen.count(f) &&
                 is_contained({".h", ".hpp", ".hh", ".hxx", ".inl", ".ipp"}, fs::path(f).extension().string()) &&
                 !find_words(read(f).value_or(""), last).empty();
        };
        if (m_chosen.empty() || any_of(project_files(), missing))
        {
          auto names = find_names(m_validator, m_project, w.name, all, !builds);
          if (!names)
            return false;
          m_names = std::move(*names);
          m_chosen = choose(m_names, w);
        }
      }
      if (!m_chosen.empty())
        return true;
      std::set<std::string> others;
      for (const auto &[_, s] : m_names.symbols)
        others.insert(s.name + s.params);
      fail("there is no '" + w.name + (w.parens ? w.params : "") + "' in the project" +
           (builds ? "" : ", as far as it compiles") + (others.empty() ? "" : ". These have the same last name:"));
      for (const std::string &o : others)
        errs() << "  " << o << "\n";
      return false;
    }

    // The definitions of what is meant, and the declarations of what has none here.
    auto texts() const -> std::vector<Extent>
    {
      std::set<std::string> defined;
      for (const Extent &e : m_names.extents)
        if (e.definition)
          defined.insert(e.symbol);
      std::vector<Extent> all;
      for (const Extent &e : m_names.extents)
        if (m_chosen.count(e.symbol) && (e.definition || !defined.count(e.symbol)))
          all.push_back(e);
      return all;
    }

    auto nothing_to_replace(const Wanted &w) const -> int
    {
      return fail("'" + w.name + "' is not a function or class that is written out. This works only for those");
    }

    auto ambiguous(const Wanted &w, const std::vector<Extent> &all) const -> int
    {
      fail("'" + w.name + "' can be one of these. Give more of the name, or its parameters:");
      for (const Extent &e : all)
        errs() << "  " << m_names.symbols.at(e.symbol).name << m_names.symbols.at(e.symbol).params << "  " << e.file
               << ":" << e.line << "\n";
      return 2;
    }

    // Overloads count as one.
    auto one_name(const Wanted &w) const -> bool
    {
      std::set<std::string> names;
      for (const std::string &id : m_chosen)
        names.insert(m_names.symbols.at(id).name);
      if (names.size() == 1)
        return true;
      fail("'" + w.name + "' can be one of these. Give more of the name:");
      for (const std::string &n : names)
        errs() << "  " << n << "\n";
      return false;
    }

    // A virtual function has the same name in every class.
    auto add_overrides() -> void
    {
      for (bool more = true; more;)
      {
        more = false;
        for (const auto &[id, s] : m_names.symbols)
          for (const std::string &base : s.overrides)
            if (m_chosen.count(id) != m_chosen.count(base))
            {
              m_chosen.insert(id);
              m_chosen.insert(base);
              more = true;
            }
      }
    }

    auto may_rename() const -> bool
    {
      const auto is_chosen = [&](const std::string &s) { return m_chosen.count(s) != 0; };
      for (const std::string &id : m_chosen)
        if (m_names.symbols.at(id).kind == "function" &&
            none_of(m_names.extents, [&](const Extent &e) { return e.symbol == id; }))
        {
          fail("nothing was changed: it overrides " + m_names.symbols.at(id).name +
               ", which is not part of the project");
          return false;
        }
      for (const auto &[place, symbols] : m_names.places)
        if (any_of(symbols, is_chosen))
        {
          const std::string at = place.file + ":" + std::to_string(place.line);
          if (!is_ours(place.file))
          {
            fail("nothing was changed: " + at + " uses it too, and belongs to another library");
            return false;
          }
          for (const std::string &s : symbols)
            if (!is_chosen(s))
            {
              fail("nothing was changed: in a template, " + at + " also means " + m_names.symbols.at(s).name +
                   ". Both need the same name");
              return false;
            }
        }
      for (const auto &[place, symbols] : m_names.hidden)
        if (any_of(symbols, is_chosen))
        {
          fail("nothing was changed: the macro at " + place.file + ":" + Twine(place.line) +
               " puts this name together. Rename it by hand");
          return false;
        }
      return true;
    }

    static auto print_places(const std::vector<Place> &places, size_t most) -> void
    {
      std::map<std::string, std::string> texts;
      std::set<std::pair<std::string, size_t>> lines;
      size_t left = 0;
      for (const Place &p : places)
      {
        if (!lines.emplace(p.file, p.line).second)
          continue;
        if (most != 0 && lines.size() > most)
        {
          ++left;
          continue;
        }
        const auto [at, added] = texts.try_emplace(p.file);
        if (added)
          at->second = read(p.file).value_or("");
        outs() << "  " << p.file << ":" << p.line << ": " << shortened(line_at(at->second, p.offset)) << "\n";
      }
      if (left != 0)
        outs() << "  and " << count(left, "more line") << "\n";
    }

    // The lines with this word where it does not mean anything that the compiler saw: comments, strings, documentation,
    // and code that is not compiled here. That comes first, because it breaks elsewhere.
    auto same_word(const std::string &word) const -> std::vector<Place>
    {
      std::set<std::pair<std::string, size_t>> known;
      for (const auto &[place, _] : m_names.places)
        known.emplace(place.file, place.offset);
      std::vector<Place> code;
      std::vector<Place> texts;
      for (const std::string &file : project_files())
      {
        std::error_code failed;
        if (fs::file_size(file, failed) > (4U << 20) || failed)
          continue;
        const std::string text = read(file).value_or("");
        if (StringRef(text).contains('\0'))
          continue;
        size_t last = 0;
        for (const size_t at : find_words(text, word))
        {
          const size_t line = static_cast<size_t>(StringRef(text).take_front(at).count('\n')) + 1;
          if (line == last || known.count({file, at}))
            continue;
          last = line;
          const size_t start = at == 0 ? std::string::npos : text.rfind('\n', at - 1);
          const StringRef before = StringRef(text).slice(start == std::string::npos ? 0 : start + 1, at);
          const bool is_code = is_contained(CODE, fs::path(file).extension().string()) && !before.contains("//") &&
                               !before.ltrim().starts_with("*") && before.count('"') % 2 == 0;
          (is_code ? code : texts).push_back({file, at, line});
        }
      }
      code.insert(code.end(), texts.begin(), texts.end());
      return code;
    }

    auto write_all(const std::vector<Changed> &changes) -> bool
    {
      auto parsed = json::parse(read(m_state).value_or("[]"));
      json::Array all;
      if (!parsed)
        consumeError(parsed.takeError());
      else if (const json::Array *a = parsed->getAsArray())
        all = *a;
      json::Array files;
      for (const Changed &c : changes)
        files.push_back(json::Object{{"file", c.file}, {"before", c.before}, {"after", c.after}});
      all.push_back(std::move(files));
      if (all.size() > 20)
        all.erase(all.begin());
      std::string text;
      raw_string_ostream(text) << json::Value(std::move(all));
      if (!cli::write(m_state, text)) // First, so that everything can be taken back.
      {
        fail("nothing was changed: cannot write " + m_state);
        return false;
      }
      for (const Changed &c : changes)
        if (!cli::write(c.file, c.after))
        {
          fail("cannot write " + c.file + ". Take the other changes back with 'auxid edit undo'");
          return false;
        }
      return true;
    }

    // Compiles the project, and validates the changed files.
    auto check(const Args &files) -> int
    {
      outs().flush();
      m_project.build = m_directory;
      m_built = cli::prepare(m_project);
      if (!m_built)
      {
        errs() << "The files are changed. Go on editing, or take it back with 'auxid edit undo'\n";
        return 1;
      }
      outs() << "it compiles\n";
      std::set<std::string> chosen;
      for (const std::string &file : files)
      {
        const auto at = find_if(m_names.files, [&](const auto &f) { return f.second.count(file) != 0; });
        if (m_names.files.count(file))
          chosen.insert(file);
        else if (at != m_names.files.end())
          chosen.insert(at->first);
      }
      // In a project that is not checked otherwise, this would only say so for every file.
      if (m_project.profile.empty() || m_project.profile == "legacy")
        erase_if(chosen, [](const std::string &f) {
          return !StringRef(only_code(read(f).value_or(""))).contains("AU_PROFILE(");
        });
      if (chosen.empty())
        return 0;
      Args args = {"--agent", "--limit=10"};
      args.insert(args.end(), chosen.begin(), chosen.end());
      return m_validate(m_project, args);
    }

    // Whether the new name means the renamed thing at every changed place, and at no other. Another function with that
    // name could be a better match, and then the program compiles and does something else.
    auto compare_meaning(const std::string &fresh, const std::set<std::string> &new_names,
                         const std::set<std::pair<std::string, size_t>> &expected) const -> int
    {
      const auto names = find_names(m_validator, m_project, fresh, compiled(), false);
      if (!names)
        return 1;
      size_t good = 0;
      std::vector<Place> wrong;
      for (const auto &[place, symbols] : names->places)
      {
        const bool wanted = expected.count({place.file, place.offset}) != 0;
        const size_t renamed = static_cast<size_t>(
            count_if(symbols, [&](const std::string &s) { return new_names.count(names->symbols.at(s).name) != 0; }));
        if (renamed == (wanted ? symbols.size() : 0))
          good += wanted ? 1 : 0;
        else
          wrong.push_back(place);
      }
      if (wrong.empty() && good == expected.size())
      {
        outs() << "every changed place means the same as before\n";
        return 0;
      }
      outs() << "WRONG: something else is named " << fresh << " already, and these places can mean either:\n";
      print_places(wrong, 20);
      outs() << "Take it back with 'auxid edit undo', and choose another name\n";
      return 1;
    }

    // What compiles can still be wrong, and only a test can tell.
    auto say_tests(StringRef name) const -> void
    {
      std::vector<std::string> tests;
      for (const std::string &file : project_files())
        if (StringRef(file).lower().find("test") != std::string::npos &&
            !find_words(read(file).value_or(""), name).empty())
          tests.push_back(file);
      if (tests.empty())
        outs() << "no test uses the name " << name << ", so nothing has shown that it does the right thing\n";
      else
        outs() << "not run: " << count(tests.size(), "test file") << " with the name " << name << ", such as "
               << tests.front() << ". Run 'auxid test'\n";
    }
  };
} // namespace

namespace cli
{
  auto edit(Project &p, const std::string &validator, const Args &given, const fs::path &from,
            const std::function<int(Project &, const Args &)> &validate) -> int
  {
    Args names;
    std::string file;
    for (const std::string &a : given)
      if (StringRef(a).starts_with("--file="))
        file = a.substr(7);
      else if (a == "--help" || a == "-h")
      {
        outs() << USAGE;
        return 0;
      }
      else if (StringRef(a).starts_with("--") && a != "--agent") // It is always short.
        return fail("there is no option '" + a + "'");
      else if (a != "--agent")
        names.push_back(a);
    const std::string what = names.empty() ? "" : names.front();
    const size_t needed =
        StringSwitch<size_t>(what).Case("undo", 1).Cases({"show", "uses", "replace"}, 2).Case("rename", 3).Default(0);
    if (needed == 0 || names.size() != needed)
    {
      errs() << USAGE;
      return 2;
    }
    Edit e(p, validator, validate);
    if (what == "undo")
      return e.undo();
    if (what == "show")
      return e.show(names[1]);
    if (what == "uses")
      return e.uses(names[1]);
    if (what == "rename")
      return e.rename(names[1], names[2]);
    if (file.empty() && sys::Process::StandardInIsUserInput())
      return fail("give the new text as input, or with --file");
    const std::string path = fs::path(file).is_absolute() ? file : (from / file).string();
    const auto text = file.empty() ? MemoryBuffer::getSTDIN() : MemoryBuffer::getFile(path);
    if (!text)
      return fail(file.empty() ? "cannot read the new text" : "cannot read " + file);
    return e.replace(names[1], (*text)->getBuffer().str());
  }
} // namespace cli
