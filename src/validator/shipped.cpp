// auxid-validator: whether the compiler sees the same code as the validator.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// The validator defines __auxid_validator__, which gives the AU_ macros their meaning. A program could use that to show
// the validator other code: with an #ifdef on a macro that only one of them has, by turning a macro into text, by
// counting its arguments. So every file is preprocessed twice, with and without it, and only what the AU_ macros
// themselves stand for may differ.

#include "common.hpp"

#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Frontend/CompilerInstance.h>
#include <clang/Frontend/FrontendActions.h>
#include <clang/Lex/Lexer.h>
#include <clang/Lex/Preprocessor.h>
#include <clang/Lex/PreprocessorOptions.h>

using namespace clang;
using llvm::StringRef;

namespace av
{
  namespace
  {
    struct Word
    {
      std::string text;
      unsigned line;
      std::set<std::string> macros; // The AU_ macros that it comes out of.
    };

    struct Definition
    {
      std::string body;
      bool ours; // In auxid/validator.hpp.

      auto operator==(const Definition &) const -> bool = default;
    };

    struct Seen
    {
      std::map<std::string, std::vector<Word>> files;
      std::map<std::string, std::vector<Definition>> macros; // Those that start with AU_.
    };

    // The name of the file that `loc` is in, or nothing for the system's and auxid/validator.hpp.
    auto file_at(const SourceManager &sm, SourceLocation loc) -> std::string
    {
      loc = sm.getExpansionLoc(loc);
      const auto file = sm.getFileEntryRefForID(sm.getFileID(loc));
      if (!file || sm.isInSystemHeader(loc) || file->getName().ends_with("auxid/validator.hpp"))
        return "";
      return file->getName().str();
    }

    auto add_macros(const SourceManager &sm, const LangOptions &lang, SourceLocation loc, std::set<std::string> &out)
        -> void
    {
      std::vector<SourceLocation> open = {loc};
      std::set<SourceLocation> known;
      while (!open.empty())
      {
        const SourceLocation at = open.back();
        open.pop_back();
        if (!at.isMacroID() || !known.insert(at).second)
          continue;
        if (const StringRef name = Lexer::getImmediateMacroName(at, sm, lang); name.starts_with("AU_"))
          out.insert(name.str());
        // An argument comes from where it was written, and out of the macro that it was given to.
        open.push_back(sm.getImmediateSpellingLoc(at));
        open.push_back(sm.getImmediateExpansionRange(at).getBegin());
      }
    }

    struct Watch : PPCallbacks
    {
      Watch(Preprocessor &pp, Seen &seen) : pp(pp), seen(seen)
      {
      }

      Preprocessor &pp;
      Seen &seen;

      auto add(SourceLocation loc, std::string text) -> void
      {
        const auto &sm = pp.getSourceManager();
        if (const std::string file = file_at(sm, loc); !file.empty())
          seen.files[file].push_back({std::move(text), sm.getExpansionLineNumber(loc), {}});
      }

      void MacroDefined(const Token &name, const MacroDirective *d) override
      {
        const MacroInfo *m = d->getMacroInfo();
        const std::string of = pp.getSpelling(name);
        const auto &sm = pp.getSourceManager();
        std::string body;
        for (const Token &t : m->tokens())
          body += (body.empty() ? "" : " ") + pp.getSpelling(t);
        const auto file = sm.getFileEntryRefForID(sm.getFileID(sm.getExpansionLoc(name.getLocation())));
        if (StringRef(of).starts_with("AU_"))
          seen.macros[of].push_back({body, file && file->getName().ends_with("auxid/validator.hpp")});
        else
          add(name.getLocation(), "#define " + of + " " + body);
      }

      void MacroUndefined(const Token &name, const MacroDefinition &, const MacroDirective *) override
      {
        add(name.getLocation(), "#undef " + pp.getSpelling(name));
      }

      void InclusionDirective(SourceLocation at, const Token &, StringRef name, bool, CharSourceRange,
                              OptionalFileEntryRef, StringRef, StringRef, const clang::Module *, bool,
                              SrcMgr::CharacteristicKind) override
      {
        add(at, "#include " + name.str());
      }
    };

    struct Reader : PreprocessorFrontendAction
    {
      explicit Reader(Seen &seen) : seen(seen)
      {
      }

      Seen &seen;

      void ExecuteAction() override
      {
        Preprocessor &pp = getCompilerInstance().getPreprocessor();
        const auto &sm = pp.getSourceManager();
        pp.addPPCallbacks(std::make_unique<Watch>(pp, seen));
        pp.IgnorePragmas();
        pp.EnterMainSourceFile();
        FileID last;
        std::vector<Word> *words = nullptr;
        for (Token t;;)
        {
          pp.Lex(t);
          if (t.is(tok::eof))
            return;
          if (const FileID now = sm.getFileID(sm.getExpansionLoc(t.getLocation())); now != last)
          {
            last = now;
            const std::string file = file_at(sm, t.getLocation());
            words = file.empty() ? nullptr : &seen.files[file];
          }
          if (!words)
            continue;
          Word w{t.isAnnotation() ? "" : pp.getSpelling(t), sm.getExpansionLineNumber(t.getLocation()), {}};
          add_macros(sm, pp.getLangOpts(), t.getLocation(), w.macros);
          words->push_back(std::move(w));
        }
      }
    };

    auto read_as(CompilerInstance &from, bool validator) -> std::optional<Seen>
    {
      auto invocation = std::make_shared<CompilerInvocation>(from.getInvocation());
      auto &options = invocation->getPreprocessorOpts();
      options.RetainRemappedFileBuffers = true;
      if (!validator)
        llvm::erase_if(options.Macros,
                       [](const auto &m) { return StringRef(m.first).split('=').first == "__auxid_validator__"; });
      invocation->getFrontendOpts().ProgramAction = frontend::RunPreprocessorOnly;
      invocation->getDependencyOutputOpts() = {};
      CompilerInstance ci(std::move(invocation));
      ci.setVirtualFileSystem(from.getVirtualFileSystemPtr());
      ci.setFileManager(from.getFileManagerPtr());
      ci.createDiagnostics(new IgnoringDiagConsumer);
      Seen seen;
      Reader reader(seen);
      if (!ci.ExecuteAction(reader))
        return std::nullopt;
      return seen;
    }

    // The macros that may stand for something else in the validator: those of auxid/validator.hpp, and others that
    // are one attribute of Clang there, and nothing otherwise.
    auto may_differ(const Seen &here, const Seen &there) -> std::set<std::string>
    {
      std::set<std::string> out;
      const auto all = [](const Seen &s, const std::string &name, auto ok) {
        const auto it = s.macros.find(name);
        return it == s.macros.end() || llvm::all_of(it->second, ok);
      };
      std::set<std::string> names;
      for (const Seen *s : {&here, &there})
        for (const auto &[name, _] : s->macros)
          names.insert(name);
      for (const auto &name : names)
      {
        const bool attribute = all(here, name,
                                   [](const Definition &d) {
                                     const StringRef body = d.body;
                                     return d.ours || ((body.starts_with("[ [ clang :: suppress (") ||
                                                        body.starts_with("[ [ clang :: annotate (") ||
                                                        body.starts_with("[ [ clang :: annotate_type (")) &&
                                                       body.ends_with(") ] ]") && body.count(']') == 2);
                                   }) &&
                               all(there, name, [](const Definition &d) { return d.ours || d.body.empty(); });
        if (attribute)
          out.insert(name);
      }
      return out;
    }

    // Finds code that looks into the namespace of auxid/validator.hpp, which is not the same for the compiler.
    struct Namespace : RecursiveASTVisitor<Namespace>
    {
      explicit Namespace(Unit &unit) : unit(unit)
      {
      }

      Unit &unit;

      auto TraverseDecl(Decl *d) -> bool
      {
        // is_ours() leaves this one out, so that nothing else checks what is in it.
        if (const auto *n = dyn_cast_or_null<NamespaceDecl>(d))
          look(n, n->getLocation());
        return !d || isa<TranslationUnitDecl>(d) || is_ours(unit, d) ? RecursiveASTVisitor::TraverseDecl(d) : true;
      }

      auto look(const NamespaceDecl *n, SourceLocation loc) -> void
      {
        const auto &sm = unit.ctx.getSourceManager();
        if (!n || n->getQualifiedNameAsString() != "au::validator" || !unit.is_checked(loc) || file_at(sm, loc).empty())
          return;
        std::set<std::string> macros;
        add_macros(sm, unit.ctx.getLangOpts(), loc, macros);
        if (macros.empty())
          unit.error(loc, "hidden-code",
                     "the namespace au::validator is not the same for the validator and the compiler. Only the AU_ "
                     "macros may use it");
      }

      auto VisitUsingDirectiveDecl(UsingDirectiveDecl *d) -> bool
      {
        look(d->getNominatedNamespace(), d->getLocation());
        return true;
      }

      auto VisitNamespaceAliasDecl(NamespaceAliasDecl *d) -> bool
      {
        look(d->getNamespace(), d->getLocation());
        return true;
      }

      auto TraverseNestedNameSpecifierLoc(NestedNameSpecifierLoc n) -> bool
      {
        if (n && n.getNestedNameSpecifier().getKind() == NestedNameSpecifier::Kind::Namespace)
          look(dyn_cast<NamespaceDecl>(n.getNestedNameSpecifier().getAsNamespaceAndPrefix().Namespace),
               n.getLocalBeginLoc());
        return RecursiveASTVisitor::TraverseNestedNameSpecifierLoc(n);
      }
    };
  } // namespace

  auto check_shipped(Unit &unit, CompilerInstance &ci) -> void
  {
    Namespace(unit).TraverseDecl(unit.ctx.getTranslationUnitDecl());
    const auto &sm = unit.ctx.getSourceManager();
    const auto here = read_as(ci, true);
    const auto there = read_as(ci, false);
    if (!here || !there)
    {
      unit.error(sm.getLocForStartOfFile(sm.getMainFileID()), "hidden-code",
                 "this cannot be read without __auxid_validator__, so the compiler would see something else");
      return;
    }
    const auto skip = may_differ(*here, *there);
    const auto words = [&](const Seen &s, const std::string &file) {
      std::vector<const Word *> out;
      if (const auto it = s.files.find(file); it != s.files.end())
        for (const Word &w : it->second)
          if (llvm::none_of(w.macros, [&](const std::string &m) { return skip.count(m) != 0; }))
            out.push_back(&w);
      return out;
    };
    std::set<std::string> files;
    for (const Seen *s : {&*here, &*there})
      for (const auto &[file, _] : s->files)
        files.insert(file);
    for (const auto &file : files)
    {
      const auto entry = ci.getFileManager().getOptionalFileRef(file);
      const FileID id = entry ? sm.translateFile(*entry) : FileID();
      if (id.isInvalid() || !unit.is_checked(sm.getLocForStartOfFile(id)))
        continue;
      const auto a = words(*here, file);
      const auto b = words(*there, file);
      const auto [x, y] = std::mismatch(a.begin(), a.end(), b.begin(), b.end(),
                                        [](const Word *l, const Word *r) { return l->text == r->text; });
      if (x == a.end() && y == b.end())
        continue;
      const unsigned line = x != a.end() ? (*x)->line : (*y)->line;
      const std::string other = y != b.end() ? "'" + StringRef((*y)->text).take_front(60).str() + "'" : "nothing";
      unit.error(sm.translateLineCol(id, line, 1), "hidden-code",
                 "the compiler sees other code here than the validator: " + other + " instead of " +
                     (x != a.end() ? "'" + StringRef((*x)->text).take_front(60).str() + "'" : "nothing") +
                     ". Only what the AU_ macros stand for may differ");
    }
  }
} // namespace av
