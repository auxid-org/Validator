// auxid-validator: finds where something is declared and used, for `auxid edit`.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// Clang's indexer does the work, the one that clangd uses to rename. It also looks into templates that were filled in,
// where `x.size()` has a meaning at last.

#include "names.hpp"

#include "system.hpp"

#include <clang/AST/ASTConsumer.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/Attr.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Frontend/CompilerInstance.h>
#include <clang/Frontend/FrontendAction.h>
#include <clang/Index/IndexDataConsumer.h>
#include <clang/Index/IndexingAction.h>
#include <clang/Index/IndexingOptions.h>
#include <clang/UnifiedSymbolResolution/USRGeneration.h>
#include <clang/Lex/Lexer.h>
#include <llvm/Support/JSON.h>

#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <vector>

using namespace clang;

namespace
{
  // Something with the wanted name.
  struct Symbol
  {
    std::string name;   // As "au::containers::BasicString::append", without the arguments of templates.
    std::string kind;   // "function", "special" for constructors and destructors, "class", or "other".
    std::string params; // As "(StringView)". Empty if it is not a function.
    std::set<std::string> overrides;
  };

  struct Place
  {
    std::string file;
    unsigned offset = 0;
    unsigned line = 0;
    std::string symbol;

    auto operator<=>(const Place &) const = default;
  };

  // Where the text of a declaration begins and ends.
  struct Extent
  {
    std::string symbol;
    std::string file;
    unsigned begin = 0;
    unsigned end = 0;
    unsigned line = 0;
    bool definition = false;

    auto operator<=>(const Extent &) const = default;
  };

  struct Found
  {
    std::string last;
    bool broken = false;          // Also look into files that do not compile.
    std::set<std::string> owners; // The other parts of what was asked for.
    std::map<std::string, Symbol> symbols;
    std::set<Place> places;
    std::set<Place> hidden; // Uses that no single place in a file spells, because a macro puts the name together.
    std::set<Extent> extents;
    std::set<Extent> parts;                              // What those use. The symbol is the one that uses it.
    std::set<std::pair<std::string, std::string>> means; // From one of `owners` to the class where to look too.
    std::map<std::string, std::set<std::string>> files;  // By the compiled file that reads them.
  };

  auto name_of(const NamedDecl *d) -> std::string
  {
    std::string all = d->getDeclName().isIdentifier() ? d->getName().str() : d->getNameAsString();
    for (const DeclContext *c = d->getDeclContext(); c && !c->isTranslationUnit(); c = c->getParent())
    {
      const auto *n = dyn_cast<NamedDecl>(c);
      const auto *space = dyn_cast<NamespaceDecl>(c);
      if (!n || (space && (space->isInline() || space->isAnonymousNamespace())) || !n->getDeclName().isIdentifier() ||
          n->getName().empty())
        continue;
      if (const auto *e = dyn_cast<EnumDecl>(c); e && !e->isScoped())
        continue;
      all.insert(0, n->getName().str() + "::");
    }
    return all;
  }

  // Constructors, destructors and deduction guides have the name of their class, so they change together with it.
  auto subject_of(const Decl *d) -> const NamedDecl *
  {
    if (const auto *t = dyn_cast<TemplateDecl>(d); t && t->getTemplatedDecl())
      d = t->getTemplatedDecl();
    if (isa<CXXConstructorDecl, CXXDestructorDecl>(d))
      d = cast<CXXMethodDecl>(d)->getParent();
    if (const auto *g = dyn_cast<CXXDeductionGuideDecl>(d))
      d = g->getDeducedTemplate()->getTemplatedDecl();
    if (const auto *s = dyn_cast<ClassTemplateSpecializationDecl>(d))
      d = s->getSpecializedTemplate()->getTemplatedDecl();
    if (const auto *f = dyn_cast<FunctionDecl>(d))
      if (const FunctionDecl *pattern = f->getTemplateInstantiationPattern())
        d = pattern;
    return dyn_cast<NamedDecl>(d);
  }

  auto usr_of(const NamedDecl *d) -> std::string
  {
    llvm::SmallString<128> usr;
    return index::generateUSRForDecl(d, usr) ? "" : usr.str().str();
  }

  struct Consumer : index::IndexDataConsumer
  {
    explicit Consumer(Found &found) : found(found)
    {
    }

    Found &found;
    ASTContext *ctx = nullptr;

    void initialize(ASTContext &c) override
    {
      ctx = &c;
    }

    auto file_of(SourceLocation loc) const -> std::string
    {
      const SourceManager &sm = ctx->getSourceManager();
      const auto file = sm.getFileEntryRefForID(sm.getFileID(loc));
      return file ? av::shorten(file->getName().str()) : "";
    }

    auto place(SourceLocation loc, const std::string &symbol) const -> Place
    {
      const SourceManager &sm = ctx->getSourceManager();
      return {file_of(loc), sm.getFileOffset(loc), sm.getSpellingLineNumber(loc), symbol};
    }

    auto word_at(SourceLocation loc) const -> StringRef
    {
      const SourceManager &sm = ctx->getSourceManager();
      return Lexer::getSourceText(CharSourceRange::getTokenRange(loc), sm, ctx->getLangOpts());
    }

    auto add_symbol(const NamedDecl *d, const std::string &usr) -> void
    {
      const auto [at, added] = found.symbols.try_emplace(usr);
      if (!added)
        return;
      Symbol &s = at->second;
      s.name = name_of(d);
      s.kind = isa<CXXConstructorDecl, CXXDestructorDecl>(d) ? "special"
               : isa<FunctionDecl>(d)                        ? "function"
               : isa<TagDecl>(d)                             ? "class"
                                                             : "other";
      if (const auto *f = dyn_cast<FunctionDecl>(d))
      {
        PrintingPolicy policy(ctx->getLangOpts());
        policy.SuppressScope = true;
        for (const ParmVarDecl *p : f->parameters())
          s.params += (s.params.empty() ? "" : ", ") + p->getType().getAsString(policy);
        s.params = "(" + s.params + ")";
        const auto *m = dyn_cast<CXXMethodDecl>(f);
        if (m && m->isConst())
          s.params += " const";
        if (m)
          for (const CXXMethodDecl *o : m->overridden_methods())
          {
            const NamedDecl *base = subject_of(o);
            s.overrides.insert(usr_of(base));
            add_symbol(base, usr_of(base));
          }
      }
    }

    // From the first word of the line where it begins, so that macros that say nothing on this system are part of it.
    auto extent_of(const Decl *d, const std::string &usr) const -> std::optional<Extent>
    {
      const SourceManager &sm = ctx->getSourceManager();
      bool definition = false;
      if (const auto *f = dyn_cast<FunctionDecl>(d))
      {
        if (f->isTemplateInstantiation())
          return std::nullopt;
        definition = f->isThisDeclarationADefinition();
        if (const auto *t = f->getDescribedFunctionTemplate())
          d = t;
      }
      else if (const auto *t = dyn_cast<TagDecl>(d))
      {
        definition = t->isThisDeclarationADefinition();
        if (const auto *r = dyn_cast<CXXRecordDecl>(t))
        {
          if (isa<ClassTemplateSpecializationDecl>(r))
            return std::nullopt;
          if (const auto *c = r->getDescribedClassTemplate())
            d = c;
        }
      }
      else if (!isa<VarDecl, FieldDecl, EnumConstantDecl>(d))
        return std::nullopt;
      SourceLocation begin = sm.getExpansionLoc(d->getBeginLoc());
      const SourceLocation end = sm.getExpansionRange(d->getEndLoc()).getEnd();
      const FileID file = sm.getFileID(begin);
      if (begin.isInvalid() || end.isInvalid() || sm.getFileID(end) != file)
        return std::nullopt;
      // The part in front of a function that is not in a class, such as `auto Vec<T>::`, and what stands above.
      const Decl *own = d;
      if (const auto *t = dyn_cast<TemplateDecl>(d))
        own = t->getTemplatedDecl();
      if (const auto *f = dyn_cast<DeclaratorDecl>(own))
        if (const SourceLocation l = sm.getExpansionLoc(f->getOuterLocStart()); sm.getFileID(l) == file && l < begin)
          begin = l;
      for (const Attr *a : own->attrs())
        if (const SourceLocation l = sm.getExpansionLoc(a->getLocation());
            !a->isImplicit() && !a->isInherited() && l.isValid() && sm.getFileID(l) == file && l < begin)
          begin = l;
      const StringRef text = sm.getBufferData(file);
      unsigned from = sm.getFileOffset(begin);
      const size_t line = text.rfind('\n', from);
      const unsigned first = line == StringRef::npos ? 0 : static_cast<unsigned>(line + 1);
      // The part before it on the line belongs to it, unless something else ends there.
      const StringRef before = text.slice(first, from);
      const size_t stop = before.find_last_of(";{}/");
      size_t word = stop == StringRef::npos ? 0 : stop + 1;
      while (word < before.size() && isWhitespace(before[word]))
        ++word;
      from = first + static_cast<unsigned>(word);
      unsigned to = sm.getFileOffset(end) + Lexer::MeasureTokenLength(end, sm, ctx->getLangOpts());
      const size_t next = text.find_first_not_of(" \t\r\n", to);
      if (next != StringRef::npos && text[next] == ';')
        to = static_cast<unsigned>(next + 1);
      const SourceLocation at = sm.getComposedLoc(file, from);
      return Extent{usr, file_of(begin), from, to, sm.getSpellingLineNumber(at), definition};
    }

    auto add_extent(const Decl *d, const std::string &usr) -> void
    {
      if (isa<VarDecl, FieldDecl, EnumConstantDecl>(d))
        return;
      if (const auto e = extent_of(d, usr))
        found.extents.insert(*e);
      if (const auto *f = dyn_cast<FunctionDecl>(d);
          f && !f->isTemplateInstantiation() && f->isThisDeclarationADefinition())
        add_parts(f, usr);
    }

    // What a function uses of the project, because whoever wants to change it has to know that too.
    auto add_parts(const FunctionDecl *f, const std::string &usr) -> void
    {
      struct Visitor : RecursiveASTVisitor<Visitor>
      {
        std::set<const NamedDecl *> all;

        auto VisitDeclRefExpr(DeclRefExpr *e) -> bool
        {
          all.insert(e->getDecl());
          return true;
        }

        auto VisitMemberExpr(MemberExpr *e) -> bool
        {
          all.insert(e->getMemberDecl());
          return true;
        }
      };

      Visitor v;
      v.TraverseDecl(const_cast<FunctionDecl *>(f));
      const SourceManager &sm = ctx->getSourceManager();
      for (const NamedDecl *d : v.all)
      {
        d = subject_of(d);
        if (const auto *g = dyn_cast_or_null<FunctionDecl>(d))
        {
          const FunctionDecl *body = nullptr;
          if (g->getCanonicalDecl() == f->getCanonicalDecl())
            continue;
          d = g->hasBody(body) ? body : g;
        }
        if (!d || d->isImplicit() || d->getLocation().isInvalid() || sm.isInSystemHeader(d->getLocation()) ||
            d->getDeclContext()->isFunctionOrMethod() || isa<ParmVarDecl>(d))
          continue;
        if (const auto e = extent_of(d, usr))
          found.parts.insert(*e);
      }
    }

    // What stands for the class that was asked for: `using String = BasicString<>`, or a class whose functions come
    // from its base.
    auto add_means(const NamedDecl *d) -> void
    {
      if (!d->getDeclName().isIdentifier() || !found.owners.count(d->getName().str()))
        return;
      const auto add = [&](const CXXRecordDecl *r) {
        const NamedDecl *s = r ? subject_of(r) : nullptr;
        if (s && s->getName() != d->getName())
          found.means.emplace(d->getName().str(), name_of(s));
        for (const CXXRecordDecl *c = r; c && c->hasDefinition();)
        {
          const CXXRecordDecl *base = nullptr;
          for (const CXXBaseSpecifier &b : c->bases())
          {
            base = b.getType()->getAsCXXRecordDecl();
            if (!base)
              if (const auto *t = b.getType()->getAs<TemplateSpecializationType>())
                if (const TemplateDecl *of = t->getTemplateName().getAsTemplateDecl())
                  base = dyn_cast_or_null<CXXRecordDecl>(of->getTemplatedDecl());
            if (base)
              found.means.emplace(d->getName().str(), name_of(subject_of(base)));
          }
          c = base;
        }
      };
      if (const auto *t = dyn_cast<TypedefNameDecl>(d))
      {
        const CXXRecordDecl *r = t->getUnderlyingType()->getAsCXXRecordDecl();
        if (!r)
          if (const auto *s = t->getUnderlyingType()->getAs<TemplateSpecializationType>())
            if (const TemplateDecl *of = s->getTemplateName().getAsTemplateDecl())
              r = dyn_cast_or_null<CXXRecordDecl>(of->getTemplatedDecl());
        add(r ? (r->hasDefinition() ? r->getDefinition() : r) : nullptr);
      }
      else if (const auto *r = dyn_cast<CXXRecordDecl>(d); r && r->hasDefinition())
        add(r->getDefinition());
    }

    auto handleDeclOccurrence(const Decl *d, index::SymbolRoleSet roles, ArrayRef<index::SymbolRelation>,
                              SourceLocation loc, ASTNodeInfo node) -> bool override
    {
      const auto has = [&](index::SymbolRole r) { return (roles & static_cast<index::SymbolRoleSet>(r)) != 0; };
      const bool declares = has(index::SymbolRole::Declaration) || has(index::SymbolRole::Definition);
      if (const auto *named = dyn_cast<NamedDecl>(d); named && declares && !found.owners.empty())
        add_means(named);
      const NamedDecl *subject = subject_of(d);
      if (!subject || !subject->getDeclName().isIdentifier() || subject->getName() != found.last)
        return true;
      const std::string usr = usr_of(subject);
      if (usr.empty())
        return true;
      add_symbol(subject, usr);
      if (declares)
      {
        const Decl *own = node.OrigD ? node.OrigD : d;
        if (const auto *t = dyn_cast<TemplateDecl>(own); t && t->getTemplatedDecl())
          own = t->getTemplatedDecl();
        // Their text can be replaced like that of every function, but they have no name of their own to change.
        if (isa<CXXConstructorDecl, CXXDestructorDecl>(own))
        {
          const std::string special = usr_of(cast<NamedDecl>(own));
          if (!own->isImplicit() && !special.empty() && !cast<FunctionDecl>(own)->isTemplateInstantiation())
          {
            add_symbol(cast<NamedDecl>(own), special);
            add_extent(own, special);
          }
        }
        else if (!isa<CXXDeductionGuideDecl>(own))
          add_extent(own, usr);
      }
      if (loc.isInvalid())
        return true;
      const SourceManager &sm = ctx->getSourceManager();
      SourceLocation at = sm.getSpellingLoc(loc);
      // Text that a macro made is in no file. A compiled module can hold it in a form that this Clang cannot read.
      const bool in_file = !file_of(at).empty();
      StringRef word = in_file ? word_at(at) : StringRef();
      if (word == "~")
      {
        const auto next = Lexer::findNextToken(at, sm, ctx->getLangOpts());
        if (next)
        {
          at = next->getLocation();
          word = word_at(at);
        }
      }
      if (word == found.last)
        found.places.insert(place(at, usr));
      else if (!isa<CXXConstructorDecl, CXXDestructorDecl>(d) && !has(index::SymbolRole::Implicit) && loc.isMacroID())
        found.hidden.insert(place(sm.getExpansionLoc(loc), usr));
      return true;
    }
  };

  // Templates that were filled in. Clang keeps them with the template, where the indexer does not look.
  struct FilledIn : RecursiveASTVisitor<FilledIn>
  {
    explicit FilledIn(const SourceManager &sm) : sm(sm)
    {
    }

    const SourceManager &sm;
    std::vector<const Decl *> all;

    auto shouldVisitTemplateInstantiations() const -> bool
    {
      return true;
    }

    auto TraverseDecl(Decl *d) -> bool
    {
      if (d && !isa<TranslationUnitDecl>(d) && sm.isInSystemHeader(d->getLocation()))
        return true;
      return RecursiveASTVisitor::TraverseDecl(d);
    }

    auto VisitClassTemplateSpecializationDecl(ClassTemplateSpecializationDecl *d) -> bool
    {
      if (d->getSpecializationKind() != TSK_ExplicitSpecialization)
        all.push_back(d);
      return true;
    }

    auto VisitFunctionDecl(FunctionDecl *d) -> bool
    {
      if (d->isTemplateInstantiation())
        all.push_back(d);
      return true;
    }

    auto VisitLambdaExpr(LambdaExpr *e) -> bool
    {
      if (const FunctionTemplateDecl *t = e->getDependentCallOperator())
        for (const FunctionDecl *f : t->specializations())
          all.push_back(f);
      return true;
    }
  };

  struct Ast : ASTConsumer
  {
    Ast(CompilerInstance &ci, Found &found) : ci(ci), found(found)
    {
    }

    CompilerInstance &ci;
    Found &found;

    void HandleTranslationUnit(ASTContext &ctx) override
    {
      if (ci.getDiagnostics().hasErrorOccurred() && !found.broken)
        return; // Clang has already said why, and the tool fails.
      const SourceManager &sm = ctx.getSourceManager();
      std::set<std::string> &files = found.files[av::shorten(ci.getFrontendOpts().Inputs.front().getFile().str())];
      index::IndexingOptions options;
      options.SystemSymbolFilter = index::IndexingOptions::SystemSymbolFilterKind::All;
      options.IndexImplicitInstantiation = true;
      options.IndexMacros = false;
      options.ShouldTraverseDecl = [&sm](const Decl *d) { return !sm.isInSystemHeader(d->getLocation()); };
      Consumer consumer(found);
      consumer.initialize(ctx);
      std::vector<const Decl *> all;
      for (const Decl *d : ctx.getTranslationUnitDecl()->decls())
        if (!sm.isInSystemHeader(d->getLocation()))
          all.push_back(d);
      FilledIn filled(sm);
      filled.TraverseDecl(ctx.getTranslationUnitDecl());
      all.insert(all.end(), filled.all.begin(), filled.all.end());
      index::indexTopLevelDecls(ctx, ci.getPreprocessor(), all, consumer, options);
      // Looking one up can load others, which changes the list.
      std::vector<FileEntryRef> read;
      for (auto it = sm.fileinfo_begin(); it != sm.fileinfo_end(); ++it)
        read.push_back(it->first);
      for (const FileEntryRef file : read)
        if (const FileID id = sm.translateFile(file); id.isValid() && !sm.isInSystemHeader(sm.getLocForStartOfFile(id)))
          files.insert(av::shorten(file.getName().str()));
    }
  };

  struct Action : ASTFrontendAction
  {
    explicit Action(Found &found) : found(found)
    {
    }

    Found &found;

    auto CreateASTConsumer(CompilerInstance &ci, StringRef) -> std::unique_ptr<ASTConsumer> override
    {
      return std::make_unique<Ast>(ci, found);
    }
  };

  struct Factory : tooling::FrontendActionFactory
  {
    explicit Factory(Found &found) : found(found)
    {
    }

    Found &found;

    auto create() -> std::unique_ptr<FrontendAction> override
    {
      return std::make_unique<Action>(found);
    }
  };
} // namespace

namespace av
{
  struct Names::State
  {
    Found found;
    Factory factory{found};
  };

  Names::Names(const std::string &wanted, bool broken) : m_state(std::make_unique<State>())
  {
    m_state->found.broken = broken;
    llvm::SmallVector<StringRef> parts;
    StringRef(wanted).split(parts, "::", -1, false);
    if (parts.empty())
      return;
    m_state->found.last = parts.back().ltrim('~').str();
    for (const StringRef p : llvm::ArrayRef(parts).drop_back())
      m_state->found.owners.insert(p.str());
  }

  Names::~Names() = default;

  auto Names::factory() -> tooling::FrontendActionFactory &
  {
    return m_state->factory;
  }

  auto Names::print(llvm::raw_ostream &out) const -> void
  {
    const Found &f = m_state->found;
    llvm::json::OStream j(out);
    const auto places = [&](const char *name, const std::set<Place> &all) {
      j.attributeArray(name, [&] {
        for (const Place &p : all)
          j.object([&] {
            j.attribute("file", p.file);
            j.attribute("offset", p.offset);
            j.attribute("line", p.line);
            j.attribute("symbol", p.symbol);
          });
      });
    };
    j.object([&] {
      j.attributeArray("symbols", [&] {
        for (const auto &[usr, s] : f.symbols)
          j.object([&] {
            j.attribute("id", usr);
            j.attribute("name", s.name);
            j.attribute("kind", s.kind);
            j.attribute("params", s.params);
            j.attributeArray("overrides", [&] {
              for (const std::string &o : s.overrides)
                j.value(o);
            });
          });
      });
      places("places", f.places);
      places("hidden", f.hidden);
      const auto extents = [&](const char *name, const std::set<Extent> &all) {
        j.attributeArray(name, [&] {
          for (const Extent &e : all)
            j.object([&] {
              j.attribute("symbol", e.symbol);
              j.attribute("file", e.file);
              j.attribute("begin", e.begin);
              j.attribute("end", e.end);
              j.attribute("line", e.line);
              j.attribute("definition", e.definition);
            });
        });
      };
      extents("extents", f.extents);
      extents("parts", f.parts);
      j.attributeArray("means", [&] {
        for (const auto &[from, to] : f.means)
          j.array([&] {
            j.value(from);
            j.value(to);
          });
      });
      j.attributeObject("files", [&] {
        for (const auto &[compiled, all] : f.files)
          j.attributeArray(compiled, [&] {
            for (const std::string &file : all)
              j.value(file);
          });
      });
    });
    out << "\n";
  }
} // namespace av
