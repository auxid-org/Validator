// auxid: reads the part of TOML that a project file needs.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#include "toml.hpp"

#include <llvm/ADT/StringExtras.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/ConvertUTF.h>

#include <set>

using llvm::StringRef;

namespace cli
{
  namespace
  {
    class Reader
    {
  public:
      Reader(StringRef text, std::string &why) : m_rest(text), m_why(why)
      {
      }

      auto read() -> std::optional<std::vector<Setting>>
      {
        m_rest.consume_front("\xEF\xBB\xBF");
        std::vector<Setting> settings;
        std::set<std::string> tables;
        std::set<std::pair<std::string, std::string>> keys;
        std::string table;
        while (skip_lines(), !m_rest.empty())
        {
          if (m_rest.consume_front("["))
          {
            if (m_rest.starts_with("["))
              return fail("a list of tables is not supported here");
            const auto name = key();
            if (!name)
              return std::nullopt;
            skip_blanks();
            if (!m_rest.consume_front("]"))
              return fail(m_rest.starts_with(".") ? "a table in a table is not supported here"
                                                  : "a ']' is missing after the name of the table");
            if (!tables.insert(*name).second)
              return fail("[" + *name + "] is here for the second time");
            table = *name;
          }
          else
          {
            Setting s;
            s.table = table;
            s.line = m_line;
            const auto name = key();
            if (!name)
              return std::nullopt;
            s.key = *name;
            skip_blanks();
            if (!m_rest.consume_front("="))
              return fail(m_rest.starts_with(".") ? "a key with a dot is not supported here. Use a [table]"
                                                  : "a '=' is missing after '" + s.key + "'");
            if (!keys.emplace(s.table, s.key).second)
              return fail("'" + s.key + "' is set for the second time");
            if (!value(s))
              return std::nullopt;
            settings.push_back(std::move(s));
          }
          skip_blanks();
          skip_comment();
          if (!m_rest.empty() && !m_rest.starts_with("\n") && !m_rest.starts_with("\r\n"))
            return fail("there is something after the end, where a new line has to start");
        }
        if (!m_why.empty())
          return std::nullopt;
        return settings;
      }

  private:
      StringRef m_rest;
      std::string &m_why;
      int m_line = 1;

      auto fail(const std::string &text) -> std::nullopt_t
      {
        if (m_why.empty())
          m_why = std::to_string(m_line) + ": " + text;
        return std::nullopt;
      }

      auto skip_blanks() -> void
      {
        m_rest = m_rest.ltrim(" \t");
      }

      auto skip_comment() -> void
      {
        if (m_rest.starts_with("#"))
          m_rest = m_rest.drop_front(std::min(m_rest.find_first_of("\r\n"), m_rest.size()));
      }

      // To the next thing that is not a blank, a comment or the end of a line.
      auto skip_lines() -> void
      {
        while (true)
        {
          skip_blanks();
          skip_comment();
          if (!m_rest.consume_front("\n") && !m_rest.consume_front("\r\n"))
            return;
          ++m_line;
        }
      }

      auto key() -> std::optional<std::string>
      {
        skip_blanks();
        if (m_rest.starts_with("\"") || m_rest.starts_with("'"))
          return string();
        const StringRef name = m_rest.take_while([](char c) { return llvm::isAlnum(c) || c == '_' || c == '-'; });
        if (name.empty())
          return fail("a name is missing here");
        m_rest = m_rest.drop_front(name.size());
        return name.str();
      }

      auto value(Setting &s) -> bool
      {
        skip_blanks();
        if (!m_rest.consume_front("["))
        {
          if (!m_rest.starts_with("\"") && !m_rest.starts_with("'"))
          {
            fail("'" + s.key + "' has to be a text in quotes, or a list of them");
            return false;
          }
          const auto text = string();
          if (text)
            s.values.push_back(*text);
          return text.has_value();
        }
        s.is_list = true;
        while (true)
        {
          skip_lines();
          if (m_rest.consume_front("]"))
            return true;
          if (!m_rest.starts_with("\"") && !m_rest.starts_with("'"))
          {
            fail(m_rest.empty() ? "a ']' is missing after the list '" + s.key + "'"
                                : "the list '" + s.key + "' can only hold texts in quotes");
            return false;
          }
          const auto text = string();
          if (!text)
            return false;
          s.values.push_back(*text);
          skip_lines();
          if (!m_rest.consume_front(",") && !m_rest.starts_with("]"))
          {
            fail("a ',' or a ']' is missing in the list '" + s.key + "'");
            return false;
          }
        }
      }

      auto string() -> std::optional<std::string>
      {
        if (m_rest.starts_with("\"\"\"") || m_rest.starts_with("'''"))
          return fail("a text of several lines is not supported here");
        const char quote = m_rest.front();
        m_rest = m_rest.drop_front();
        std::string text;
        while (!m_rest.empty())
        {
          const char c = m_rest.front();
          if ((static_cast<unsigned char>(c) < 0x20 && c != '\t') || c == 0x7F)
            break;
          m_rest = m_rest.drop_front();
          if (c == quote)
            return text;
          if (c != '\\' || quote == '\'')
            text += c;
          else if (!escape(text))
            return std::nullopt;
        }
        return fail(std::string("a ") + quote + " is missing at the end of a text");
      }

      auto escape(std::string &text) -> bool
      {
        static constexpr StringRef NAMES = "btnfr\"\\";
        static constexpr StringRef MEANS = "\b\t\n\f\r\"\\";
        const char c = m_rest.empty() ? '\0' : m_rest.front();
        if (const size_t at = NAMES.find(c); c != '\0' && at != StringRef::npos)
        {
          m_rest = m_rest.drop_front();
          text += MEANS[at];
          return true;
        }
        const size_t digits = c == 'u' ? 4 : c == 'U' ? 8 : 0;
        const StringRef number = m_rest.substr(1, digits);
        unsigned code = 0;
        char bytes[UNI_MAX_UTF8_BYTES_PER_CODE_POINT];
        char *end = bytes;
        if (digits == 0 || number.size() != digits || !llvm::all_of(number, llvm::isHexDigit) ||
            number.getAsInteger(16, code) || !llvm::ConvertCodePointToUTF8(code, end))
        {
          fail("this text has a \\ with something unknown after it. Write \\\\, or use '...' quotes");
          return false;
        }
        text.append(bytes, end);
        m_rest = m_rest.drop_front(1 + digits);
        return true;
      }
    };
  } // namespace

  auto read_toml(const std::string &text, std::string &why) -> std::optional<std::vector<Setting>>
  {
    why.clear();
    return Reader(text, why).read();
  }
} // namespace cli
