// auxid-validator: no exception gets through Strict code.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// Strict and trusted code is written as if every call came back. But code in the binary of a standard library throws
// even if a file is built without exceptions, and another file of the program may catch that:
//
//   auto third(const std::vector<int> &v) -> int { return v.at(3); } // Throws inside of libstdc++.so.
//   try { third(v); } catch (...) {}                                 // In old code. third() is left halfway.
//
// There are two ways to stop the program before that:
//
// - The file is built with exceptions, and every function here is noexcept. The compiler then puts the border into the
//   function itself, so it also holds for callbacks and virtual functions.
// - The file is built without exceptions and without unwind tables. The search for a `catch` ends at a function that
//   has none. A noexcept is not enough there: only a caller that sees it stops at it.
//
// What the compiler writes, such as a copy constructor, cleans up after itself. It needs no mark.

#include "common.hpp"

#include <clang/AST/RecursiveASTVisitor.h>

using namespace clang;

namespace av
{
  namespace
  {
    struct Finder : RecursiveASTVisitor<Finder>
    {
      Unit &unit;
      std::vector<const FunctionDecl *> functions;

      explicit Finder(Unit &u) : unit(u)
      {
      }

      auto shouldVisitTemplateInstantiations() const -> bool
      {
        return true;
      }

      auto TraverseDecl(Decl *d) -> bool
      {
        if (d && !isa<TranslationUnitDecl>(d) &&
            (unit.profile_of(d) == Profile::System || unit.origin_of(d->getLocation()) != Origin::Project))
          return true;
        return RecursiveASTVisitor::TraverseDecl(d);
      }

      auto TraverseLambdaExpr(LambdaExpr *e) -> bool
      {
        add(e->getCallOperator());
        return RecursiveASTVisitor::TraverseLambdaExpr(e);
      }

      auto VisitFunctionDecl(FunctionDecl *f) -> bool
      {
        if (const auto *m = dyn_cast<CXXMethodDecl>(f); !m || !m->getParent()->isLambda())
          add(f);
        return true;
      }

      // Each instance of a template is looked at, because what is noexcept can depend on its types.
      auto add(const FunctionDecl *f) -> void
      {
        const Profile p = unit.profile_of(f);
        if ((p == Profile::Strict || p == Profile::Trusted) && f->doesThisDeclarationHaveABody() && !f->isImplicit() &&
            !f->isDefaulted() && !f->isDeleted() && !f->isDependentContext() && !f->isConsteval())
          functions.push_back(f);
      }
    };

    auto can_throw(const FunctionDecl *f) -> bool
    {
      const auto *type = f->getType()->getAs<FunctionProtoType>();
      if (!type)
        return true;
      if (isUnresolvedExceptionSpec(type->getExceptionSpecType()))
        return !isa<CXXDestructorDecl>(f); // Nobody needed to know. It is noexcept, unless a member's is not.
      return type->canThrow() != CT_Cannot;
    }

    auto name_of(const FunctionDecl *f) -> std::string
    {
      const auto *m = dyn_cast<CXXMethodDecl>(f);
      return m && m->getParent()->isLambda() ? "this lambda" : "'" + f->getNameAsString() + "'";
    }
  } // namespace

  auto check_exceptions(Unit &unit) -> void
  {
    Finder finder(unit);
    finder.TraverseDecl(unit.ctx.getTranslationUnitDecl());
    Object &o = unit.results.objects[unit.results.object];
    o.exceptions = unit.ctx.getLangOpts().CXXExceptions;
    if (!o.exceptions)
    {
      // Only a problem if another file of the program has exceptions, which compare_files() finds out.
      if (!finder.functions.empty() && unit.codegen.UnwindTables != 0)
        o.unwinds = finder.functions.front()->getQualifiedNameAsString();
      return;
    }
    // One report for each file, because one change of the build can solve them all.
    const auto &sm = unit.ctx.getSourceManager();
    std::map<FileID, std::vector<const FunctionDecl *>> open;
    std::set<SourceLocation> seen; // A template has a place for all its instances.
    for (const FunctionDecl *f : finder.functions)
      if (const SourceLocation at = sm.getExpansionLoc(f->getLocation());
          !f->isMain() && can_throw(f) && seen.insert(at).second) // Nothing calls main() that could catch anything.
        open[sm.getFileID(at)].push_back(f);
    for (const auto &[_, all] : open)
    {
      std::vector<Note> notes;
      for (const FunctionDecl *f : llvm::drop_begin(all))
        notes.push_back(unit.note(f->getLocation(), name_of(f) + " needs it too"));
      const std::string more = all.size() == 1 ? "" : ", and " + std::to_string(all.size() - 1) + " more in this file";
      unit.error(all.front()->getLocation(), "exception-border",
                 "this file is built with exceptions, and one could leave " + name_of(all.front()) +
                     " halfway, which nothing here expects. Build the program with -fno-exceptions. Or make this "
                     "noexcept" +
                     more + ", so that the program stops there",
                 std::move(notes));
    }
  }
} // namespace av
