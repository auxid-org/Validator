// auxid: runs a program on written inputs, and compares what it prints with what was expected.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.
#include "cases.hpp"

#include "paint.hpp"

#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/StringExtras.h>
#include <llvm/Support/CommandLine.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/Program.h>
#include <llvm/Support/raw_ostream.h>

#include <algorithm>

using namespace llvm;
namespace fs = std::filesystem;
using av::Color, av::paint;

namespace cli
{
  namespace
  {
    // In seconds. A program that waits for more input than there is ends sooner, because the input ends.
    constexpr unsigned LONGEST = 10;

    struct Case
    {
      std::string place; // file:line
      std::string name;
      std::string program;
      std::vector<std::string> args;
      std::vector<std::pair<std::string, std::string>> files;
      std::string in;
      std::optional<std::string> out;
      std::optional<std::string> err;
      std::optional<int> exit;
    };

    // \n \r \t \0 \\ \xHH, and \{text*20} for the text 20 times. False if there is something else.
    auto unescape(StringRef text, std::string &out) -> bool
    {
      while (!text.empty())
      {
        const size_t at = text.find('\\');
        out += text.take_front(at);
        if (at == StringRef::npos)
          return true;
        text = text.drop_front(at + 1);
        if (text.empty())
          return false;
        const char c = text.front();
        text = text.drop_front();
        constexpr StringRef NAMES = "nrt0\\";
        constexpr StringRef MEANING("\n\r\t\0\\", 5);
        unsigned times = 0;
        if (const size_t i = NAMES.find(c); i != StringRef::npos)
          out += MEANING[i];
        else if (c == 'x' && text.size() >= 2 && isHexDigit(text[0]) && isHexDigit(text[1]))
        {
          out += static_cast<char>(hexFromNibbles(text[0], text[1]));
          text = text.drop_front(2);
        }
        else if (const size_t end = text.find('}'); c == '{' && end != StringRef::npos)
        {
          std::string part;
          const auto [what, count] = text.take_front(end).rsplit('*');
          if (count.getAsInteger(10, times) || !unescape(what, part) || part.size() * times > (size_t{1} << 28))
            return false;
          text = text.drop_front(end + 1);
          for (unsigned i = 0; i < times; ++i)
            out += part;
        }
        else
          return false;
      }
      return true;
    }

    // The cases of one file. If it is not written as it should be, `why` says so, with its place.
    auto read_cases(const std::string &file, StringRef text, std::string &why) -> std::vector<Case>
    {
      std::vector<Case> cases;
      SmallVector<StringRef> lines;
      text.split(lines, '\n');
      if (!lines.empty() && lines.back().empty())
        lines.pop_back();
      const auto wrong = [&](size_t line, const Twine &what) {
        why = (file + ":" + Twine(line + 1) + ": " + what).str();
        return std::vector<Case>();
      };
      const auto starts = [&](size_t i) { return lines[i].starts_with("=== ") || lines[i].starts_with("--- "); };
      for (size_t i = 0; i < lines.size();)
      {
        const size_t here = i++;
        const StringRef head = lines[here].rtrim();
        if (head.starts_with("=== "))
        {
          cases.push_back(Case());
          cases.back().place = file + ":" + std::to_string(here + 1);
          cases.back().name = head.drop_front(4).trim().str();
          if (i < lines.size() && !starts(i) && !lines[i].trim().empty())
            return wrong(i, "what is this? After the name of a case comes a line such as '--- in' or '--- out'");
          while (i < lines.size() && !starts(i) && lines[i].trim().empty())
            ++i;
          continue;
        }
        if (cases.empty())
        {
          if (head.starts_with("--- "))
            return wrong(here, "a case starts with a line '=== <its name>'");
          continue; // A comment for the file.
        }
        Case &c = cases.back();
        auto [what, rest] = head.drop_front(4).trim().split(' ');
        rest = rest.trim();
        const bool escaped = rest.consume_back("escaped") && (rest.empty() || rest.back() == ' ');
        rest = rest.trim();
        const size_t from = i;
        while (i < lines.size() && !starts(i))
          ++i;
        // Empty lines between two cases are only there for people.
        size_t to = i;
        if (i == lines.size() || lines[i].starts_with("=== "))
          while (to > from && lines[to - 1].trim().empty())
            --to;
        if (what == "args" || what == "exit" || what == "program")
        {
          if (to > from &&
              any_of(ArrayRef(lines).slice(from, to - from), [](StringRef l) { return !l.trim().empty(); }))
            return wrong(from, "'--- " + what + "' has everything in its own line");
          int code = 0;
          if (what == "args")
          {
            BumpPtrAllocator memory;
            StringSaver saver(memory);
            SmallVector<const char *> args;
            cl::TokenizeGNUCommandLine(head.drop_front(4).trim().drop_front(4), saver, args);
            c.args.assign(args.begin(), args.end());
          }
          else if (what == "program")
            c.program = rest.str();
          else if (rest.getAsInteger(10, code))
            return wrong(here, "'--- exit' needs a number");
          else
            c.exit = code;
          continue;
        }
        std::string all;
        for (size_t k = from; k < to; ++k)
        {
          if (!escaped)
            all += lines[k];
          // A backslash at the end: no line break there. Two of them are a backslash.
          else if (StringRef l = lines[k]; (l.size() - l.rtrim('\\').size()) % 2 == 1)
          {
            if (!unescape(l.drop_back(), all))
              return wrong(k, "an unknown escape. There are \\n \\r \\t \\0 \\\\ \\xHH and \\{text*20}");
            continue;
          }
          else if (!unescape(l, all))
            return wrong(k, "an unknown escape. There are \\n \\r \\t \\0 \\\\ \\xHH and \\{text*20}");
          all += '\n';
        }
        if (what == "file")
        {
          const fs::path path = rest.str();
          if (rest.empty() || path.is_absolute() || is_contained(path, fs::path("..")))
            return wrong(here, "'--- file' needs a path without '..'. The case runs in a folder of its own");
          c.files.emplace_back(rest.str(), all);
        }
        else if (!rest.empty())
          return wrong(here, "'" + rest + "' is unknown here");
        else if (what == "in")
          c.in = all;
        else if (what == "out")
          c.out = all;
        else if (what == "err")
          c.err = all;
        else
          return wrong(here, "'--- " + what +
                                 "' is unknown. There are in, out, err, args, exit, file and program. A text with " +
                                 "such a line needs '--- in escaped', and \\x2d-- for the line");
      }
      for (const Case &c : cases)
        if (!c.out && !c.err && !c.exit)
        {
          why = c.place + ": this case expects nothing. It needs '--- out'";
          return {};
        }
      return cases;
    }

    // One line of what was printed, short and without anything invisible.
    auto shown(StringRef line, size_t from) -> std::string
    {
      constexpr size_t MOST = 100;
      from = from > MOST / 2 ? from - MOST / 2 : 0;
      std::string out = from > 0 ? "\"..." : "\"";
      for (const char c : line.substr(from, MOST))
        if (c == '\r')
          out += "\\r";
        else if (c == '\t')
          out += "\\t";
        else if (static_cast<unsigned char>(c) < 32 || c == 127)
          out += "\\x" + toHex(StringRef(&c, 1), true);
        else
          out += c;
      return out + (line.size() > from + MOST ? "...\"" : "\"");
    }

    // The first line that differs.
    auto difference(StringRef what, StringRef got, StringRef wanted) -> std::string
    {
      size_t line = 1;
      for (;; ++line)
      {
        const bool no_more_got = got.empty();
        const bool no_more_wanted = wanted.empty();
        const std::string where = ("  line " + Twine(line) + " of the " + what).str();
        const size_t a = got.find('\n');
        const size_t b = wanted.find('\n');
        const StringRef one = got.take_front(a);
        const StringRef other = wanted.take_front(b);
        if (no_more_got || no_more_wanted)
          return where + " is " + (no_more_got ? "missing" : shown(one, 0)) + ", expected " +
                 (no_more_wanted ? "nothing more" : shown(other, 0));
        if (one != other)
        {
          const size_t at = static_cast<size_t>(
              std::mismatch(one.begin(), one.end(), other.begin(), other.end()).first - one.begin());
          return where + " is " + shown(one, at) + ", expected " + shown(other, at);
        }
        if ((a == StringRef::npos) != (b == StringRef::npos))
          return where + (a == StringRef::npos ? " has no line break at its end" : " has a line break at its end") +
                 ", expected " + (a == StringRef::npos ? "one" : "none");
        got = got.drop_front(a + 1);
        wanted = wanted.drop_front(b + 1);
      }
    }

    // What is wrong, one line each. Runs in `dir`, which is empty.
    auto run_case(const Case &c, const fs::path &program, const fs::path &dir) -> std::vector<std::string>
    {
      const fs::path root = fs::current_path();
      const fs::path inside = dir / "run";
      std::error_code failed;
      fs::create_directories(inside, failed);
      if (failed || !write(dir / "in", c.in))
        return {"  cannot write to " + dir.string()};
      for (const auto &[path, text] : c.files)
        if (!write(inside / path, text))
          return {"  cannot write the file " + path};
      const std::string file = fs::absolute(program).string();
      const std::string in = (dir / "in").string();
      const std::string out = (dir / "out").string();
      const std::string err = (dir / "err").string();
      std::vector<StringRef> args = {file};
      args.insert(args.end(), c.args.begin(), c.args.end());
      const std::optional<StringRef> redirects[] = {StringRef(in), StringRef(out), StringRef(err)};
      fs::current_path(inside, failed);
      std::string why;
      const int code = sys::ExecuteAndWait(file, args, std::nullopt, redirects, LONGEST, 0, &why);
      fs::current_path(root, failed);

      std::vector<std::string> bad;
      const std::string got = read(out).value_or("");
      const std::string said = read(err).value_or("");
      if (code == -1)
        return {"  cannot start " + program.string() + ": " + why};
      if (code < -1)
        bad.push_back(StringRef(why).contains("timed out")
                          ? "  it did not end within " + std::to_string(LONGEST) + " seconds"
                          : "  it crashed" + (why.empty() ? "" : ": " + why));
      else if (code != c.exit.value_or(0))
        bad.push_back("  exit code " + std::to_string(code) + ", expected " + std::to_string(c.exit.value_or(0)));
      if (c.out && got != *c.out)
        bad.push_back(difference("output", got, *c.out));
      if (c.err && said != *c.err)
        bad.push_back(difference("error output", said, *c.err));
      else if (!bad.empty() && !said.empty() && !c.err)
        bad.push_back("  its error output starts with " + shown(StringRef(said).split('\n').first, 0));
      return bad;
    }
  } // namespace

  auto run_cases(const std::vector<Program> &programs, const Program *usual, const Args &names) -> Cases
  {
    Cases result;
    std::error_code failed;
    std::vector<fs::path> files;
    for (const auto &e : fs::recursive_directory_iterator(CASES, failed))
      if (e.path().extension() == ".txt")
        files.push_back(e.path());
    llvm::sort(files);
    SmallString<128> dir;
    size_t untold = 0;
    for (const fs::path &path : files)
    {
      const std::string file = path.generic_string();
      const auto text = read(file);
      std::string why = text ? "" : file + ": cannot be read";
      const std::vector<Case> cases = text ? read_cases(file, *text, why) : std::vector<Case>();
      if (!why.empty())
      {
        outs() << paint(Color::Red, "error") << " " << why << "\n";
        result.broken = true;
        continue;
      }
      result.written += cases.size();
      for (const Case &c : cases)
      {
        if (!names.empty() && none_of(names, [&](const std::string &n) {
              return StringRef(c.name).contains(n) || StringRef(file).contains(n);
            }))
          continue;
        ++result.ran;
        std::vector<std::string> bad;
        const Program *program = c.program.empty() ? usual : nullptr;
        for (const Program &p : programs)
          if (p.name == c.program)
            program = &p;
        if (program == nullptr)
          bad = {c.program.empty() ? "  which program? Say it with a line '--- program <name>'"
                                   : "  there is no program '" + c.program + "'"};
        else if (sys::fs::createUniqueDirectory("auxid-case", dir))
          bad = {"  cannot make a folder to run it in"};
        else
        {
          bad = run_case(c, program->file, dir.str().str());
          fs::remove_all(dir.str().str(), failed);
        }
        if (bad.empty())
          continue;
        ++result.failed;
        // Ten say enough. The rest often has the same reason.
        if (result.failed > 10)
        {
          ++untold;
          continue;
        }
        outs() << paint(Color::Red, "failed") << " " << c.place << " " << c.name << "\n";
        for (const std::string &l : bad)
          outs() << l << "\n";
      }
    }
    if (untold > 0)
      outs() << untold << " more cases failed\n";
    return result;
  }
} // namespace cli
