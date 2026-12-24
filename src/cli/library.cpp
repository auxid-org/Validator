// auxid: finds declarations and their comments in the source of Auxid.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#include "library.hpp"

#include <clang/Basic/LangOptions.h>
#include <clang/Lex/Lexer.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/StringExtras.h>
#include <llvm/ADT/StringRef.h>

#include <algorithm>

using llvm::StringRef;

namespace cli
{
  namespace
  {
    struct Piece
    {
      clang::tok::TokenKind kind;
      StringRef text;
      size_t at = 0;
      int line = 0;
      bool new_line = false;

      auto is(StringRef what) const -> bool
      {
        return text == what;
      }
    };

    auto split(const std::string &text) -> std::vector<Piece>
    {
      clang::LangOptions language;
      language.CPlusPlus = language.CPlusPlus20 = language.LineComment = language.Bool = true;
      clang::Lexer lexer(clang::SourceLocation(), language, text.data(), text.data(), text.data() + text.size());
      lexer.SetCommentRetentionState(true);
      std::vector<Piece> all;
      clang::Token t;
      size_t counted = 0;
      int line = 1;
      bool directive = false;

      // Some code is only for Auxid without an operating system. Who needs that has to look into the source.
      struct Branch
      {
        bool other; // What follows #else is that code, and not what follows #if.
        bool skipped;
      };

      std::vector<Branch> branches;
      const auto enter = [&](StringRef l) {
        l = l.ltrim("# \t");
        if (l.starts_with("if"))
          branches.push_back(
              {l.trim() == "if !AUXID_FREESTANDING", l.starts_with("if AUXID_FREESTANDING") && !l.contains("||")});
        else if (branches.empty())
          return;
        else if (l.starts_with("endif"))
          branches.pop_back();
        else if (l.starts_with("el"))
          branches.back().skipped = branches.back().other;
      };
      while (true)
      {
        const bool end = lexer.LexFromRawLexer(t);
        if (t.is(clang::tok::eof))
          return all;
        const auto at = static_cast<size_t>(lexer.getBufferLocation() - text.data()) - t.getLength();
        line += static_cast<int>(
            std::count(text.begin() + static_cast<long>(counted), text.begin() + static_cast<long>(at), '\n'));
        counted = at;
        // Both sides of an #if are read. A #define can go over several lines, which the lexer joins.
        if (t.isAtStartOfLine())
        {
          directive = t.is(clang::tok::hash);
          if (directive)
            enter(StringRef(text).substr(at).split('\n').first);
        }
        if (!directive && llvm::none_of(branches, [](const Branch &b) { return b.skipped; }))
          all.push_back({t.getKind(), StringRef(text).substr(at, t.getLength()), at, line, t.isAtStartOfLine()});
        if (end)
          return all;
      }
    }

    class Scanner
    {
      const std::string &m_file;
      std::vector<Piece> m_all;
      std::vector<Declaration> m_found;
      size_t m_at = 0;

      struct Scope
      {
        std::string name;
        bool is_class = false;
        bool shown = true;   // Exported, and public now.
        bool hidden = false; // Nothing in it is ever shown.
      };

  public:
      Scanner(const std::string &file, const std::string &text) : m_file(file), m_all(split(text))
      {
      }

      auto run() -> std::vector<Declaration>
      {
        scan({"", false, false});
        return std::move(m_found);
      }

  private:
      // After the bracket that closes the one at `i`.
      auto skip(size_t i) const -> size_t
      {
        int depth = 0;
        for (; i < m_all.size(); ++i)
        {
          const Piece &p = m_all[i];
          if (p.is("(") || p.is("{") || p.is("["))
            ++depth;
          else if ((p.is(")") || p.is("}") || p.is("]")) && --depth == 0)
            return i + 1;
        }
        return i;
      }

      auto skip_angles(size_t i) const -> size_t
      {
        int depth = 0;
        for (; i < m_all.size(); ++i)
        {
          const Piece &p = m_all[i];
          if (p.is("("))
          {
            i = skip(i) - 1;
            continue;
          }
          if (p.is("<"))
            ++depth;
          else if (p.is(">"))
            --depth;
          else if (p.is(">>"))
            depth -= 2;
          if (depth <= 0)
            return i + 1;
        }
        return i;
      }

      auto word(size_t i) const -> bool
      {
        return i < m_all.size() && m_all[i].kind == clang::tok::raw_identifier;
      }

      auto comment_above(size_t first) const -> std::string
      {
        std::vector<StringRef> lines;
        int next = m_all[first].line;
        for (size_t i = first; i-- > 0;)
        {
          const Piece &p = m_all[i];
          if (p.kind != clang::tok::comment || !p.new_line || p.line != next - 1 || !p.text.starts_with("//"))
            break;
          next = p.line;
          lines.push_back(p.text.ltrim('/').trim());
        }
        std::string out;
        for (const StringRef l : llvm::reverse(lines))
        {
          if (l.starts_with("SAFETY:")) // For whoever changes the code, and not for who uses it.
            break;
          if (!l.empty() && l.find_first_not_of("-= ") != StringRef::npos)
            out += (out.empty() ? "" : "\n") + l.str();
        }
        return out;
      }

      // The text of a declaration on as few lines as it needs.
      auto text_of(size_t first, size_t end) const -> std::string
      {
        std::string out;
        size_t last = 0;
        for (size_t i = first; i < end; ++i)
        {
          // How it is made inside is nothing for a caller.
          if (m_all[i].kind == clang::tok::comment || m_all[i].is("AU_UNSAFE") || m_all[i].is("AUXID_API"))
            continue;
          if (!out.empty() && last != 0 && m_all[i].at != last)
            out += ' ';
          out += m_all[i].text;
          last = m_all[i].at + m_all[i].text.size();
        }
        return out;
      }

      auto add(const Scope &scope, size_t first, size_t end, std::string name, bool is_class, std::string alias = "")
          -> void
      {
        if (!scope.shown || name.empty())
          return;
        m_found.push_back({scope.name, std::move(name), text_of(first, end), comment_above(first), m_file,
                           m_all[first].line, is_class, std::move(alias)});
      }

      // Reads what is in a namespace or class, up to its }.
      auto scan(Scope scope) -> void
      {
        while (m_at < m_all.size())
        {
          const Piece &p = m_all[m_at];
          if (p.kind == clang::tok::comment || p.is(";"))
          {
            ++m_at;
            continue;
          }
          if (p.is("}"))
          {
            ++m_at;
            return;
          }
          if (scope.is_class && m_at + 1 < m_all.size() && m_all[m_at + 1].is(":") &&
              (p.is("public") || p.is("private") || p.is("protected")))
          {
            scope.shown = p.is("public") && !scope.hidden;
            m_at += 2;
            continue;
          }
          statement(scope);
        }
      }

      auto statement(const Scope &scope) -> void
      {
        const size_t first = m_at;
        size_t i = first;
        const bool exported = m_all[i].is("export");
        Scope here = scope;
        if (exported)
        {
          here.shown = true;
          ++i;
        }
        if (m_all[i].is("namespace") || (m_all[i].is("inline") && i + 1 < m_all.size() && m_all[i + 1].is("namespace")))
        {
          std::string name = scope.name;
          for (; i < m_all.size() && !m_all[i].is("{") && !m_all[i].is(";") && !m_all[i].is("="); ++i)
            if (word(i) && !m_all[i].is("namespace") && !m_all[i].is("inline"))
              name += (name.empty() ? "" : "::") + m_all[i].text.str();
          if (i < m_all.size() && m_all[i].is("{"))
          {
            m_at = i + 1;
            const bool inside = StringRef(name).ends_with("detail") || StringRef(name).ends_with("internal");
            scan({name, false, here.shown && !inside});
            return;
          }
          to_end(i);
          return;
        }
        // Over what comes before the declaration itself.
        while (i < m_all.size())
        {
          if (m_all[i].is("template") && i + 1 < m_all.size() && m_all[i + 1].is("<"))
            i = skip_angles(i + 1);
          else if (m_all[i].is("["))
            i = skip(i);
          else if (m_all[i].kind == clang::tok::comment)
            ++i;
          else if (m_all[i].is("requires"))
          {
            ++i; // Only `requires(...)` and `requires name<...>`, joined with && and ||.
            while (i < m_all.size())
            {
              while (word(i) || m_all[i].is("::") || m_all[i].is("!"))
                ++i;
              i = m_all[i].is("(") ? skip(i) : m_all[i].is("<") ? skip_angles(i) : i;
              if (i >= m_all.size() || (!m_all[i].is("&&") && !m_all[i].is("||")))
                break;
              ++i;
            }
          }
          else
            break;
        }
        if (i >= m_all.size())
        {
          m_at = i;
          return;
        }
        if (m_all[i].is("friend") || m_all[i].is("static_assert") || m_all[i].is("import") || m_all[i].is("module") ||
            m_all[i].is("extern"))
        {
          to_end(i);
          return;
        }
        if (m_all[i].is("using"))
        {
          std::string name = word(i + 1) ? m_all[i + 1].text.str() : "";
          std::string alias;
          size_t end = i + 1;
          const bool is_alias = end + 1 < m_all.size() && m_all[end + 1].is("=");
          for (; end < m_all.size() && !m_all[end].is(";"); ++end)
            if (!is_alias && word(end)) // using std::span;
              name = m_all[end].text.str();
          if (is_alias)
            for (size_t k = i + 3; k < end && !m_all[k].is("<"); ++k)
              if (word(k) || m_all[k].is("::"))
                alias += m_all[k].is("typename") ? "" : m_all[k].text.str();
          if (name != "namespace" && !(word(i + 1) && m_all[i + 1].is("namespace")))
            add(here, first, end, name, false, alias);
          m_at = end;
          return;
        }
        const bool is_enum = m_all[i].is("enum");
        if (is_enum || m_all[i].is("class") || m_all[i].is("struct") || m_all[i].is("union"))
        {
          std::string name;
          size_t k = i + 1;
          size_t head = 0; // Where the bases start.
          for (; k < m_all.size() && !m_all[k].is("{") && !m_all[k].is(";"); ++k)
          {
            if (m_all[k].is("("))
              k = skip(k) - 1;
            else if (m_all[k].is("["))
              k = skip(k) - 1;
            else if (m_all[k].is("<"))
              k = skip_angles(k) - 1;
            else if (m_all[k].is(":"))
              head = k;
            else if (head == 0 && word(k) && !m_all[k].is("final") && !m_all[k].is("class") && !m_all[k].is("struct") &&
                     !(k + 1 < m_all.size() && m_all[k + 1].is("(")))
              name = m_all[k].text.str();
          }
          if (k >= m_all.size() || m_all[k].is(";"))
          {
            m_at = k; // Only announced here.
            return;
          }
          const std::string inside = scope.name + (scope.name.empty() ? "" : "::") + name;
          if (is_enum)
          {
            m_at = skip(k);
            add(here, first, m_at, name, false);
            return;
          }
          add(here, first, k, name, true);
          m_at = k + 1;
          scan({inside, true, here.shown && !m_all[i].is("class"), !here.shown});
          return;
        }
        // A function or a variable.
        std::string name;
        bool function = false;
        bool elsewhere = false; // `auto String::size() const` is only the body.
        size_t k = i;
        for (; k < m_all.size(); ++k)
        {
          const Piece &p = m_all[k];
          if (p.is("[") || p.is("{"))
          {
            if (p.is("{"))
              break;
            k = skip(k) - 1;
            continue;
          }
          if (p.is(";") || p.is("=") || p.is(":"))
            break;
          if (p.is("operator"))
          {
            name = "operator";
            for (++k; k < m_all.size() && (!m_all[k].is("(") || name == "operator"); ++k)
              name += (word(k) ? " " : "") + m_all[k].text.str() + (m_all[k].is("(") ? ")" : "");
            if (name == "operator()" && k < m_all.size() && m_all[k].is(")"))
              ++k;
            function = true;
          }
          if (k < m_all.size() && m_all[k].is("("))
          {
            const Piece &before = m_all[k - 1];
            const bool marks = before.text.starts_with("AU_") || before.is("explicit") || before.is("alignas") ||
                               before.is("decltype") || before.is("noexcept") || before.is("requires");
            if (!function && !marks)
            {
              name = (k >= 2 && m_all[k - 2].is("~") ? "~" : "") + before.text.str();
              elsewhere = k >= 2 && (m_all[k - 2].is("::") || (m_all[k - 2].is("~") && m_all[k - 3].is("::")));
              function = true;
            }
            k = skip(k) - 1;
            continue;
          }
          if (!function && word(k))
            name = p.text.str();
        }
        size_t end = k;
        const bool constant = !function && k < m_all.size() && !m_all[k].is(":");
        to_end(k, function);
        if (constant && !StringRef(name).starts_with("AU_"))
          for (end = k; end < m_all.size() && !m_all[end].is(";") && end < m_at; ++end)
            ;
        // = default and = delete say something about the function.
        if (function && k + 1 < m_all.size() && m_all[k].is("="))
          end = std::min(k + 2, m_all.size());
        if (!elsewhere)
          add(here, first, end, name, false);
      }

      // Goes on after the declaration that ends at the next ; or with the body of a function.
      auto to_end(size_t i, bool function = false) -> void
      {
        bool members = false; // In `: m_a{x}, m_b(y) {`.
        for (; i < m_all.size(); ++i)
        {
          const Piece &p = m_all[i];
          if (p.is(";"))
            break;
          if (p.is("}"))
          {
            m_at = i;
            return;
          }
          if (p.is(":"))
            members = true;
          else if (p.is("(") || p.is("["))
            i = skip(i) - 1;
          else if (p.is("{"))
          {
            const Piece &before = m_all[i - 1];
            const bool value = !function || (members && (word(i - 1) || before.is(">")));
            i = skip(i) - 1;
            if (!value)
              break;
          }
        }
        m_at = std::min(i + 1, m_all.size());
      }
    };

    // The macros of a header. Later ones of the same name are for when nothing is checked.
    auto macros_in(const std::string &file, StringRef text, std::vector<Declaration> &all) -> void
    {
      llvm::SmallVector<StringRef> lines;
      text.split(lines, '\n');
      // validator.hpp explains its macros in a table at the top: how to write it, two spaces or more, and what it
      // means.
      std::string last;
      for (size_t i = 0; i < lines.size(); ++i)
      {
        StringRef l = lines[i];
        if (!l.consume_front("//   "))
        {
          last.clear();
          continue;
        }
        const size_t name_at = l.find("AU_");
        const auto [usage, meaning] = l.split("  ");
        if (l.starts_with(" ") && !last.empty())
          all.back().comment += " " + l.trim().str();
        else if (name_at < usage.size())
        {
          last = usage.substr(name_at).take_while([](char c) { return llvm::isAlnum(c) || c == '_'; }).str();
          all.push_back({"", last, usage.str(), meaning.trim().str(), file, static_cast<int>(i + 1), false, ""});
        }
      }
      for (size_t i = 0; i < lines.size(); ++i)
      {
        StringRef l = lines[i].trim();
        if (!l.consume_front("#"))
          continue;
        l = l.ltrim();
        if (!l.consume_front("define "))
          continue;
        const StringRef name = l.ltrim().take_while([](char c) { return llvm::isAlnum(c) || c == '_'; });
        if (!name.starts_with("AU_") || name.starts_with("AU_VALIDATOR") || name.ends_with("_IMPL"))
          continue;
        const StringRef after = l.ltrim().drop_front(name.size());
        std::string shown = name.str();
        if (after.starts_with("("))
          shown += after.take_front(after.find(')') + 1);
        std::string comment;
        for (size_t k = i; k-- > 0 && lines[k].trim().starts_with("//");)
          comment = lines[k].trim().ltrim('/').trim().str() + (comment.empty() ? "" : "\n") + comment;
        const auto known = llvm::find_if(all, [&](const Declaration &d) { return d.scope.empty() && d.name == name; });
        if (known == all.end())
          all.push_back({"", name.str(), shown, comment, file, static_cast<int>(i + 1), false, ""});
        else if (known->comment.empty())
          known->comment = comment;
      }
    }
  } // namespace

  auto declarations_in(const std::string &file, const std::string &text) -> std::vector<Declaration>
  {
    std::vector<Declaration> all;
    if (StringRef(file).ends_with(".hpp"))
      macros_in(file, text, all);
    else
      all = Scanner(file, text).run();
    return all;
  }
} // namespace cli
