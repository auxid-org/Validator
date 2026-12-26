// auxid-validator: what Strict code may tell the compiler, through attributes, pragmas and macros.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#include "common.hpp"
#include "system.hpp"

#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Lex/Lexer.h>
#include <clang/Lex/Preprocessor.h>

using namespace clang;

namespace av
{
  namespace
  {
    constexpr const char *PROMISE = "nothing checks what this attribute promises";

    // Attributes that cannot change what the program means, only how it is built, warned about or found by a linker.
    // Everything else is refused: a new attribute has to be understood before it is added here.
    auto is_harmless(const Attr *a) -> bool
    {
      if (const auto *aligned = dyn_cast<AlignedAttr>(a))
        return aligned->isAlignas(); // The older spelling can also lower the alignment.
      return isa<
          // Warnings.
          WarnUnusedResultAttr, WarnUnusedAttr, UnusedAttr, DeprecatedAttr, UnavailableAttr, AvailabilityAttr,
          FallThroughAttr, ConstInitAttr, PreferredNameAttr,
          // Part of the language.
          FinalAttr, OverrideAttr, NoUniqueAddressAttr, LikelyAttr, UnlikelyAttr,
          // The checker sees for itself that such a function does not return.
          CXX11NoReturnAttr, NoReturnAttr,
          // Read by this tool, by Clang's own analysis, or by nobody.
          AnnotateAttr, AnnotateTypeAttr, SuppressAttr, LifetimeBoundAttr, LifetimeCaptureByAttr, TypeNonNullAttr,
          TypeNullableAttr, TypeNullUnspecifiedAttr,
          // How the code is generated and exported.
          AlwaysInlineAttr, NoInlineAttr, HotAttr, ColdAttr, FlattenAttr, NoDebugAttr, UsedAttr, RetainAttr,
          VisibilityAttr, TypeVisibilityAttr, DLLExportAttr, DLLImportAttr, AbiTagAttr,
          ExcludeFromExplicitInstantiationAttr, EmptyBasesAttr,
          // How a function of Windows is called. This is part of its type, so the compiler checks it.
          StdCallAttr, CDeclAttr>(a);
    }

    auto why_not(const Attr *a) -> std::string
    {
      const std::string name = "'" + std::string(a->getSpelling()) + "'";
      if (isa<MustTailAttr>(a))
        return name + " ends every local before the call, which may still use them";
      if (isa<NoSanitizeAttr, DisableSanitizerInstrumentationAttr>(a))
        return name + " turns off checks that Strict relies on";
      if (isa<CleanupAttr>(a))
        return name + " calls a function that is not checked";
      if (isa<AlignedAttr>(a))
        return name + " can also lower the alignment. Use alignas";
      if (isa<NonNullAttr, ReturnsNonNullAttr, PureAttr, ConstAttr, AssumeAlignedAttr, AllocAlignAttr, RestrictAttr,
              AsmLabelAttr, AliasAttr, IFuncAttr>(a))
        return PROMISE;
      return name + " is not on the list of attributes that Strict code may use";
    }

    // Reads Strict code as it was written. Trusted parts may use any attribute.
    class Attributes : public RecursiveASTVisitor<Attributes>
    {
  public:
      explicit Attributes(Unit &unit) : m_unit(unit)
      {
      }

      auto TraverseDecl(Decl *d) -> bool
      {
        if (d && !isa<TranslationUnitDecl>(d))
        {
          if (!is_ours(m_unit, d))
            return true;
          const bool holds = isa<NamespaceDecl, LinkageSpecDecl, ExportDecl>(d);
          if (!holds && (!m_unit.is_checked(d->getLocation()) || trusted_reason(d)))
            return true;
        }
        return RecursiveASTVisitor::TraverseDecl(d);
      }

      auto TraverseAttributedStmt(AttributedStmt *s) -> bool
      {
        if (reason_in(s->getAttrs(), m_unit.ctx.getSourceManager()))
          return true;
        for (const Attr *a : s->getAttrs())
          if (!isa<CXXAssumeAttr>(a)) // The borrow checker reports this one.
            look(a);
        return RecursiveASTVisitor::TraverseAttributedStmt(s);
      }

      auto VisitDecl(Decl *d) -> bool
      {
        if (!m_unit.is_checked(d->getLocation()))
          return true;
        for (const Attr *a : d->attrs())
          if (a->isInherited() && m_unit.profile_of(a->getLocation()) == Profile::System)
            continue; // From the system's own declaration, such as that of operator new.
          else if (isa<MaxFieldAlignmentAttr, AlignMac68kAttr>(a))
            m_unit.error(d->getLocation(), "banned",
                         "a packed class has members that a reference cannot refer to. A pragma or a compiler flag "
                         "packs this one");
          else if (!a->isImplicit() && !isa<PackedAttr>(a)) // The borrow checker reports this one.
            look(a);
        return true;
      }

      auto VisitAttributedTypeLoc(AttributedTypeLoc t) -> bool
      {
        if (const Attr *a = t.getAttr(); a && !a->isImplicit())
          look(a);
        return true;
      }

  private:
      Unit &m_unit;

      auto look(const Attr *a) -> void
      {
        if (!is_harmless(a))
          m_unit.error(a->getLocation(), "banned", why_not(a));
      }
    };

    // Whether a file is nothing but #include lines, as the one that CMake writes for a precompiled header. A
    // system_header in there hides nothing, because each file is judged by itself.
    auto only_includes(const Unit &unit, SourceLocation loc) -> bool
    {
      const auto &sm = unit.ctx.getSourceManager();
      SmallVector<StringRef> lines;
      sm.getBufferData(sm.getFileID(loc)).split(lines, '\n');
      return all_of(lines, [](StringRef line) {
        line = line.trim();
        return line.empty() || line == "/* generated by CMake */" || line == "#pragma clang system_header" ||
               line == "#ifdef __cplusplus" || line.starts_with("#endif") || line.starts_with("#include ");
      });
    }

    // The words of the pragma at `loc`, up to the first that is not a name.
    auto words_of(const Unit &unit, SourceLocation loc) -> std::vector<std::string>
    {
      const auto &sm = unit.ctx.getSourceManager();
      loc = sm.getSpellingLoc(loc);
      bool invalid = false;
      const StringRef text = sm.getBufferData(sm.getFileID(loc), &invalid);
      if (invalid)
        return {};
      Lexer lexer(sm.getLocForStartOfFile(sm.getFileID(loc)), unit.ctx.getLangOpts(), text.begin(),
                  text.begin() + sm.getFileOffset(loc), text.end());
      Token t;
      lexer.LexFromRawLexer(t);
      const bool is_operator = t.is(tok::raw_identifier); // _Pragma("...")
      lexer.LexFromRawLexer(t);
      std::vector<std::string> words;
      if (is_operator)
      {
        lexer.LexFromRawLexer(t);
        if (!t.is(tok::string_literal))
          return {};
        StringRef inside = StringRef(t.getLiteralData(), t.getLength()).trim('"');
        while (!inside.empty())
        {
          inside = inside.ltrim();
          const StringRef word = inside.take_while([](char c) { return llvm::isAlnum(c) || c == '_'; });
          if (word.empty())
            break;
          words.push_back(word.str());
          inside = inside.drop_front(word.size());
        }
        return words;
      }
      while (!lexer.LexFromRawLexer(t) && !t.isAtStartOfLine() && t.is(tok::raw_identifier))
        words.push_back(t.getRawIdentifier().str());
      return words;
    }

    auto check_pragma(Unit &unit, SourceLocation loc) -> void
    {
      static const std::vector<std::vector<std::string>> allowed = {{"once"},
                                                                    {"push_macro"},
                                                                    {"pop_macro"},
                                                                    {"warning"},
                                                                    {"message"},
                                                                    {"region"},
                                                                    {"mark"},
                                                                    {"endregion"},
                                                                    {"GCC", "diagnostic"},
                                                                    {"GCC", "warning"},
                                                                    {"GCC", "error"},
                                                                    {"GCC", "poison"},
                                                                    {"intrinsic"},
                                                                    {"GCC", "visibility"},
                                                                    {"clang", "diagnostic"},
                                                                    {"clang", "unsafe_buffer_usage"}};
      if (!unit.is_checked(loc))
        return;
      const auto words = words_of(unit, loc);
      if (words.size() == 2 && words[1] == "system_header" && only_includes(unit, loc))
        return;
      for (const auto &a : allowed)
        if (words.size() >= a.size() && std::equal(a.begin(), a.end(), words.begin()))
          return;
      std::string name;
      for (size_t i = 0; i < words.size() && i < 2; ++i)
        name += " " + words[i];
      unit.error(loc, "banned",
                 "'#pragma" + name + "' is not on the list of pragmas that Strict code may use" +
                     (!words.empty() && words.back() == "system_header"
                          ? ", and would hide this file from the validator"
                          : ""));
    }

    // The validator and the compiler must see the same code. The one difference allowed is what AU_ macros mean.
    auto check_conditions(Unit &unit, FileID file) -> void
    {
      constexpr const char *NAME = "__auxid_validator__";
      const auto &sm = unit.ctx.getSourceManager();
      bool invalid = false;
      const StringRef text = sm.getBufferData(file, &invalid);
      if (invalid || !text.contains(NAME))
        return;
      const auto refuse = [&](SourceLocation loc) {
        unit.error(loc, "hidden-code",
                   "the validator would see other code here than the compiler. Only macros that start with AU_ may "
                   "depend on __auxid_validator__");
      };
      Lexer lexer(file, *sm.getBufferOrNone(file), sm, unit.ctx.getLangOpts());
      std::vector<bool> depends; // For each open #if, whether it asks for the validator.
      Token t;
      bool end = lexer.LexFromRawLexer(t);
      while (!end || !t.is(tok::eof))
      {
        std::vector<Token> line = {t};
        while (!(end = lexer.LexFromRawLexer(t)) && !t.isAtStartOfLine())
          line.push_back(t);
        const auto name = [&](size_t i) {
          return i < line.size() && line[i].is(tok::raw_identifier) ? line[i].getRawIdentifier() : StringRef();
        };
        bool asks = false;
        for (size_t i = 0; i < line.size(); ++i)
          asks = asks || name(i) == NAME;
        const bool inside = llvm::is_contained(depends, true);
        const StringRef what = line[0].is(tok::hash) ? name(1) : StringRef();
        if (what == "if" || what == "ifdef" || what == "ifndef")
          depends.push_back(asks);
        else if (what.starts_with("elif") && !depends.empty())
          depends.back() = depends.back() || asks;
        else if (what == "endif" && !depends.empty())
          depends.pop_back();
        else if (asks || (inside && what != "else" && !(what == "define" && name(2).starts_with("AU_"))))
          refuse(line[0].getLocation());
        if (end && t.is(tok::eof))
          break;
      }
    }
  } // namespace

  auto check_written(Unit &unit, const Written &written) -> void
  {
    const auto &sm = unit.ctx.getSourceManager();
    Attributes(unit).TraverseDecl(unit.ctx.getTranslationUnitDecl());
    for (const auto &[loc, name] : written.unknown)
      if (unit.is_checked(loc))
        unit.error(loc, "banned", "Clang ignores the attribute " + name + ", and another compiler may not");
    for (const auto &[loc, text] : written.narrowed)
      if (unit.is_checked(loc))
        unit.error(loc, "narrowing", text + ". Check the number, and write static_cast where that is meant");
    for (const SourceLocation loc : written.pragmas)
      check_pragma(unit, loc);
    for (unsigned i = 0; i < sm.local_sloc_entry_size(); ++i)
    {
      const auto &entry = sm.getLocalSLocEntry(i);
      if (!entry.isFile() || !entry.getFile().getContentCache().OrigEntry)
        continue;
      const FileID file = sm.getFileID(SourceLocation::getFromRawEncoding(entry.getOffset()));
      if (SrcMgr::isSystem(entry.getFile().getFileCharacteristic()) ||
          is_own_header(entry.getFile().getContentCache().OrigEntry->getName()))
        continue;
      check_conditions(unit, file);
    }
  }
} // namespace av
