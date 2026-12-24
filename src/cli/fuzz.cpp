// auxid: changes the inputs of the cases, and looks for what the program does wrong on them.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.
#include "fuzz.hpp"

#include "paint.hpp"
#include "places.hpp"
#include "system.hpp"

#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/StringExtras.h>
#include <llvm/Support/CommandLine.h>
#include <llvm/Support/raw_ostream.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <random>
#include <set>
#include <thread>

using namespace llvm;
namespace fs = std::filesystem;
using av::Color, av::paint;
using Clock = std::chrono::steady_clock;

namespace cli
{
  namespace
  {
    constexpr unsigned LONGEST = 10;    // Seconds for one run.
    constexpr size_t MOST_PROBLEMS = 3; // More than that is fixed one after the other.
    constexpr size_t LARGEST = size_t{1} << 20;

    enum class Kind
    {
      Fine,
      Crash,
      Endless,
      Unstable, // Two runs print different things.
      Differs,
      OtherBroke, // The program to compare with crashed.
      OtherSlow,
    };

    struct Verdict
    {
      Kind kind = Kind::Fine;
      Outcome mine;
      Outcome other;
    };

    auto broke(const Outcome &o) -> bool
    {
      // A script that ends in the middle has not said what is right.
      return o.crashed || o.code == -1 ||
             (o.code != 0 && StringRef(o.err).contains("Traceback (most recent call last)"));
    }

    // Runs many at once. The other command is the program itself if there is none to compare with.
    auto judge(ArrayRef<Case> cases, const Args &command, const Args &other) -> std::vector<Verdict>
    {
      std::vector<std::pair<std::unique_ptr<Running>, std::unique_ptr<Running>>> runs;
      for (const Case &c : cases)
        runs.emplace_back(std::make_unique<Running>(c, command, LONGEST),
                          std::make_unique<Running>(c, other.empty() ? command : other, LONGEST));
      std::vector<Verdict> verdicts;
      for (auto &[mine, second] : runs)
      {
        Verdict v;
        v.mine = mine->end();
        v.other = second->end();
        const bool same = v.mine.out == v.other.out && v.mine.code == v.other.code;
        v.kind = v.mine.crashed || v.mine.code == -1 ? Kind::Crash
                 : v.mine.endless                    ? Kind::Endless
                 : !other.empty() && v.other.endless ? Kind::OtherSlow
                 : !other.empty() && broke(v.other)  ? Kind::OtherBroke
                 : same                              ? Kind::Fine
                 : other.empty()                     ? Kind::Unstable
                                                     : Kind::Differs;
        verdicts.push_back(std::move(v));
      }
      return verdicts;
    }

    // ---- Changing inputs

    const std::vector<std::string> &hostile_numbers()
    {
      static const std::vector<std::string> all = {"-0",
                                                   "+1",
                                                   "9223372036854775808",
                                                   "0",
                                                   "9223372036854775807",
                                                   "1a",
                                                   "-1",
                                                   "007",
                                                   "1",
                                                   std::string(70, '9'),
                                                   "2147483648",
                                                   "4294967296",
                                                   "-9223372036854775808",
                                                   "-9223372036854775809",
                                                   "18446744073709551615",
                                                   "18446744073709551616",
                                                   "2147483647",
                                                   "4294967295",
                                                   "1.5",
                                                   "1e3",
                                                   "0x10",
                                                   "00"};
      return all;
    }

    const std::vector<std::string> &hostile_words()
    {
      static const std::vector<std::string> all = {"a/b",
                                                   std::string(65, 'a'),
                                                   "a",
                                                   std::string(64, 'a'),
                                                   "-",
                                                   "_",
                                                   "\xc3\xa9",
                                                   "\xff",
                                                   "A",
                                                   ".",
                                                   "/",
                                                   std::string(255, 'b'),
                                                   std::string(256, 'b'),
                                                   std::string(1000, 'c'),
                                                   std::string(1001, 'c')};
      return all;
    }

    struct Piece
    {
      size_t at;
      size_t size;
    };

    // Numbers, words and single other characters.
    auto pieces(StringRef text) -> std::vector<Piece>
    {
      std::vector<Piece> all;
      for (size_t i = 0; i < text.size();)
      {
        const auto kind = [](char c) { return isDigit(c) ? 1 : isAlpha(c) || c == '_' ? 2 : isSpace(c) ? 3 : 4; };
        const size_t from = i++;
        const int what = kind(text[from]);
        while (what <= 2 && i < text.size() && kind(text[i]) == what)
          ++i;
        if (what != 3)
          all.push_back({from, i - from});
      }
      return all;
    }

    // A long input has too many to try everything at each.
    auto first_pieces(StringRef text) -> std::vector<Piece>
    {
      std::vector<Piece> all = pieces(text);
      all.resize(std::min<size_t>(all.size(), 60));
      return all;
    }

    auto lines_of(StringRef text) -> std::vector<std::string>
    {
      std::vector<std::string> all;
      while (!text.empty())
      {
        const size_t end = text.find('\n');
        all.push_back(text.take_front(end == StringRef::npos ? end : end + 1).str());
        text = text.drop_front(all.back().size());
      }
      return all;
    }

    auto replaced(const std::string &text, const Piece &p, const std::string &with) -> std::string
    {
      return text.substr(0, p.at) + with + text.substr(p.at + p.size);
    }

    // The text that is changed: the input, or a file if there is no input.
    auto text_of(Case &c, size_t which) -> std::string &
    {
      return !c.in.empty() || c.files.empty() ? c.in : c.files[which % c.files.size()].second;
    }

    // What is always tried, for each case.
    auto usual_changes(const std::vector<Case> &cases) -> std::vector<Case>
    {
      std::vector<Case> all;
      std::set<std::string> known;
      const auto add = [&](const Case &c, size_t which, std::string text) {
        if (!known.insert(join(c.args, "\n") + "\n\n" + text).second)
          return;
        Case next = c;
        text_of(next, which) = std::move(text);
        all.push_back(std::move(next));
      };
      // As they are written first.
      all = cases;
      for (Case c : cases)
        known.insert(join(c.args, "\n") + "\n\n" + text_of(c, 0));
      for (const Case &c : cases)
        for (size_t which = 0; which < std::max<size_t>(1, c.in.empty() ? c.files.size() : 1); ++which)
        {
          Case copy = c;
          const std::string text = text_of(copy, which);
          add(c, which, "");
          add(c, which, "\n" + text);
          add(c, which, text + "\n");
          add(c, which, StringRef(text).rtrim('\n').str());
          for (const auto &[from, to] : {std::pair("\n", "\r\n"),
                                         {"\n", "\r"},
                                         {" ", "\t"},
                                         {" ", "  "},
                                         {" ", ""},
                                         {"\n", " \n"},
                                         {"\n", "\n "}})
          {
            std::string now = text;
            for (size_t at = 0; (at = now.find(from, at)) != std::string::npos; at += StringRef(to).size())
              now.replace(at, 1, to);
            add(c, which, now);
          }
          const std::vector<std::string> lines = lines_of(text);
          for (size_t i = 0; i < lines.size() && i < 40; ++i)
          {
            std::vector<std::string> fewer = lines;
            fewer.erase(fewer.begin() + static_cast<long>(i));
            add(c, which, join(fewer, ""));
            fewer.insert(fewer.begin() + static_cast<long>(i), 2, lines[i]);
            add(c, which, join(fewer, ""));
          }
          for (const Piece &p : first_pieces(text))
            add(c, which, replaced(text, p, ""));
        }
      // One value after the other at every place, those first that find the most.
      for (size_t i = 0; i < std::max(hostile_numbers().size(), hostile_words().size()); ++i)
        for (const Case &c : cases)
          for (size_t which = 0; which < std::max<size_t>(1, c.in.empty() ? c.files.size() : 1); ++which)
          {
            Case copy = c;
            const std::string text = text_of(copy, which);
            for (const Piece &p : first_pieces(text))
              if (const auto &values = isDigit(text[p.at]) ? hostile_numbers() : hostile_words(); i < values.size())
                add(c, which, replaced(text, p, values[i]));
          }
      return all;
    }

    class Changer
    {
  public:
      Changer(const std::vector<Case> &cases, unsigned seed) : m_written(cases), m_random(seed)
      {
        for (const Case &c : cases)
          learn(c);
        if (m_lines.empty())
          m_lines.push_back("\n");
        if (m_words.empty())
          m_words.push_back("a");
      }

      // An input that made the program do something new is worth changing further.
      auto keep(Case c) -> void
      {
        constexpr size_t MOST = 3000;
        if (text_of(c, 0).size() > 2000)
          return;
        learn(c);
        if (m_kept.size() < MOST)
          m_kept.push_back(std::move(c));
        else
          m_kept[below(MOST)] = std::move(c);
      }

      auto next() -> Case
      {
        // The newest ones have the most in them.
        const size_t newest = std::min<size_t>(m_kept.size(), 50);
        Case c = m_kept.empty() || below(4) == 0 ? m_written[below(m_written.size())]
                 : below(2) == 0                 ? m_kept[below(m_kept.size())]
                                                 : m_kept[m_kept.size() - 1 - below(newest)];
        std::string &text = text_of(c, below(8));
        // Most of them only mix what is in the cases, which is right more often. The others are hostile.
        const bool hostile = below(3) == 0;
        for (size_t left = 1 + below(5); left > 0; --left)
          text = mix(std::move(text));
        if (hostile)
          for (size_t left = 1 + below(3); left > 0; --left)
            text = spoil(std::move(text));
        if (below(30) == 0)
          text = enlarge(std::move(text));
        if (!c.args.empty() && below(10) == 0)
          c.args[below(c.args.size())] = below(2) == 0 ? any(hostile_numbers()) : any(m_words);
        if (text.size() > LARGEST)
          text.resize(LARGEST);
        return c;
      }

  private:
      auto below(size_t n) -> size_t
      {
        return n == 0 ? 0 : m_random() % n;
      }

      auto any(const std::vector<std::string> &from) -> const std::string &
      {
        return from[below(from.size())];
      }

      auto learn(Case c) -> void
      {
        constexpr size_t MOST = 5000;
        const std::string &text = text_of(c, 0);
        for (std::string &l : lines_of(text))
          if (m_lines.size() < MOST)
            m_lines.push_back(std::move(l));
          else
            m_lines[below(MOST)] = std::move(l);
        for (const Piece &p : pieces(text))
          if (m_words.size() < MOST)
            m_words.push_back(text.substr(p.at, p.size));
      }

      // Some words of a line that belong together: every bracket in them has its other half.
      auto part() -> std::string
      {
        for (int tries = 0; tries < 8; ++tries)
        {
          const std::string &line = any(m_lines);
          const std::vector<Piece> parts = pieces(line);
          if (parts.empty())
            continue;
          const size_t from = below(parts.size());
          int open = 0;
          size_t good = 0;
          for (size_t i = from; i < parts.size() && i < from + 16 && open >= 0; ++i)
          {
            const char c = line[parts[i].at];
            open += c == '(' || c == '[' || c == '{' ? 1 : c == ')' || c == ']' || c == '}' ? -1 : 0;
            if (open == 0 && (good == 0 || below(3) != 0))
              good = i + 1;
          }
          if (good > from)
            return line.substr(parts[from].at, parts[good - 1].at + parts[good - 1].size - parts[from].at);
        }
        return any(m_words);
      }

      auto mix(std::string text) -> std::string
      {
        std::vector<std::string> lines = lines_of(text);
        const auto at = static_cast<long>(below(lines.size() + 1));
        const std::vector<Piece> parts = pieces(text);
        switch (below(9))
        {
        case 0:
          lines.insert(lines.begin() + at, any(m_lines));
          return join(lines, "");
        case 1:
          if (!lines.empty())
            lines.erase(lines.begin() + static_cast<long>(below(lines.size())));
          return join(lines, "");
        case 2:
          if (!lines.empty())
            std::swap(lines[below(lines.size())], lines[below(lines.size())]);
          return join(lines, "");
        case 3:
          if (!lines.empty())
            lines.insert(lines.begin() + at, lines[below(lines.size())]);
          return join(lines, "");
        case 4:
        case 5:
          if (parts.empty())
            return text;
          return replaced(text, parts[below(parts.size())], part());
        case 6: {
          // One more word, mostly one that is in this input already.
          if (parts.empty())
            return text;
          const Piece p = parts[below(parts.size())];
          const Piece from = parts[below(parts.size())];
          const std::string word = below(4) == 0 ? any(m_words) : text.substr(from.at, from.size);
          return text.insert(p.at + p.size, " " + word);
        }
        default: {
          // A word of the same kind.
          if (parts.empty())
            return text;
          const Piece p = parts[below(parts.size())];
          const auto kind = [](char c) { return isDigit(c) ? 1 : isAlpha(c) ? 2 : 3; };
          for (int tries = 0; tries < 8; ++tries)
          {
            const Piece from = parts[below(parts.size())];
            const std::string w = below(2) == 0 ? any(m_words) : text.substr(from.at, from.size);
            if (kind(w[0]) == kind(text[p.at]))
              return replaced(text, p, w);
          }
          return text;
        }
        }
      }

      auto spoil(std::string text) -> std::string
      {
        const std::vector<Piece> parts = pieces(text);
        const size_t at = below(text.size() + 1);
        static const std::vector<std::string> odd = {" ",    "\t", "\r",   "\n", "\r\n", std::string(1, '\0'),
                                                     "\xff", "-",  "+",    "#",  "(",    ")",
                                                     "\"",   "\\", "\x0b", "  "};
        switch (below(6))
        {
        case 0:
          return text.insert(at, any(odd));
        case 1:
          return at < text.size() ? text.erase(at, 1) : text;
        case 2:
          return at < text.size() ? text.insert(at, 1, text[at]) : text;
        case 3:
          return StringRef(text).rtrim('\n').str();
        default:
          if (parts.empty())
            return text;
          const Piece p = parts[below(parts.size())];
          return replaced(text, p,
                          isDigit(text[p.at]) || below(4) == 0 ? any(hostile_numbers()) : any(hostile_words()));
        }
      }

      // Many of something: lines, or a part of a line, which is where recursion runs out of stack.
      auto enlarge(std::string text) -> std::string
      {
        if (text.empty())
          return text;
        const size_t times = below(2) == 0 ? 2000 : 100000;
        const std::vector<std::string> lines = lines_of(text);
        const size_t from = below(text.size());
        const std::string part = below(2) == 0 ? lines[below(lines.size())] : text.substr(from, 1 + below(8));
        std::string many;
        for (size_t i = 0; i < times && many.size() < LARGEST; ++i)
          many += part;
        return text.insert(StringRef(part).ends_with("\n") ? 0 : from, many);
      }

      const std::vector<Case> &m_written;
      std::vector<Case> m_kept;
      std::mt19937 m_random;
      std::vector<std::string> m_lines;
      std::vector<std::string> m_words;
    };

    // ---- What was found

    struct Problem
    {
      Case input;
      Verdict verdict;
      std::string looks; // Two with the same looks are probably the same mistake.
    };

    auto first_difference(StringRef a, StringRef b) -> std::pair<std::string, std::string>
    {
      size_t line = 1;
      while (true)
      {
        const auto [one, a_rest] = a.split('\n');
        const auto [other, b_rest] = b.split('\n');
        if (one != other || a.empty() || b.empty())
        {
          const auto at = static_cast<size_t>(std::mismatch(one.begin(), one.end(), other.begin(), other.end()).first -
                                              one.begin());
          const auto say = [&](StringRef all, StringRef l) {
            return all.empty() ? line == 1 ? std::string("prints nothing") : "has no line " + std::to_string(line)
                               : "line " + std::to_string(line) + " is " + shown(l, at);
          };
          return {say(a, one), say(b, other)};
        }
        a = a_rest;
        b = b_rest;
        ++line;
      }
    }

    auto looks_of(const Verdict &v, Case input) -> std::string
    {
      const auto [mine, other] = first_difference(v.mine.out, v.other.out);
      std::string text = std::to_string(static_cast<int>(v.kind));
      if (v.kind != Kind::Differs && v.kind != Kind::Unstable)
        return text;
      text += " " + std::to_string(v.mine.code) + " " + std::to_string(v.other.code) + " ";
      // What comes from the input does not matter, and no number does.
      std::set<std::string> given;
      for (size_t i = 0; i < std::max<size_t>(1, input.files.size()); ++i)
        for (const Piece &p : pieces(text_of(input, i)))
          given.insert(text_of(input, i).substr(p.at, p.size));
      for (const std::string &said : {mine, other})
        for (const Piece &p : pieces(said))
        {
          const std::string word = said.substr(p.at, p.size);
          const bool any = isDigit(word[0]) || (isAlpha(word[0]) && given.count(word) != 0);
          text += any && StringRef(text).ends_with("@ ") ? "" : any ? "@ " : word + " ";
        }
      return text;
    }

    // What it did, without numbers and names. Two inputs with the same shape are not both worth keeping.
    auto shape_of(const Outcome &o, Case input) -> std::string
    {
      std::set<std::string> given;
      for (const Piece &p : pieces(text_of(input, 0)))
        given.insert(text_of(input, 0).substr(p.at, p.size));
      std::string shape = std::to_string(o.code);
      StringRef text = o.out;
      for (size_t i = 0; i < 30 && !text.empty(); ++i)
      {
        const auto [line, rest] = text.split('\n');
        shape += "|";
        for (const Piece &p : pieces(line.take_front(200)))
        {
          const std::string word = line.substr(p.at, p.size).str();
          shape += isDigit(word[0]) || (isAlpha(word[0]) && given.count(word) != 0) ? "@" : word;
        }
        text = rest;
      }
      return shape;
    }

    // Leaves out what is not needed to see the same problem, and not another one.
    auto shrink(Problem &p, const Args &command, const Args &other, size_t at_once) -> void
    {
      const auto until = Clock::now() + std::chrono::seconds(8);
      const bool is_file = p.input.in.empty() && !p.input.files.empty();
      for (size_t which = 0; which < (is_file ? p.input.files.size() : 1); ++which)
        for (const bool by_line : {true, false})
        {
          const auto units = [&] {
            const std::string &text = is_file ? p.input.files[which].second : p.input.in;
            if (by_line)
              return lines_of(text);
            std::vector<std::string> all;
            for (const char c : text)
              all.emplace_back(1, c);
            return all;
          };
          std::vector<std::string> now = units();
          for (size_t size = std::max<size_t>(1, now.size() / 2); !now.empty();)
          {
            bool smaller = false;
            for (size_t from = 0; from < now.size() && Clock::now() < until;)
            {
              std::vector<Case> tries;
              for (size_t k = 0; k < at_once && from + k * size < now.size(); ++k)
              {
                Case c = p.input;
                std::string &text = is_file ? c.files[which].second : c.in;
                text.clear();
                for (size_t i = 0; i < now.size(); ++i)
                  if (i < from + k * size || i >= from + (k + 1) * size)
                    text += now[i];
                tries.push_back(std::move(c));
              }
              std::vector<Verdict> verdicts = judge(tries, command, other);
              size_t k = 0;
              while (k < verdicts.size() && looks_of(verdicts[k], tries[k]) != p.looks)
                ++k;
              if (k == verdicts.size())
              {
                from += at_once * size;
                continue;
              }
              p.input = std::move(tries[k]);
              p.verdict = std::move(verdicts[k]);
              const size_t gone = from + k * size;
              now.erase(now.begin() + static_cast<long>(gone),
                        now.begin() + static_cast<long>(std::min(gone + size, now.size())));
              from = gone;
              smaller = true;
            }
            if (Clock::now() >= until || (size == 1 && !smaller))
              break;
            size = std::max<size_t>(1, size / 2);
          }
        }
    }

    auto last_line(const Outcome &o) -> std::string
    {
      const StringRef text = StringRef(o.err).rtrim('\n');
      const size_t at = text.rfind('\n');
      return text.empty() ? o.why.empty() ? "exit code " + std::to_string(o.code) : o.why
                          : shown(at == StringRef::npos ? text : text.drop_front(at + 1), 0);
    }

    auto print(const Problem &p, const Program &program, bool compared, size_t number) -> void
    {
      const Verdict &v = p.verdict;
      const char *what = v.kind == Kind::Crash        ? " crashes"
                         : v.kind == Kind::Endless    ? " does not end within 10 seconds"
                         : v.kind == Kind::Unstable   ? " prints something else in each run"
                         : v.kind == Kind::OtherBroke ? ": the program to compare with fails itself"
                                                      : " and the program to compare with disagree";
      outs() << paint(Color::Red, "problem") << " " << number << ": " << program.name << what;
      if (v.kind == Kind::Crash && !v.mine.why.empty())
        outs() << ": " << v.mine.why;
      outs() << "\n";
      if (v.kind == Kind::Differs || v.kind == Kind::Unstable)
      {
        const auto [mine, other] = first_difference(v.mine.out, v.other.out);
        const bool same = v.mine.out == v.other.out;
        const auto line = [&](StringRef who, const Outcome &o, const std::string &says) {
          outs() << "  " << who << ": exit code " << o.code << (same ? ", with the same output" : ", " + says) << "\n";
        };
        line(program.name, v.mine, mine);
        line(compared ? "the other" : "again", v.other, other);
      }
      const Outcome &said = v.kind == Kind::OtherBroke ? v.other : v.mine;
      if (v.kind != Kind::Unstable && v.kind != Kind::Differs && !said.err.empty())
        outs() << "  the error output ends with " << last_line(said) << "\n";
      // As a case. What is right, only the task says.
      std::string text = "=== found by fuzz " + std::to_string(number) + "\n";
      if (!p.input.args.empty())
      {
        text += "--- args";
        for (const std::string &a : p.input.args)
        {
          const bool plain =
              !a.empty() && all_of(a, [](char c) { return isAlnum(c) || StringRef("_-./=:,+").contains(c); });
          std::string quoted;
          for (const char c : a)
            quoted += c == '\'' ? std::string("'\\''") : std::string(1, c);
          text += plain ? " " + a : " '" + quoted + "'";
        }
        text += "\n";
      }
      for (const auto &[path, content] : p.input.files)
        text += written("file " + path, content);
      text += written("in", p.input.in);
      if (v.kind == Kind::Differs)
      {
        text += written("out", v.other.out);
        if (v.other.code != 0)
          text += "--- exit " + std::to_string(v.other.code) + "\n";
      }
      if (text.size() > 4000)
      {
        const std::string file = "out/fuzz-" + std::to_string(number) + ".txt";
        if (write(file, text))
        {
          outs() << "The case is too long to show. It is in " << file << "\n";
          return;
        }
      }
      outs() << (v.kind == Kind::Differs ? "If the task says that the other is right, this is a case for tests/cases:\n"
                 : v.kind == Kind::OtherBroke ? "The input:\n"
                                              : "A case for tests/cases, once it says what is right:\n")
             << text;
    }
  } // namespace

  auto fuzz(const Program &program, const FuzzOptions &o) -> int
  {
    std::string why;
    std::vector<Case> cases = all_cases(why);
    if (!why.empty())
      return fail(why);
    erase_if(cases, [&](const Case &c) { return !c.program.empty() && c.program != program.name; });
    if (cases.empty())
      return fail("there are no cases to start from. 'auxid help cases' shows how to write some");
    const Args command = {fs::absolute(program.file).string()};
    Args other;
    if (!o.against.empty())
    {
      BumpPtrAllocator memory;
      StringSaver saver(memory);
      SmallVector<const char *> words;
      cl::TokenizeGNUCommandLine(o.against, saver, words);
      // Each run has a folder of its own, so a file of the project needs its whole path.
      for (const char *w : words)
        other.push_back(fs::exists(w) ? fs::absolute(w).string() : std::string(w));
      const auto found = other.empty() ? std::nullopt : av::find_program(other[0]);
      if (!found)
        return fail("there is no program '" + (other.empty() ? o.against : other[0]) + "' to compare with");
      other[0] = *found;
    }
    // A run is mostly waiting for the system, and each input needs two.
    const size_t at_once = std::clamp<size_t>(std::thread::hardware_concurrency() / 2, 2, 8);
    std::vector<Case> usual = usual_changes(cases);
    Changer changer(cases, o.seed);
    std::vector<Problem> problems;
    std::set<std::string> known;
    std::set<std::string> shapes;
    size_t told = 0; // Of the usual ones.
    size_t ran = 0;
    size_t refused = 0;
    size_t slow = 0;
    auto until = Clock::now() + std::chrono::seconds(o.seconds);
    // If the other program fails on what is written in a case, nothing can be compared with it.
    bool other_broke = false;
    size_t broken = 0;
    std::string how_it_broke;
    while (Clock::now() < until && problems.size() < MOST_PROBLEMS && !other_broke)
    {
      std::vector<Case> next;
      const size_t as_written = cases.size() - std::min(told, cases.size());
      // What is written in the cases first, and then both kinds in turn.
      while (next.size() < at_once)
        if (told < usual.size() && (told < cases.size() || next.size() % 2 == 0))
          next.push_back(usual[told++]);
        else
          next.push_back(changer.next());
      std::vector<Verdict> verdicts = judge(next, command, other);
      ran += next.size();
      for (size_t i = 0; i < next.size() && problems.size() < MOST_PROBLEMS; ++i)
      {
        refused += verdicts[i].mine.code != 0;
        if (verdicts[i].kind == Kind::Fine && shapes.insert(shape_of(verdicts[i].mine, next[i])).second)
          changer.keep(next[i]);
        slow += verdicts[i].kind == Kind::OtherSlow;
        if (verdicts[i].kind == Kind::OtherBroke && i >= as_written)
        {
          ++broken;
          if (how_it_broke.empty())
            how_it_broke = last_line(verdicts[i].other);
          continue;
        }
        if (verdicts[i].kind == Kind::Fine || verdicts[i].kind == Kind::OtherSlow ||
            !known.insert(looks_of(verdicts[i], next[i])).second)
          continue;
        if (verdicts[i].mine.code == -1)
          return fail("cannot run " + program.file.string() + ": " + verdicts[i].mine.why);
        std::string looks = looks_of(verdicts[i], next[i]);
        Problem p{std::move(next[i]), std::move(verdicts[i]), std::move(looks)};
        const auto before = Clock::now();
        shrink(p, command, other, at_once);
        until += Clock::now() - before;
        problems.push_back(std::move(p));
        print(problems.back(), program, !other.empty(), problems.size());
        other_broke = problems.back().verdict.kind == Kind::OtherBroke;
        if (other_broke)
          break;
        outs().flush();
      }
    }
    if (broken > 0)
      outs() << "on " << broken << " inputs, the program to compare with failed itself, first with " << how_it_broke
             << "\n";
    if (slow > 0)
      outs() << "on " << slow << " inputs, the program to compare with was too slow\n";
    const bool ok = problems.empty();
    outs() << (o.agent ? std::string("fuzz: ") + (ok ? "PASSED, " : "FAILED, ")
                       : paint(ok ? Color::Green : Color::Red, ok ? "PASSED" : "FAILED") + ": ")
           << problems.size() << (problems.size() == 1 ? " problem" : " problems") << " in " << ran
           << " inputs, made from " << cases.size() << (cases.size() == 1 ? " case" : " cases")
           << ". The exit code was not 0 for " << refused << "\n";
    return ok ? 0 : 1;
  }
} // namespace cli
