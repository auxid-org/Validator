// auvld: makes AU_ENSURES and AU_INVARIANT checks while the program runs, for --sanitize.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// A macro at the top of a function cannot see what the function returns. So this finds what has to change in the text
// of such a function, and --sanitize compiles changed copies of the files. The body becomes a lambda:
//
//   auto f(int x) -> int              auto f(int x) -> int
//   {                                 {
//     AU_ENSURES(r, r > x);             AU_VALIDATOR_PROMISE(au_promise_0, (, x = x), r, r > x); return
//     ...ensured_([&]() -> int { return x + 1;                     return x + 1;
//   }                                 }, au_promise_0); }
//
// For AU_INVARIANT, every public function that can change the object gets a variable whose destructor checks it.
//
// Every line keeps its number. Parameters are copied first, because the function may change them.

#include "common.hpp"

#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Lex/Lexer.h>
#include <clang/Sema/Sema.h>

#include <llvm/Support/Path.h>

using namespace clang;

namespace av
{
  namespace
  {
    // The parameters of `f` that something mentions, without those that are references.
    struct Mentioned : RecursiveASTVisitor<Mentioned>
    {
      const FunctionDecl *f = nullptr;
      std::map<std::string, const ParmVarDecl *> found;

      auto VisitDeclRefExpr(DeclRefExpr *e) -> bool
      {
        if (const auto *p = dyn_cast<ParmVarDecl>(e->getDecl());
            p && p->getDeclContext() == f && !p->getType()->isReferenceType())
          found.emplace(p->getNameAsString(), p);
        return true;
      }
    };

    // `return p;` moves a parameter out of a function, but not out of a lambda in it.
    struct Moves : RecursiveASTVisitor<Moves>
    {
      const FunctionDecl *f = nullptr;
      const ASTContext *ctx = nullptr;
      std::vector<const DeclRefExpr *> found;

      auto TraverseLambdaExpr(LambdaExpr *) -> bool
      {
        return true;
      }

      auto TraverseDecl(Decl *d) -> bool
      {
        return isa_and_nonnull<TagDecl>(d) ? true : RecursiveASTVisitor::TraverseDecl(d);
      }

      auto VisitReturnStmt(ReturnStmt *s) -> bool
      {
        if (!s->getRetValue() || f->getReturnType()->isReferenceType())
          return true;
        const auto *e = dyn_cast<DeclRefExpr>(s->getRetValue()->IgnoreUnlessSpelledInSource());
        const auto *p = e ? dyn_cast<ParmVarDecl>(e->getDecl()) : nullptr;
        if (p && p->getDeclContext() == f && !p->getType()->isReferenceType() &&
            !p->getType().isTriviallyCopyableType(*ctx))
          found.push_back(e);
        return true;
      }
    };

    // Whether a function ends its own object, so that nothing is left to check.
    struct Deletes : RecursiveASTVisitor<Deletes>
    {
      bool found = false;

      auto VisitCXXDeleteExpr(CXXDeleteExpr *e) -> bool
      {
        found = found || isa<CXXThisExpr>(e->getArgument()->IgnoreParenImpCasts());
        return true;
      }
    };

    // The functions that AU_INVARIANT makes.
    auto invariants_of(const CXXRecordDecl *r) -> std::vector<const CXXMethodDecl *>
    {
      std::vector<const CXXMethodDecl *> all;
      for (const CXXMethodDecl *m : r->methods())
        if (is_invariant(m))
          all.push_back(m);
      return all;
    }

    // Whether the object must be right when `m` returns.
    auto keeps_invariant(const CXXMethodDecl *m) -> bool
    {
      return m->getAccess() == AS_public && !m->isStatic() && !m->isConst() && !isa<CXXDestructorDecl>(m) &&
             m->getRefQualifier() != RQ_RValue && !m->getParent()->isLambda();
    }

    class Finder : public RecursiveASTVisitor<Finder>
    {
  public:
      explicit Finder(Unit &unit) : m_unit(unit), m_sm(unit.ctx.getSourceManager())
      {
      }

      // The condition can only be read where the types are known.
      auto shouldVisitTemplateInstantiations() const -> bool
      {
        return true;
      }

      auto TraverseDecl(Decl *d) -> bool
      {
        if (d && !isa<TranslationUnitDecl>(d) && !is_ours(m_unit, d))
          return true;
        return RecursiveASTVisitor::TraverseDecl(d);
      }

      auto VisitFunctionDecl(FunctionDecl *f) -> bool
      {
        if (!f->doesThisDeclarationHaveABody() || f->isDefaulted())
          return true;
        if (const auto *m = dyn_cast<CXXMethodDecl>(f); m && keeps_invariant(m))
          if (const auto all = invariants_of(m->getParent()); !all.empty())
            guard(m, all);
        const auto *body = dyn_cast_or_null<CompoundStmt>(f->getBody());
        if (!body)
          return true;
        std::vector<const Stmt *> specs;
        for (const Stmt *s : body->body())
          if (spec_kind(s) == Spec::None)
            break;
          else
            specs.push_back(s);
        look_for_check(f, specs);
        if (std::none_of(specs.begin(), specs.end(), [](const Stmt *s) { return spec_kind(s) == Spec::Ensures; }))
          return true;

        const SourceLocation where = m_sm.getExpansionLoc(body->getLBracLoc());
        PromisedFile *all = enter(where);
        if (!all)
          return true;
        change(f, body, specs);
        leave(all->functions[m_sm.getFileOffset(where)], specs.front()->getBeginLoc());
        return true;
      }

  private:
      Unit &m_unit;
      const SourceManager &m_sm;
      FileID m_file;
      std::map<unsigned, Edit> m_edits;
      std::string m_problem; // Why the function cannot be changed.

      // A promise about memory is watched by the sanitizers. One about values, such as an index, is only watched if
      // there is a condition for it.
      auto look_for_check(const FunctionDecl *f, const std::vector<const Stmt *> &specs) -> void
      {
        const auto promise = f->isDependentContext() ? std::nullopt : caller_promise(f);
        if (!promise || promise->empty() ||
            std::any_of(specs.begin(), specs.end(), [](const Stmt *s) { return spec_kind(s) == Spec::Requires; }) ||
            std::any_of(f->param_begin(), f->param_end(),
                        [](const ParmVarDecl *p) { return p->getType().getNonReferenceType()->isAnyPointerType(); }))
          return;
        m_unit.warning(f->getLocation(), "runtime",
                       "nothing checks while running that '" + *promise +
                           "', as this function needs. If a condition can say it, add AU_REQUIRES");
      }

      // Starts to collect changes in the file of `where`.
      auto enter(SourceLocation where) -> PromisedFile *
      {
        m_file = m_sm.getFileID(where);
        m_edits.clear();
        m_problem.clear();
        const auto entry = m_sm.getFileEntryRefForID(m_file);
        if (!entry)
          return nullptr;
        llvm::SmallString<256> path = entry->getName();
        m_sm.getFileManager().makeAbsolutePath(path);
        llvm::sys::path::remove_dots(path, true);
        PromisedFile &all = m_unit.results.promised[path.str().str()];
        all.real = entry->getFileEntry().tryGetRealPathName().str();
        return &all;
      }

      auto leave(Promised &p, SourceLocation at) -> void
      {
        p.line = m_sm.getExpansionLineNumber(at);
        if (!m_problem.empty())
          p.problem = m_problem;
        // A template is seen once for each use, and some only need a part of the changes.
        p.edits.insert(m_edits.begin(), m_edits.end());
      }

      auto guard(const CXXMethodDecl *m, const std::vector<const CXXMethodDecl *> &invariants) -> void
      {
        const Stmt *s = m->getBody();
        if (!s)
          return; // A template that is not used.
        const SourceLocation where = m_sm.getExpansionLoc(s->getBeginLoc());
        PromisedFile *all = enter(where);
        if (!all)
          return;
        Deletes deletes;
        deletes.TraverseStmt(const_cast<Stmt *>(s));
        const auto *body = dyn_cast<CompoundStmt>(s);
        if (m->isExplicitObjectMemberFunction())
          problem("its object is a parameter");
        else if (deletes.found)
          problem("it deletes its object");
        else if (!body)
          problem("all of it is in a try block");
        else if (const auto at = offset(body->getLBracLoc()))
        {
          std::string calls;
          for (const CXXMethodDecl *i : invariants)
            calls += " this->" + i->getNameAsString() + "();";
          m_edits[*at] = {1, "{ const ::au::validator::invariant_ au_invariant_guard(this, [&] {" + calls + " });"};
        }
        leave(all->members[m_sm.getFileOffset(where)], m->getLocation());
      }

      auto problem(std::string text) -> void
      {
        if (m_problem.empty())
          m_problem = std::move(text);
      }

      // Where `loc` is in the file, if it was written there and not made by a macro.
      auto offset(SourceLocation loc) -> std::optional<unsigned>
      {
        if (loc.isValid() && loc.isFileID() && m_sm.getFileID(loc) == m_file)
          return m_sm.getFileOffset(loc);
        problem("a macro is in the way");
        return std::nullopt;
      }

      auto text() const -> StringRef
      {
        return m_sm.getBufferData(m_file);
      }

      auto change(const FunctionDecl *f, const CompoundStmt *body, const std::vector<const Stmt *> &specs) -> void
      {
        if (f->isVariadic())
          return problem("the function takes C variadic arguments");
        std::string names;
        unsigned count = 0;
        for (const Stmt *s : specs)
        {
          if (spec_kind(s) != Spec::Ensures)
            continue;
          const std::string name = "au_promise_" + std::to_string(count++);
          names += ", " + name;
          const auto at = offset(m_sm.getExpansionLoc(s->getBeginLoc()));
          if (!at)
            return;
          const size_t paren = text().find('(', *at);
          if (!text().substr(*at).starts_with("AU_ENSURES") || paren == StringRef::npos)
            return problem("it is inside another macro");
          m_edits[*at] = {static_cast<unsigned>(paren + 1 - *at),
                          "AU_VALIDATOR_PROMISE(" + name + ", (" + copies(f, s) + "), "};
        }

        const SourceLocation last = m_sm.getExpansionRange(specs.back()->getBeginLoc()).getEnd();
        const auto after =
            offset(Lexer::findLocationAfterToken(last, tok::semi, m_sm, m_unit.ctx.getLangOpts(), false));
        const auto end = offset(body->getRBracLoc());
        const auto type = returned(f);
        if (!after || !end || !type)
          return;
        m_edits[*after] = {0, " return ::au::validator::ensured_([&]()" + *type + " {"};
        m_edits[*end] = {0, "}" + names + "); "};

        Moves moves;
        moves.f = f;
        moves.ctx = &m_unit.ctx;
        moves.TraverseStmt(const_cast<CompoundStmt *>(body));
        for (const DeclRefExpr *e : moves.found)
          if (const auto at = offset(e->getLocation()))
          {
            const std::string name = e->getDecl()->getNameAsString();
            m_edits[*at] = {static_cast<unsigned>(name.size()), "static_cast<decltype(" + name + ") &&>(" + name + ")"};
          }
      }

      // Captures that keep what the parameters in the condition were when the function was called.
      auto copies(const FunctionDecl *f, const Stmt *s) -> std::string
      {
        Mentioned seen;
        seen.f = f;
        const VarDecl *result = nullptr;
        const Expr *condition = spec_condition(m_unit, f, s, result);
        if (!condition)
          return "";
        seen.TraverseStmt(const_cast<Expr *>(condition));
        std::string all;
        for (const auto &[name, p] : seen.found)
        {
          const auto same = std::count_if(f->param_begin(), f->param_end(),
                                          [&](const ParmVarDecl *q) { return q->getName() == p->getName(); });
          if (same != 1 || p->isParameterPack())
            problem("it uses a parameter pack");
          else if (!can_copy(p->getType()))
            problem("'" + name + "' cannot be copied, so nothing knows what it was when the function was called");
          all += ", " + name + " = " + name;
        }
        return all;
      }

      auto can_copy(QualType type) -> bool
      {
        CXXRecordDecl *r = type->getAsCXXRecordDecl();
        if (!r || !r->hasDefinition())
          return true;
        const CXXConstructorDecl *c = m_unit.sema.LookupCopyingConstructor(r, Qualifiers::Const);
        return c && !c->isDeleted() && c->getAccess() == AS_public;
      }

      // The return type as a lambda has to state it. Nothing for `auto`, which a lambda works out by itself.
      auto returned(const FunctionDecl *f) -> std::optional<std::string>
      {
        const FunctionTypeLoc type = f->getFunctionTypeLoc();
        if (!type)
        {
          problem("its return type cannot be read");
          return std::nullopt;
        }
        const auto *proto = f->getType()->getAs<FunctionProtoType>();
        if (!proto || !proto->hasTrailingReturn())
        {
          if (const auto *a = f->getDeclaredReturnType()->getAs<AutoType>())
            return a->isDecltypeAuto() ? " -> decltype(auto)" : "";
          problem("only functions with a trailing return type, as in auto f() -> int, can be checked");
          return std::nullopt;
        }
        TypeLoc r = type.getReturnLoc();
        while (const auto a = r.getAs<AttributedTypeLoc>()) // Such as AU_IN, which only auvld reads.
          r = a.getModifiedLoc();
        const auto from = offset(type.getRParenLoc());
        const auto last = offset(r.getEndLoc());
        if (!from || !last)
          return std::nullopt;
        const SourceLocation stop = Lexer::getLocForEndOfToken(r.getEndLoc(), 0, m_sm, m_unit.ctx.getLangOpts());
        const auto to = offset(stop);
        if (!to)
          return std::nullopt;
        // The location of a type leaves out a const in front of it, so start after the arrow.
        const StringRef between = text().slice(*from, *to);
        const size_t arrow = between.find("->");
        if (arrow == StringRef::npos || between.contains("//") || between.contains("/*"))
        {
          problem("its return type cannot be read");
          return std::nullopt;
        }
        std::string all = " " + between.substr(arrow).str();
        std::replace(all.begin(), all.end(), '\n', ' ');
        std::replace(all.begin(), all.end(), '\r', ' ');
        const StringRef rest = text().substr(*to).ltrim();
        for (const StringRef q : {"const", "volatile"})
          if (rest.starts_with(q) && !isAsciiIdentifierContinue(rest.substr(q.size()).front()))
            all += " " + q.str();
        return all;
      }
    };
  } // namespace

  auto find_promises(Unit &unit) -> void
  {
    Finder(unit).TraverseDecl(unit.ctx.getTranslationUnitDecl());
  }
} // namespace av
