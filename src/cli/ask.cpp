// auxid: questions to the person at the terminal.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#include "ask.hpp"

#include "paint.hpp"

#include <llvm/Support/Locale.h>
#include <llvm/Support/raw_ostream.h>

#include <algorithm>
#include <cstdlib>

#ifndef _WIN32
#  include <csignal>
#  include <sys/ioctl.h>
#  include <termios.h>
#  include <unistd.h>
#endif

using av::Color, av::paint, av::sign;
using llvm::StringRef;

namespace cli
{
  namespace
  {
    auto variable(const char *name) -> StringRef
    {
      const char *value = std::getenv(name);
      return value ? value : "";
    }
  } // namespace

#ifdef _WIN32
  // Everything can be given as an option there.
  auto can_ask() -> bool
  {
    return false;
  }

  auto ask_text(const std::string &, const std::string &, const std::string &,
                const std::function<std::string(const std::string &)> &) -> std::optional<std::string>
  {
    return std::nullopt;
  }

  auto ask_choice(const std::string &, const std::vector<Choice> &, size_t) -> std::optional<size_t>
  {
    return std::nullopt;
  }
#else
  namespace
  {
    termios g_before; // Only used while a question is open.
    volatile std::sig_atomic_t g_open = 0;

    auto restore() -> void
    {
      if (!g_open)
        return;
      g_open = 0;
      tcsetattr(STDIN_FILENO, TCSANOW, &g_before);
      constexpr char SHOW[] = "\x1b[?25h";
      (void) !write(STDOUT_FILENO, SHOW, sizeof(SHOW) - 1);
    }

    auto stopped(int signal) -> void
    {
      restore();
      std::signal(signal, SIG_DFL);
      raise(signal);
    }

    // While it exists, keys arrive one by one and are not shown.
    class Keys
    {
      std::string m_left; // Read, but not used yet.
      bool m_works = false;

  public:
      Keys()
      {
        if (tcgetattr(STDIN_FILENO, &g_before) != 0)
          return;
        termios now = g_before;
        now.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO | ISIG | IEXTEN);
        now.c_iflag &= ~static_cast<tcflag_t>(IXON);
        now.c_cc[VMIN] = 1;
        now.c_cc[VTIME] = 0;
        g_open = 1;
        for (const int s : {SIGTERM, SIGHUP, SIGINT})
          std::signal(s, stopped);
        m_works = tcsetattr(STDIN_FILENO, TCSADRAIN, &now) == 0;
      }

      ~Keys()
      {
        restore();
        for (const int s : {SIGTERM, SIGHUP, SIGINT})
          std::signal(s, SIG_DFL);
      }

      Keys(const Keys &) = delete;
      auto operator=(const Keys &) -> Keys & = delete;

      auto works() const -> bool
      {
        return m_works;
      }

      // A letter in UTF-8, or "up", "down", "enter", "back", "clear" or "quit". Empty for keys that mean nothing here.
      auto next() -> std::string
      {
        const int c = byte(true);
        if (c < 0 || c == 3 || c == 4)
          return "quit";
        if (c == '\r' || c == '\n')
          return "enter";
        if (c == 127 || c == 8)
          return "back";
        if (c == 21)
          return "clear";
        if (c == 14)
          return "down";
        if (c == 16)
          return "up";
        if (c == 27)
          return sequence();
        if (c < 32)
          return {};
        std::string letter(1, static_cast<char>(c));
        const int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        for (int i = 0; i < more; ++i)
          if (const int d = byte(true); d >= 0)
            letter += static_cast<char>(d);
        return letter;
      }

  private:
      auto byte(bool wait) -> int
      {
        if (m_left.empty())
        {
          if (!wait)
          {
            // An arrow key sends all its bytes at once, and the key Escape only one.
            fd_set in;
            FD_ZERO(&in);
            FD_SET(STDIN_FILENO, &in);
            timeval time{0, 50000};
            if (select(STDIN_FILENO + 1, &in, nullptr, nullptr, &time) <= 0)
              return -1;
          }
          char buffer[256];
          const ssize_t n = ::read(STDIN_FILENO, buffer, sizeof(buffer));
          if (n <= 0)
            return -1;
          m_left.assign(buffer, static_cast<size_t>(n));
        }
        const auto c = static_cast<unsigned char>(m_left.front());
        m_left.erase(0, 1);
        return c;
      }

      auto sequence() -> std::string
      {
        const int first = byte(false);
        if (first < 0)
          return "quit";
        if (first != '[' && first != 'O')
          return {};
        int c = byte(false);
        while (c >= 0 && (c < '@' || c > '~'))
          c = byte(false);
        return c == 'A' ? "up" : c == 'B' ? "down" : "";
      }
    };

    auto columns() -> size_t
    {
      winsize size{};
      return ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col > 0 ? size.ws_col : 80;
    }

    auto width(StringRef text) -> size_t
    {
      const int n = llvm::sys::locale::columnWidth(text);
      return n < 0 ? text.size() : static_cast<size_t>(n);
    }

    // Draws over what it drew before.
    class Screen
    {
      size_t m_rows = 0;

  public:
      struct Line
      {
        std::string shown; // With colors,
        std::string plain; // and without them.
      };

      auto draw(const std::vector<Line> &lines) -> void
      {
        clear();
        const size_t wide = columns();
        for (const Line &l : lines)
        {
          llvm::outs() << l.shown << "\n";
          m_rows += std::max<size_t>(1, (width(l.plain) + wide - 1) / wide);
        }
        llvm::outs().flush();
      }

      auto clear() -> void
      {
        if (m_rows != 0)
          llvm::outs() << "\x1b[" << m_rows << "A\r\x1b[J";
        m_rows = 0;
      }
    };

    auto asked(const std::string &question) -> Screen::Line
    {
      const std::string s = sign("◆", "?");
      return {paint(Color::Cyan, s) + " " + paint(Color::Bold, question), s + " " + question};
    }

    auto answered(Screen &screen, const std::string &question, const std::string &answer) -> void
    {
      screen.clear();
      llvm::outs() << paint(Color::Green, sign("✓", "-")) << " " << question << "  "
                   << (answer.empty() ? paint(Color::Dim, "(empty)") : paint(Color::Dim, answer)) << "\n";
      llvm::outs().flush();
    }
  } // namespace

  auto can_ask() -> bool
  {
    return isatty(STDIN_FILENO) && isatty(STDOUT_FILENO) && variable("TERM") != "dumb" && !variable("TERM").empty() &&
           variable("CI").empty();
  }

  auto ask_text(const std::string &question, const std::string &hint, const std::string &before,
                const std::function<std::string(const std::string &)> &wrong) -> std::optional<std::string>
  {
    Keys keys;
    if (!keys.works())
      return std::nullopt;
    Screen screen;
    std::string text = before;
    std::string problem;
    while (true)
    {
      const std::string arrow = sign("›", ">");
      const std::string cursor = sign("▏", "_");
      std::vector<Screen::Line> lines = {asked(question)};
      lines.push_back({"  " + paint(Color::Cyan, arrow) + " " + text + paint(Color::Cyan, cursor) +
                           (text.empty() && !hint.empty() ? paint(Color::Dim, " " + hint) : ""),
                       "  " + arrow + " " + text + cursor + (text.empty() && !hint.empty() ? " " + hint : "")});
      if (!problem.empty())
        lines.push_back({"  " + paint(Color::Red, problem), "  " + problem});
      llvm::outs() << "\x1b[?25l";
      screen.draw(lines);
      const std::string key = keys.next();
      if (key == "quit")
        return std::nullopt;
      if (key == "enter")
      {
        text = StringRef(text).trim().str();
        problem = wrong(text);
        if (!problem.empty())
          continue;
        answered(screen, question, text);
        return text;
      }
      problem.clear();
      if (key == "back")
      {
        while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80)
          text.pop_back();
        if (!text.empty())
          text.pop_back();
      }
      else if (key == "clear")
        text.clear();
      else if (key != "up" && key != "down")
        text += key;
    }
  }

  auto ask_choice(const std::string &question, const std::vector<Choice> &choices, size_t at) -> std::optional<size_t>
  {
    Keys keys;
    if (!keys.works())
      return std::nullopt;
    Screen screen;
    size_t wide = 0;
    for (const Choice &c : choices)
      wide = std::max(wide, width(c.label));
    while (true)
    {
      std::vector<Screen::Line> lines = {asked(question)};
      for (size_t i = 0; i < choices.size(); ++i)
      {
        const auto &[label, note] = choices[i];
        const std::string mark = i == at ? sign("●", ">") : sign("○", " ");
        const std::string gap(wide - width(label) + 2, ' ');
        const std::string end = note.empty() ? "" : gap + note;
        lines.push_back(
            {"  " + (i == at ? paint(Color::Cyan, mark + " " + label) : mark + " " + label) + paint(Color::Dim, end),
             "  " + mark + " " + label + end});
      }
      const std::string help = sign("  ↑ ↓ to choose, Enter to take it", "  arrow keys to choose, Enter to take it");
      lines.push_back({paint(Color::Dim, help), help});
      llvm::outs() << "\x1b[?25l";
      screen.draw(lines);
      const std::string key = keys.next();
      if (key == "quit")
        return std::nullopt;
      if (key == "enter")
      {
        answered(screen, question, choices[at].label);
        return at;
      }
      if (key == "down" || key == "j" || key == "\t")
        at = (at + 1) % choices.size();
      if (key == "up" || key == "k")
        at = (at + choices.size() - 1) % choices.size();
    }
  }
#endif

  auto ask_yes(const std::string &question, bool yes) -> std::optional<bool>
  {
    const auto at = ask_choice(question, {{"Yes", ""}, {"No", ""}}, yes ? 0 : 1);
    return at ? std::optional(*at == 0) : std::nullopt;
  }
} // namespace cli
