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
#include "system.hpp"

#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/StringExtras.h>
#include <llvm/Support/CommandLine.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/Program.h>
#include <llvm/Support/raw_ostream.h>

#include <algorithm>
#include <chrono>
#include <thread>

#ifndef _WIN32
#  include <csignal>
#  include <sys/resource.h>
#endif

using namespace llvm;
namespace fs = std::filesystem;
using av::Color, av::paint;

namespace cli
{
  namespace
  {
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

    // What is wrong, one line each.
    auto judge(const Case &c, const Program &program, unsigned seconds) -> std::vector<std::string>
    {
      const Outcome was = Running(c, {fs::absolute(program.file).string()}, seconds).end();
      if (was.code == -1)
        return {"  cannot run " + program.file.string() + ": " + was.why};
      std::vector<std::string> bad;
      if (was.endless)
        bad.push_back("  it did not end within " + std::to_string(seconds) + " seconds");
      else if (was.crashed)
        bad.push_back("  it crashed" + (was.why.empty() ? "" : ": " + was.why));
      else if (was.code != c.exit.value_or(0))
        bad.push_back("  exit code " + std::to_string(was.code) + ", expected " + std::to_string(c.exit.value_or(0)));
      if (c.out && was.out != *c.out)
        bad.push_back(difference("output", was.out, *c.out));
      if (c.err && was.err != *c.err)
        bad.push_back(difference("error output", was.err, *c.err));
      else if (!bad.empty() && !was.err.empty() && !c.err)
        bad.push_back("  its error output starts with " + shown(StringRef(was.err).split('\n').first, 0));
      return bad;
    }

    auto case_files() -> std::vector<std::string>
    {
      std::error_code failed;
      std::vector<std::string> files;
      for (const auto &e : fs::recursive_directory_iterator(CASES, failed))
        if (e.path().extension() == ".txt")
          files.push_back(e.path().generic_string());
      llvm::sort(files);
      return files;
    }
  } // namespace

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

  auto written(StringRef what, StringRef text) -> std::string
  {
    const bool plain =
        (text.empty() || text.back() == '\n') && !text.starts_with("=== ") && !text.starts_with("--- ") &&
        !text.contains("\n=== ") && !text.contains("\n--- ") && !text.ends_with("\n\n") && text != "\n" &&
        none_of(text, [](char c) { return (static_cast<unsigned char>(c) < 32 && c != '\n') || c == 127; });
    // An empty line at the end would not count.
    const bool ended = !plain && text.size() > 1 && text.back() == '\n' && text[text.size() - 2] != '\n';
    if (ended)
      text = text.drop_back();
    std::string out = "--- " + what.str() + (plain ? "\n" : " escaped\n");
    if (plain)
      return out + text.str();
    const auto one = [&](size_t i) -> std::string {
      const char c = text[i];
      const bool starts = i == 0 || text[i - 1] == '\n';
      if (c == '\n')
        return "\\n";
      if (c == '\r')
        return "\\r";
      if (c == '\t')
        return "\\t";
      if (c == '\\')
        return "\\\\";
      if (static_cast<unsigned char>(c) < 32 || static_cast<unsigned char>(c) >= 127 ||
          (starts && (text.substr(i).starts_with("=== ") || text.substr(i).starts_with("--- "))))
        return "\\x" + toHex(StringRef(&c, 1), true);
      return std::string(1, c);
    };
    for (size_t i = 0; i < text.size();)
    {
      // The same part many times, such as a line or "+1".
      bool repeats = false;
      for (size_t size = 1; size <= 32 && !repeats; ++size)
      {
        size_t end = i + size;
        while (end < text.size() && text[end] == text[end - size])
          ++end;
        const size_t times = (end - i) / size;
        if (end > text.size() || times < 5 || times * size < 40)
          continue;
        std::string part;
        for (size_t k = i; k < i + size; ++k)
          part += text[k] == '}' ? "\\x7d" : one(k);
        out += "\\{" + part + "*" + std::to_string(times) + "}";
        i += times * size;
        repeats = true;
      }
      if (repeats)
        continue;
      // Line breaks are easier to read as such. At the end, an empty line would not count.
      const bool simple =
          text[i] == '\n' && i + 1 < text.size() && text[i + 1] != '\n' && (i == 0 || text[i - 1] != '\n');
      out += simple ? "\n" : one(i);
      ++i;
    }
    return out + (ended ? "\n" : "\\\n");
  }

  namespace
  {
    // A crash does not have to be kept. On Linux, the reporter of the system can take many seconds for it, and until
    // then the program seems to run. 1 and not 0, because a reporter also gets those with 0.
    auto keep_no_crashes() -> void
    {
#ifndef _WIN32
      rlimit limit;
      if (getrlimit(RLIMIT_CORE, &limit) != 0 || limit.rlim_cur <= 1)
        return;
      limit.rlim_cur = 1;
      static_cast<void>(setrlimit(RLIMIT_CORE, &limit));
#endif
    }

    // On Windows, programs write "\r\n" for every line break, and so do editors and Git.
    auto read_lines(const std::string &path) -> std::optional<std::string>
    {
      std::optional<std::string> text = read(path);
#if defined(_WIN32)
      if (text)
        for (size_t at = 0; (at = text->find("\r\n", at)) != std::string::npos; ++at)
          text->erase(at, 1);
#endif
      return text;
    }

    // sys::Wait with a limit waits for any program after it stopped this one, and then the others that run at the same
    // time are lost. So this looks again and again.
    auto wait_for(const sys::ProcessInfo &process, unsigned seconds, std::string &why, bool &endless) -> int
    {
#ifdef _WIN32
      const int code = av::wait_limited(process, seconds, &why);
      endless = code < 0 && StringRef(why).contains("timed out");
      return code;
#else
      const auto last = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
      auto pause = std::chrono::microseconds(100);
      while (true)
      {
        const sys::ProcessInfo now = sys::Wait(process, 0, &why, nullptr, true);
        if (now.Pid != 0)
          return now.ReturnCode;
        if (std::chrono::steady_clock::now() >= last)
          break;
        std::this_thread::sleep_for(pause);
        pause = std::min(pause * 2, std::chrono::microseconds(5000));
      }
      kill(process.Pid, SIGKILL);
      static_cast<void>(sys::Wait(process, std::nullopt));
      why = "timed out";
      endless = true;
      return -2;
#endif
    }
  } // namespace

  Running::Running(const Case &c, const Args &command, unsigned seconds) : m_seconds(seconds)
  {
    SmallString<128> made;
    std::error_code failed = sys::fs::createUniqueDirectory("auxid-case", made);
    m_dir = made.str().str();
    m_outcome.code = -1;
    if (failed)
    {
      m_dir.clear();
      m_outcome.why = "no folder for it: " + failed.message();
      return;
    }
    const fs::path inside = m_dir / "run";
    fs::create_directories(inside, failed);
    bool fine = write(m_dir / "in", c.in);
    for (const auto &[path, text] : c.files)
      fine = write(inside / path, text) && fine;
    if (!fine)
    {
      m_outcome.why = "cannot write its files to " + m_dir.string();
      return;
    }
    const std::string in = (m_dir / "in").string();
    const std::string out = (m_dir / "out").string();
    const std::string err = (m_dir / "err").string();
    const std::optional<StringRef> redirects[] = {StringRef(in), StringRef(out), StringRef(err)};
    std::vector<StringRef> args(command.begin(), command.end());
    args.insert(args.end(), c.args.begin(), c.args.end());
    const fs::path root = fs::current_path();
    fs::current_path(inside, failed);
    keep_no_crashes();
    m_process = sys::ExecuteNoWait(command[0], args, std::nullopt, redirects, 0, &m_outcome.why);
    fs::current_path(root, failed);
  }

  Running::~Running()
  {
    std::error_code failed;
    if (!m_dir.empty())
      fs::remove_all(m_dir, failed);
  }

  auto Running::end() -> Outcome
  {
    if (m_process.Pid == 0)
      return m_outcome;
    std::string why;
    m_outcome.code = wait_for(m_process, m_seconds, why, m_outcome.endless);
    m_process = sys::ProcessInfo();
    m_outcome.why = why;
    m_outcome.crashed = m_outcome.code < -1 && !m_outcome.endless;
    m_outcome.out = read_lines((m_dir / "out").string()).value_or("");
    m_outcome.err = read_lines((m_dir / "err").string()).value_or("");
    return m_outcome;
  }

  auto all_cases(std::string &why) -> std::vector<Case>
  {
    std::vector<Case> all;
    for (const std::string &file : case_files())
    {
      const auto text = read_lines(file);
      why = text ? "" : file + ": cannot be read";
      std::vector<Case> some = text ? read_cases(file, *text, why) : std::vector<Case>();
      if (!why.empty())
        return {};
      all.insert(all.end(), std::make_move_iterator(some.begin()), std::make_move_iterator(some.end()));
    }
    return all;
  }

  auto run_cases(const std::vector<Program> &programs, const Program *usual, const Args &names, unsigned seconds)
      -> Cases
  {
    Cases result;
    size_t untold = 0;
    for (const std::string &file : case_files())
    {
      const auto text = read_lines(file);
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
        else
          bad = judge(c, *program, seconds);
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
