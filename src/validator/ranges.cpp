// auxid-validator: warns when a block of a list is taken to be in one piece, and nested calls put more into it.
//
//   const usize start = state.args.size();
//   while (more(state)) { state.args.push_back(parse(state)); ++count; }
//   // [start, start + count) also has what parse() put there.
//
// This only looks at functions that can reach themselves again from that loop, because then it surely happens.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#include "common.hpp"

#include <clang/AST/RecursiveASTVisitor.h>

using namespace clang;

namespace av
{
  namespace
  {
    using Path = std::vector<const ValueDecl *>; // `state.args` is state and args, and a member alone is itself.

    // Empty for a list that a function owns itself, because a nested call has its own.
    auto path_of(const Expr *e) -> Path
    {
      Path path;
      for (int steps = 0; e && steps < 16; ++steps)
      {
        e = e->IgnoreParenImpCasts();
        if (const auto *m = dyn_cast<MemberExpr>(e))
        {
          path.push_back(m->getMemberDecl());
          e = m->getBase();
        }
        else if (isa<CXXThisExpr>(e))
          return path;
        else if (const auto *r = dyn_cast<DeclRefExpr>(e))
        {
          const auto *v = dyn_cast<VarDecl>(r->getDecl());
          if (!v || (v->isLocalVarDecl() && !v->isStaticLocal() && !v->getType()->isReferenceType()) ||
              (isa<ParmVarDecl>(v) && !v->getType()->isReferenceType()))
            return {};
          path.push_back(v);
          return path;
        }
        else
          return {};
      }
      return {};
    }

    auto name_of(const CXXMemberCallExpr *e) -> StringRef
    {
      const CXXMethodDecl *m = e->getMethodDecl();
      return m && m->getIdentifier() ? m->getName() : StringRef();
    }

    class Calls : public RecursiveASTVisitor<Calls>
    {
  public:
      std::set<const FunctionDecl *> to;

      auto VisitCallExpr(CallExpr *e) -> bool
      {
        if (const FunctionDecl *f = e->getDirectCallee())
          to.insert(f->getCanonicalDecl());
        return true;
      }
    };

    // What happens to lists in one piece of code.
    class Lists : public RecursiveASTVisitor<Lists>
    {
  public:
      std::set<Path> grown;
      std::set<Path> cut; // Taken away again, so that each call leaves the list as it was.

      auto VisitCXXMemberCallExpr(CXXMemberCallExpr *e) -> bool
      {
        const StringRef name = name_of(e);
        const Path path = path_of(e->getImplicitObjectArgument());
        if (path.empty())
          return true;
        if (name == "push_back" || name == "emplace_back")
          grown.insert(path);
        else if (name == "resize" || name == "pop_back" || name == "erase" || name == "truncate" || name == "clear" ||
                 name == "pop")
          cut.insert(path);
        return true;
      }
    };

    struct Start
    {
      const VarDecl *variable;
      Path list;
    };

    // The variables that say where a list ended, and the loops.
    class Reader : public RecursiveASTVisitor<Reader>
    {
  public:
      std::vector<Start> starts;
      std::vector<Stmt *> loops;

      auto VisitVarDecl(VarDecl *v) -> bool
      {
        const Expr *e = v->isLocalVarDecl() && v->hasInit() ? v->getInit()->IgnoreParenImpCasts() : nullptr;
        while (const auto *c = dyn_cast_or_null<ExplicitCastExpr>(e))
          e = c->getSubExpr()->IgnoreParenImpCasts();
        const auto *call = dyn_cast_or_null<CXXMemberCallExpr>(e);
        if (call && name_of(call) == "size")
          if (Path list = path_of(call->getImplicitObjectArgument()); !list.empty())
            starts.push_back({v, std::move(list)});
        return true;
      }

      auto VisitStmt(Stmt *s) -> bool
      {
        if (isa<ForStmt, WhileStmt, DoStmt, CXXForRangeStmt>(s))
          loops.push_back(s);
        return true;
      }
    };
  } // namespace

  auto check_ranges(Unit &unit, ArrayRef<const FunctionDecl *> functions) -> void
  {
    std::map<const FunctionDecl *, std::set<const FunctionDecl *>> calls;
    std::vector<const FunctionDecl *> order;
    for (const FunctionDecl *f : functions)
      if (f->hasBody() && !trusted_reason(f) && calls.count(f->getCanonicalDecl()) == 0)
      {
        Calls c;
        c.TraverseStmt(f->getBody());
        calls[f->getCanonicalDecl()] = std::move(c.to);
        order.push_back(f->getCanonicalDecl());
      }
    // Whether a call to one of these can get to `goal`.
    const auto reaches = [&](const std::set<const FunctionDecl *> &from, const FunctionDecl *goal) {
      std::set<const FunctionDecl *> seen(from);
      std::vector<const FunctionDecl *> open(from.begin(), from.end());
      while (!open.empty())
      {
        const FunctionDecl *f = open.back();
        open.pop_back();
        if (f == goal)
          return true;
        if (const auto it = calls.find(f); it != calls.end())
          for (const FunctionDecl *next : it->second)
            if (seen.insert(next).second)
              open.push_back(next);
      }
      return false;
    };

    const SourceManager &sm = unit.ctx.getSourceManager();
    for (const FunctionDecl *f : order)
    {
      if (!reaches(calls[f], f))
        continue;
      Stmt *body = f->getBody();
      Reader reader;
      reader.TraverseStmt(body);
      Lists all;
      all.TraverseStmt(body);
      std::set<const VarDecl *> reported;
      for (const Start &start : reader.starts)
      {
        if (all.cut.count(start.list) != 0)
          continue;
        for (Stmt *loop : reader.loops)
        {
          if (!sm.isBeforeInTranslationUnit(start.variable->getLocation(), loop->getBeginLoc()))
            continue;
          Lists in;
          in.TraverseStmt(loop);
          Calls inner;
          inner.TraverseStmt(loop);
          if (in.grown.count(start.list) == 0 || !reaches(inner.to, f))
            continue;

          // Used after the loop, as the place where the block starts.
          class After : public RecursiveASTVisitor<After>
          {
        public:
            const VarDecl *variable;
            SourceLocation end;
            const SourceManager *sm;
            bool found = false;

            auto VisitDeclRefExpr(DeclRefExpr *e) -> bool
            {
              found |= e->getDecl() == variable && sm->isBeforeInTranslationUnit(end, e->getLocation());
              return true;
            }
          } after;

          after.variable = start.variable;
          after.end = loop->getEndLoc();
          after.sm = &sm;
          after.TraverseStmt(body);
          if (!after.found || !reported.insert(start.variable).second)
            continue;
          const std::string list = start.list.front()->getNameAsString();
          unit.warning(
              start.variable->getLocation(), "mixed-range",
              "'" + start.variable->getNameAsString() + "' is where '" + list + "' ends now, and the loop in line " +
                  std::to_string(sm.getExpansionLineNumber(loop->getBeginLoc())) +
                  " adds to it. But that loop can call '" + f->getNameAsString() + "' again, which adds to the same '" +
                  list + "', so what this call adds is not in one piece");
        }
      }
    }
  }
} // namespace av
