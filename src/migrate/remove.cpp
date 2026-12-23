// auxid-migrate: takes the annotations of auvld out of a project again.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// The annotations mean nothing to a compiler, so without them it has to make the same machine code. That is not
// taken on trust: every file that has some is compiled both ways, and the results are compared byte by byte. Line
// numbers stay the same for that, because asserts and logs have them in the code.

#include "remove.hpp"

#include "system.hpp"

#include <clang/Basic/SourceManager.h>
#include <clang/Lex/Lexer.h>
#include <llvm/ADT/StringSet.h>
#include <llvm/Support/CommandLine.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/JSON.h>
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/Program.h>
#include <llvm/Support/StringSaver.h>
#include <llvm/Support/ThreadPool.h>
#include <llvm/Support/raw_ostream.h>

#include <algorithm>
#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <set>

using namespace llvm;
namespace fs = std::filesystem;

namespace migrate
{
  namespace
  {
    // ---- What is in a file

    struct Stripped
    {
      std::string text;       // Without annotations.
      std::string same_lines; // The same, but every line is where it was.
      unsigned removed = 0;
      unsigned checks = 0;           // Of those, conditions that could be checked at run time.
      std::vector<std::string> left; // Places that a person has to look at.
      bool uses_auxid = false;       // The library, and not only the annotations.
    };

    // Those that stand before or after something, and those that are statements.
    auto is_mark(StringRef name) -> bool
    {
      static const StringSet<> all = {"AU_LIFETIME",      "AU_IN",         "AU_TRUSTED",        "AU_SEND",
                                      "AU_SYNC",          "AU_NEEDS_SEND", "AU_UNSAFE",         "AU_NEEDS_SYNC",
                                      "AU_NEEDS_TRUSTED", "AU_IMPLICIT",   "AU_NULL_TERMINATED"};
      return all.contains(name);
    }

    auto is_check(StringRef name) -> bool
    {
      return name == "AU_REQUIRES" || name == "AU_ENSURES" || name == "AU_ASSERT";
    }

    auto is_statement(StringRef name) -> bool
    {
      return is_check(name) || name == "AU_PROFILE" || name == "AU_PROVEN";
    }

    struct Range
    {
      size_t from;
      size_t to;
    };

    // Takes the ranges out, with the blanks that would be too many then.
    auto cut(StringRef text, const std::vector<Range> &ranges, bool keep_lines) -> std::string
    {
      std::string out;
      size_t at = 0;
      const auto blank = [](char c) { return c == ' ' || c == '\t'; };
      const auto ends_line = [&](size_t i) { return i >= text.size() || text[i] == '\n' || text[i] == '\r'; };
      const auto add_until = [&](size_t end) {
        if (end > at)
          out += text.slice(at, end);
        at = std::max(at, end);
      };
      for (const Range &r : ranges)
      {
        add_until(r.from);
        if (keep_lines)
          out.append(text.slice(r.from, r.to).count('\n'), '\n');
        at = std::max(at, r.to);
        const size_t line = out.rfind('\n') + 1; // 0 if there is none.
        const bool starts = StringRef(out).drop_front(line).trim(" \t").empty();
        size_t next = at;
        while (next < text.size() && blank(text[next]))
          ++next;
        if (starts && ends_line(next) && !keep_lines)
        {
          // Nothing else is in this line. Of the empty lines around it, one is enough.
          out.resize(line);
          at = next;
          if (text.substr(at).starts_with("\r\n"))
            at += 2;
          else if (at < text.size())
            ++at;
          const bool above = line == 0 || StringRef(out).ends_with("\n\n") || StringRef(out).ends_with("\n\r\n");
          if (at >= text.size() && line != 0 && above)
            out.resize(line - (StringRef(out).ends_with("\r\n") ? 2 : 1));
          if (above && at < text.size())
          {
            size_t empty = at;
            while (empty < text.size() && blank(text[empty]))
              ++empty;
            if (text.substr(empty).starts_with("\r\n"))
              at = empty + 2;
            else if (text.substr(empty).starts_with("\n"))
              at = empty + 1;
          }
        }
        else if (!starts && (ends_line(next) || (next < text.size() && StringRef("),;>]").contains(text[next]))))
        {
          while (!out.empty() && blank(out.back()))
            out.pop_back();
          at = next;
        }
        else if (starts || out.empty() || blank(out.back()) || StringRef("([<{*&").contains(out.back()))
          at = next;
      }
      add_until(text.size());
      return out;
    }

    auto strip(const std::string &file, const std::string &text) -> Stripped
    {
      Stripped s;
      clang::SourceManagerForFile holder(file, text);
      const clang::SourceManager &sm = holder.get();
      clang::LangOptions lang;
      std::vector<std::string> includes;
      clang::LangOptions::setLangDefaults(lang, clang::Language::CXX, Triple(), includes,
                                          clang::LangStandard::lang_cxx26);
      clang::Lexer lexer(sm.getMainFileID(), sm.getBufferOrFake(sm.getMainFileID()), sm, lang);
      std::vector<clang::Token> tokens;
      for (bool end = false; !end;)
      {
        clang::Token t;
        end = lexer.LexFromRawLexer(t);
        if (!t.is(clang::tok::eof))
          tokens.push_back(t);
      }
      const auto name = [&](size_t i) {
        return i < tokens.size() && tokens[i].is(clang::tok::raw_identifier) ? tokens[i].getRawIdentifier()
                                                                             : StringRef();
      };
      const auto from = [&](size_t i) { return static_cast<size_t>(sm.getFileOffset(tokens[i].getLocation())); };
      const auto to = [&](size_t i) { return from(i) + tokens[i].getLength(); };
      const auto leave = [&](size_t i, const Twine &why) {
        s.left.push_back((file + ":" + Twine(sm.getSpellingLineNumber(tokens[i].getLocation())) + ": " + why).str());
      };
      std::vector<Range> ranges;
      std::optional<size_t> before; // The last token of code.
      size_t directive = 0;         // Tokens up to this one belong to a line that starts with #.
      bool define = false;
      for (size_t i = 0; i < tokens.size(); ++i)
      {
        if (tokens[i].is(clang::tok::hash) && tokens[i].isAtStartOfLine())
        {
          directive = i + 1;
          while (directive < tokens.size() && !tokens[directive].isAtStartOfLine())
            ++directive;
          define = name(i + 1) == "define";
          const StringRef line = StringRef(text).slice(from(i), to(directive - 1));
          if (name(i + 1) == "include" && line.contains("auxid/"))
          {
            if (line.contains("auxid/validator.hpp"))
            {
              ranges.push_back({from(i), StringRef(text).find_first_of("\r\n", from(i))});
              ranges.back().to = std::min(ranges.back().to, text.size());
              ++s.removed;
            }
            else
              s.uses_auxid = true;
          }
          if (define && name(i + 2).starts_with("AU_"))
            define = false; // Somebody defines the annotations.
          continue;
        }
        const bool in_directive = i < directive;
        const StringRef n = name(i);
        if (!is_mark(n) && !is_statement(n))
        {
          s.uses_auxid = s.uses_auxid || n.starts_with("AU_") || (n == "import" && name(i + 1) == "auxid");
          if (!in_directive)
            before = i;
          continue;
        }
        if (in_directive && !define)
        {
          leave(i, Twine("a line for the preprocessor uses ") + n);
          continue;
        }
        size_t last = i;
        if (i + 1 < tokens.size() && tokens[i + 1].is(clang::tok::l_paren))
        {
          int depth = 0;
          for (last = i + 1; last < tokens.size(); ++last)
          {
            depth += tokens[last].is(clang::tok::l_paren) ? 1 : tokens[last].is(clang::tok::r_paren) ? -1 : 0;
            if (depth == 0)
              break;
          }
          if (last == tokens.size())
          {
            leave(i, "a ')' is missing");
            break;
          }
        }
        size_t end = last;
        if (is_statement(n))
        {
          if (last + 1 >= tokens.size() || !tokens[last + 1].is(clang::tok::semi))
          {
            leave(i, n + " is not a statement of its own here");
            i = last;
            continue;
          }
          // After if (x) or a label, something has to stay.
          if (!in_directive &&
              (!before || tokens[*before].isOneOf(clang::tok::semi, clang::tok::l_brace, clang::tok::r_brace)))
            end = last + 1;
        }
        ranges.push_back({from(i), to(end)});
        ++s.removed;
        s.checks += is_check(n);
        i = end;
      }
      s.text = cut(text, ranges, false);
      s.same_lines = cut(text, ranges, true);
      return s;
    }

    // ---- The project

    // Source files below the current directory, without those of builds, of other libraries, and of
    // repositories inside this one.
    auto find_files(const Removal &r) -> std::vector<std::string>
    {
      static const StringSet<> endings = {".h",   ".hh",  ".hpp", ".hxx",  ".inl", ".ipp",  ".tpp", ".cc",
                                          ".cpp", ".cxx", ".ixx", ".cppm", ".ccm", ".cxxm", ".mm"};
      std::vector<std::string> files;
      std::error_code failed;
      for (auto it = fs::recursive_directory_iterator(".", failed); !failed && it != fs::recursive_directory_iterator();
           it.increment(failed))
      {
        const fs::path p = it->path();
        const std::string name = p.filename().string();
        if (it->is_directory())
        {
          if (StringRef(name).starts_with(".") || fs::exists(p / "CMakeCache.txt") || fs::exists(p / ".git") ||
              av::is_in(av::shorten(p.string()), r.others))
            it.disable_recursion_pending();
          continue;
        }
        const std::string file = av::shorten(p.string());
        if (!endings.contains(p.extension().string()) || av::is_in(file, r.others) ||
            StringRef(file).ends_with("auxid/validator.hpp"))
          continue;
        const auto wanted = [&](const std::string &w) {
          const std::string below = av::shorten(w);
          return file == below || StringRef(file).starts_with(below + "/") || below == av::shorten(".");
        };
        if (r.paths.empty() || std::any_of(r.paths.begin(), r.paths.end(), wanted))
          files.push_back(file);
      }
      std::sort(files.begin(), files.end());
      return files;
    }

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

    // ---- Comparing the machine code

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
        {
          BumpPtrAllocator memory;
          StringSaver saver(memory);
          SmallVector<const char *> split;
          cl::TokenizeGNUCommandLine(o->getString("command").value_or(""), saver, split);
          words.assign(split.begin(), split.end());
        }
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
      const auto shell = av::find_program("sh");
      if (!shell)
        return false;
      std::vector<StringRef> args = {*shell, "-c", "cd \"$0\" && exec \"$@\"", c.directory};
      args.insert(args.end(), c.args.begin(), c.args.end());
      args.insert(args.end(), more.begin(), more.end());
      return sys::ExecuteAndWait(*shell, args, std::nullopt, {StringRef(""), StringRef(log), StringRef(log)}) == 0;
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
    auto compare(const Command &c, const std::map<std::string, std::string> &changed, const std::string &base)
        -> Compared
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
        return unknown("without annotations, it does not compile: " + first_error(log));
      std::set<std::string> seen;
      for (const std::string &d : read_dependencies(base + ".new.d"))
        seen.insert(d);
      for (const std::string &e : expected)
        if (!seen.count(e))
          return unknown("the compiler did not read the new text");
      more = options("2");
      more.push_back(overlay(false));
      if (!run(c, more, log))
        return unknown("without annotations, it does not compile: " + first_error(log));
      const auto one = read(base + "1.o");
      const auto two = read(base + "2.o");
      if (!one || !two)
        return unknown("the compiler wrote no object file");
      result.outcome = *one == *two ? Outcome::Same : Outcome::Different;
      return result;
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
  } // namespace

  auto remove_annotations(const Removal &r) -> int
  {
    std::map<std::string, Stripped> changes;
    std::vector<std::string> left;
    size_t removed = 0;
    size_t checks = 0;
    size_t with_library = 0;
    for (const std::string &file : find_files(r))
    {
      const auto text = read(file);
      if (!text || !StringRef(*text).contains("AU_"))
      {
        with_library += text && StringRef(*text).contains("import auxid");
        continue;
      }
      Stripped s = strip(file, *text);
      left.insert(left.end(), s.left.begin(), s.left.end());
      with_library += s.uses_auxid;
      removed += s.removed;
      checks += s.checks;
      if (s.removed != 0)
        changes.emplace(file, std::move(s));
    }
    if (changes.empty())
    {
      outs() << "there are no annotations here\n";
      print_list(left);
      return 0;
    }

    std::string why;
    const std::vector<Command> commands = read_commands(r.build, why);
    if (commands.empty())
    {
      errs() << "auxid-migrate: " << why << "\n";
      return 2;
    }
    SmallString<128> dir;
    if (sys::fs::createUniqueDirectory("auxid-remove", dir))
    {
      errs() << "auxid-migrate: cannot create a temporary directory\n";
      return 2;
    }
    av::set_env("SOURCE_DATE_EPOCH", "0"); // For __DATE__ and __TIME__.
    std::map<std::string, std::string> changed;
    for (const auto &[file, s] : changes)
    {
      const std::string place = (dir + "/" + Twine(changed.size()) + "." + av::file_name(file)).str();
      write(place, s.same_lines);
      changed.emplace(file, place);
    }
    std::vector<Compared> results(commands.size());
    {
      DefaultThreadPool pool(hardware_concurrency(r.jobs));
      for (size_t i = 0; i < commands.size(); ++i)
        if (commands[i].file.empty() || !StringRef(commands[i].file).ends_with(".c"))
          pool.async([&, i] { results[i] = compare(commands[i], changed, (dir + "/c" + Twine(i)).str()); });
        else
          results[i].outcome = Outcome::Untouched;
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
    for (const auto &[file, _] : changes)
      if (!seen.count(file))
        alone.push_back(file);

    outs() << counted(removed, "annotation") << " in " << counted(changes.size(), "file") << "\n";
    outs() << counted(same, "compiled file") << (same == 1 ? " has" : " have")
           << " exactly the same machine code without them\n";
    if (!different.empty())
    {
      outs() << counted(different.size(), "compiled file") << (different.size() == 1 ? " has" : " have")
             << " other machine code without them:\n";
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
    if (!left.empty())
    {
      outs() << counted(left.size(), "place") << (left.size() == 1 ? " stays, and needs" : " stay, and need")
             << " a look:\n";
      print_list(left);
    }
    if (checks != 0)
      outs() << checks << (checks == 1 ? " of them is a condition, and is" : " of them are conditions, and are")
             << " checked no more under RIGID_RUNTIME_VALIDATION\n";
    if (with_library != 0)
      outs() << counted(with_library, "file") << " also use the Auxid library. That is real code, and stays as it is\n";
    if (!different.empty() || !unknown.empty())
    {
      outs() << "Nothing was changed\n";
      return different.empty() ? 2 : 1;
    }
    if (!r.write)
    {
      outs() << "Nothing was changed. Add --write to do it\n";
      return 0;
    }
    for (const auto &[file, s] : changes)
      if (!write(file, s.text))
      {
        errs() << "auxid-migrate: cannot write " << file << ". The files before it in the alphabet were changed\n";
        return 2;
      }
    outs() << "Done. Lines that were only annotations are gone, so line numbers have moved\n";
    return 0;
  }
} // namespace migrate
