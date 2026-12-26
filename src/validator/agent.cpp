// auxid-validator: output for AI agents, and what a change does to the checks.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#include "agent.hpp"
#include "rules.hpp"
#include "system.hpp"

#include <llvm/ADT/StringSet.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/Path.h>
#include <llvm/Support/Program.h>
#include <llvm/Support/Regex.h>
#include <llvm/Support/raw_ostream.h>

#include <algorithm>
#include <filesystem>

using namespace llvm;
namespace fs = std::filesystem;

namespace av
{
  namespace
  {
    auto one_line(std::string text) -> std::string
    {
      std::replace(text.begin(), text.end(), '\n', ' ');
      return text;
    }

    auto counted(size_t n, const std::string &what) -> std::string
    {
      return std::to_string(n) + " " + what + (n == 1 ? "" : "s");
    }

    auto order_of(const std::string &rule) -> int
    {
      const Rule *r = find_rule(rule);
      return r ? r->order : 3;
    }
  } // namespace

  auto print_agent(const Results &results, const AgentReport &report) -> void
  {
    // Reports that say the same about the same file become one line with all places.
    struct Line
    {
      const Diagnostic *first;
      std::string places;
      std::string notes;
    };

    std::vector<Line> lines;
    std::map<std::string, size_t> known;
    std::map<std::string, unsigned> counts;
    size_t warnings = 0;
    for (const Diagnostic &d : results.diagnostics)
    {
      ++counts[d.rule];
      warnings += d.error ? 0 : 1;
      std::string notes;
      constexpr size_t MOST = 10;
      for (size_t i = 0; i < d.notes.size() && i < MOST; ++i)
        notes += " | " + (d.notes[i].file == d.file ? "" : shorten(d.notes[i].file) + ":") +
                 std::to_string(d.notes[i].line) + " " + one_line(d.notes[i].text);
      if (d.notes.size() > MOST)
        notes += " | and " + std::to_string(d.notes.size() - MOST) + " more";
      const std::string place = std::to_string(d.line) + ":" + std::to_string(d.column);
      const auto [it, added] = known.emplace(d.file + "\n" + d.rule + "\n" + d.text + "\n" + notes, lines.size());
      if (added)
        lines.push_back({&d, place, notes});
      else
        lines[it->second].places += "," + place;
    }
    // The errors that others depend on come first, and the rest stays sorted by place.
    std::stable_sort(lines.begin(), lines.end(), [](const Line &a, const Line &b) {
      return std::pair(!a.first->error, order_of(a.first->rule)) < std::pair(!b.first->error, order_of(b.first->rule));
    });

    raw_ostream &out = outs();
    const size_t errors = results.diagnostics.size() - warnings;
    // Without a profile no code is checked, and an agent may read no further than the first word.
    const bool nothing = results.checked.empty() && report.skipped != 0;
    out << "validator: "
        << (!report.incomplete.empty()     ? "INCOMPLETE"
            : errors != 0 || report.failed ? "FAILED"
            : nothing                      ? "NOTHING CHECKED"
                                           : "PASSED")
        << ", " << counted(errors, "error") << ", " << counted(warnings, "warning") << ", "
        << counted(results.checked.size(), "Strict function") << " checked";
    if (report.skipped != 0)
      out << ", " << counted(report.skipped, "file") << " NOT borrow checked";
    out << "\n";
    if (!report.incomplete.empty())
      out << "incomplete: " << report.incomplete << "\n";

    std::map<std::string, unsigned> left_out;
    for (size_t i = 0; i < lines.size(); ++i)
    {
      const Diagnostic &d = *lines[i].first;
      if (report.limit != 0 && i >= report.limit)
        ++left_out[d.rule];
      else
        out << shorten(d.file) << ":" << lines[i].places << " " << (d.error ? "error " : "warning ") << d.rule << ": "
            << one_line(d.text) << lines[i].notes << "\n";
    }
    if (!left_out.empty())
    {
      out << "left out, use --limit=0 to see them:";
      for (const auto &[rule, n] : left_out)
        out << " " << rule << " " << n;
      out << "\n";
    }
    for (const std::string &s : report.summaries)
      out << s << "\n";
    if (counts.empty())
      return;
    out << "\nrules:\n";
    for (const auto &[name, n] : counts)
      if (const Rule *r = find_rule(name))
        out << name << " (" << n << "): " << r->why << " Fix: " << r->fix << "\n";
    const bool first = std::any_of(counts.begin(), counts.end(), [](const auto &c) { return order_of(c.first) < 3; });
    if (first && counts.size() > 1)
      out << "Fix from the top and run the validator again, because the first reports can hide or cause others.\n";
  }

  namespace
  {
    // What `git` prints, or nothing if it fails. `why` gets its message then.
    auto git(const std::vector<std::string> &args, std::string &why) -> std::optional<std::string>
    {
      const auto program = find_program("git");
      if (!program)
      {
        why = "git was not found";
        return std::nullopt;
      }
      SmallString<128> out;
      SmallString<128> err;
      if (sys::fs::createTemporaryFile("auxid", "txt", out) || sys::fs::createTemporaryFile("auxid", "txt", err))
      {
        why = "cannot create a temporary file";
        return std::nullopt;
      }
      std::vector<StringRef> all = {"git", "-c", "core.quotepath=off"};
      all.insert(all.end(), args.begin(), args.end());
      const int code = sys::ExecuteAndWait(*program, all, std::nullopt, {StringRef(), StringRef(out), StringRef(err)});
      const auto text = MemoryBuffer::getFile(code == 0 ? out : err);
      std::string answer = text ? to_utf8((*text)->getBuffer()) : "";
      sys::fs::remove(out);
      sys::fs::remove(err);
      if (code == 0)
        return answer;
      why = one_line(StringRef(answer).trim().str());
      return std::nullopt;
    }

    struct Mark
    {
      std::string file;
      unsigned line;
      std::string text;
    };

    // Counts what was added and removed, so that code that only moved is not reported.
    struct Marks
    {
      std::map<std::string, std::vector<Mark>> added;
      std::map<std::string, std::vector<Mark>> removed;
    };

    auto is_code(StringRef file) -> bool
    {
      static const StringSet<> KINDS = {".cpp", ".hpp", ".h",   ".cc",  ".hh",   ".cxx",
                                        ".hxx", ".ixx", ".inl", ".ipp", ".cppm", ".tpp"};
      return KINDS.contains(sys::path::extension(file));
    }

    auto is_build(StringRef file) -> bool
    {
      const StringRef name = sys::path::filename(file);
      return name == "CMakeLists.txt" || name == "CMakePresets.json" || name.ends_with(".cmake") ||
             name.ends_with(".yml") || name.ends_with(".yaml");
    }

    // Every place in a line that changes what is checked.
    auto find_marks(StringRef file, StringRef line, unsigned at, std::map<std::string, std::vector<Mark>> &to) -> void
    {
      static const Regex code(
          "AU_(TRUSTED|UNSAFE|SEND|SYNC|SORTABLE|IN|LIFETIME|PROFILE|REQUIRES|ENSURES|INVARIANT|ASSERT|EXAMPLE|PROVEN|"
          "NEEDS_TRUSTED|NEEDS_SEND|NEEDS_SYNC|CALLED_LATER|NULL_TERMINATED)([^A-Za-z0-9_]|$)");
      static const Regex build(
          "(-f(no-)?sanitize[a-z-]*=[a-z0-9,-]*|-f(no-)?finite-loops|-f(no-)?stack-clash-"
          "protection|-W(no-)?(error=|no-error=)?frame-larger-than(=[0-9]+)?|-ffast-math|-ffinite-math-"
          "only|_HARDENING[A-Z_]*|_GLIBCXX_ASSERTIONS|auxid-validator|auxid validate|"
          "--compliance=[a-z]+|--sanitize)");
      const bool source = is_code(file);
      if (!source && !is_build(file))
        return;
      if (source)
      {
        line = line.split("//").first;
        if (line.ltrim().starts_with("#"))
          return;
      }
      SmallVector<StringRef> m;
      while ((source ? code : build).match(line, &m))
      {
        const size_t start = m[0].data() - line.data();
        std::string text = m[source ? 0 : 1].str();
        if (source)
        {
          text = "AU_" + m[1].str();
          // With what is in the parentheses, as far as it is on this line.
          StringRef rest = line.substr(start + text.size());
          if (rest.starts_with("("))
          {
            int depth = 0;
            size_t end = 0;
            for (; end < rest.size(); ++end)
              if ((depth += rest[end] == '(' ? 1 : rest[end] == ')' ? -1 : 0) == 0)
                break;
            text += rest.take_front(end + 1).str();
          }
        }
        to[text].push_back({file.str(), at, text});
        line = line.drop_front(start + std::max<size_t>(text.size(), 1));
      }
    }
  } // namespace

  auto find_silenced(Results &results, const std::string &commit) -> std::string
  {
    std::string why;
    if (commit.empty() || commit[0] == '-')
      return "--since needs a commit";
    const auto top = git({"rev-parse", "--show-toplevel"}, why);
    if (!top)
      return why;
    const std::string root = StringRef(*top).trim().str();
    // Before the first commit, everything is new.
    std::string from = commit;
    if (std::string none; commit == "HEAD" && !git({"-C", root, "rev-parse", "--verify", "--quiet", "HEAD"}, none))
      if (const auto empty = git({"-C", root, "hash-object", "-t", "tree", "--stdin"}, why))
        from = StringRef(*empty).trim().str();
    const auto diff = git({"-C", root, "diff", "-U0", "--no-color", "--no-ext-diff", "--no-textconv", "--no-renames",
                           "--src-prefix=a/", "--dst-prefix=b/", from, "--"},
                          why);
    const auto fresh = git({"-C", root, "ls-files", "--others", "--exclude-standard"}, why);
    if (!diff || !fresh)
      return why;

    Marks marks;
    SmallVector<StringRef> lines;
    StringRef(*diff).split(lines, '\n');
    static const Regex hunk("^@@ -[0-9,]+ \\+([0-9]+)(,([0-9]+))? @@");
    std::string before;
    std::string after;
    unsigned at = 0;
    bool header = true;
    for (const StringRef l : lines)
    {
      SmallVector<StringRef> m;
      if (l.starts_with("diff --git "))
        header = true;
      else if (header && l.starts_with("--- "))
        before = l.drop_front(4).rtrim().str();
      else if (header && l.starts_with("+++ "))
        after = l.drop_front(4).rtrim().str();
      else if (hunk.match(l, &m))
      {
        m[1].getAsInteger(10, at);
        at = std::max(at, 1U);
        header = false;
      }
      else if (!header && l.starts_with("-") && StringRef(before).starts_with("a/"))
        find_marks(before.substr(2), l.drop_front(), after == "/dev/null" ? 1 : at, marks.removed);
      else if (!header && l.starts_with("+") && StringRef(after).starts_with("b/"))
        find_marks(after.substr(2), l.drop_front(), at++, marks.added);
    }
    lines.clear();
    StringRef(*fresh).split(lines, '\n', -1, false);
    for (const StringRef f : lines)
      if (is_code(f) || is_build(f))
        if (const auto text = MemoryBuffer::getFile(root + "/" + f))
        {
          SmallVector<StringRef> all;
          (*text)->getBuffer().split(all, '\n');
          for (unsigned i = 0; i < all.size(); ++i)
            find_marks(f, all[i], i + 1, marks.added);
        }

    const auto say = [&](const Mark &m, const std::string &text) {
      results.diagnostics.push_back({root + "/" + m.file, m.line, 1, false, "silenced", text, {}});
    };
    // The same mark on both sides is code that moved, or a line that changed around it.
    std::set<std::string> texts;
    for (const auto *side : {&marks.added, &marks.removed})
      for (const auto &[text, places] : *side)
        texts.insert(text);
    std::map<std::pair<std::string, std::string>, bool> gained; // The file and the kind, for lifetimes that changed.
    for (const std::string &text : texts)
      if (StringRef(text).starts_with("AU_IN") && marks.added[text].size() > marks.removed[text].size())
        for (const Mark &m : marks.added[text])
          gained[{m.file, "AU_IN"}] = true;
    for (const std::string &text : texts)
    {
      const auto &in = marks.added[text];
      const auto &out = marks.removed[text];
      const StringRef name = StringRef(text).split('(').first;
      const bool grants = name == "AU_TRUSTED" || name == "AU_UNSAFE" || name == "AU_SEND" || name == "AU_SYNC" ||
                          name == "AU_SORTABLE" || text == "AU_IN(static)" ||
                          (name == "AU_PROFILE" && !StringRef(text).contains("strict")) || text == "--compliance=off" ||
                          StringRef(text).starts_with("-fsanitize-recover") ||
                          StringRef(text).starts_with("-fno-sanitize") || text == "-ffinite-loops" ||
                          text == "-fno-stack-clash-protection" || StringRef(text).starts_with("-Wno-") ||
                          text == "-ffast-math" || text == "-ffinite-math-only";
      for (size_t i = out.size(); grants && i < in.size(); ++i)
        say(in[i], "new since " + commit + ": " + text);
      for (size_t i = in.size(); !grants && i < out.size(); ++i)
        say(out[i], (name == "AU_IN" && gained.count({out[i].file, "AU_IN"}) ? "changed since " : "gone since ") +
                        commit + ": " + text);
    }
    return "";
  }
} // namespace av
