// auxid-validator: warns when a number that may have a sign is only checked for being below 0.
//
// au::parse_int() reads "-0" as 0, so `*n < 0` lets it through. That is right for a program that takes any number from
// 0, and wrong for one that takes digits. Nobody sees it in the code, so it is said here.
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
    auto is_from(const FunctionDecl *f, StringRef space) -> bool
    {
      const DeclContext *c = f->getDeclContext()->getEnclosingNamespaceContext();
      while (const auto *n = dyn_cast<NamespaceDecl>(c))
      {
        if (n->getName() == space && n->getParent()->getRedeclContext()->isTranslationUnit())
          return true;
        c = n->getParent()->getEnclosingNamespaceContext();
      }
      return false;
    }

    // au::parse_int<T>() for a T that has a sign.
    auto reads_sign(const CallExpr *e) -> bool
    {
      const FunctionDecl *f = e->getDirectCallee();
      if (!f || !f->getIdentifier() || f->getName() != "parse_int" || !is_from(f, "au"))
        return false;
      const TemplateArgumentList *args = f->getTemplateSpecializationArgs();
      return args && args->size() > 0 && args->get(0).getKind() == TemplateArgument::Type &&
             args->get(0).getAsType()->isSignedIntegerType();
    }

    class Reader : public RecursiveASTVisitor<Reader>
    {
  public:
      explicit Reader(Unit &unit) : m_unit(unit)
      {
      }

      auto VisitVarDecl(VarDecl *v) -> bool
      {
        if (v->isLocalVarDecl() && v->hasInit())
          if (const CallExpr *from = source(v->getInit()))
            m_numbers[v] = from;
        return true;
      }

      auto VisitCXXForRangeStmt(CXXForRangeStmt *s) -> bool
      {
        look_at(s->getRangeInit());
        return true;
      }

      auto VisitCallExpr(CallExpr *e) -> bool
      {
        const FunctionDecl *f = e->getDirectCallee();
        if (!f)
          return true;
        // Something of the program that says yes or no about the text.
        if (!is_from(f, "au") && !is_from(f, "std"))
        {
          if (f->getReturnType()->isBooleanType())
            for (const Expr *a : e->arguments())
              look_at(a);
          return true;
        }
        const Expr *object = nullptr;
        // Not whether there is a text at all, as in `if (!word)`.
        if (const auto *m = dyn_cast<CXXMemberCallExpr>(e); m && f->getIdentifier() && is_look(f->getName()))
          object = m->getImplicitObjectArgument();
        else if (const auto *o = dyn_cast<CXXOperatorCallExpr>(e); o && o->getOperator() == OO_Subscript)
          object = o->getArg(0);
        if (object)
          look_at(object);
        return true;
      }

      auto VisitBinaryOperator(BinaryOperator *e) -> bool
      {
        if (!e->isComparisonOp())
          return true;
        compare(e->getLHS(), e->getOpcode(), e->getRHS(), e);
        compare(e->getRHS(), BinaryOperator::reverseComparisonOp(e->getOpcode()), e->getLHS(), e);
        return true;
      }

      auto report() -> void
      {
        for (const auto &[call, at] : m_from_zero)
        {
          const ValueDecl *text = call->getNumArgs() > 0 ? root(call->getArg(0)) : nullptr;
          if (m_not_zero.count(call) != 0 || (text && m_looked.count(text) != 0))
            continue;
          m_unit.warning(at, "signed-digits",
                         "\"-0\" gets through here, because parse_int() reads a sign, and -0 is not below 0. If only "
                         "digits are allowed, parse_digits() refuses it");
        }
      }

  private:
      Unit &m_unit;
      std::map<const ValueDecl *, const CallExpr *> m_numbers; // What was parsed, and where.
      std::vector<std::pair<const CallExpr *, SourceLocation>> m_from_zero;
      std::set<const CallExpr *> m_not_zero; // Compared so that 0 is out too.
      std::set<const ValueDecl *> m_looked;  // Texts that the function looks at by itself.

      static auto is_look(StringRef name) -> bool
      {
        return name == "starts_with" || name == "front" || name == "at" || name == "contains" || name == "begin" ||
               name == "data" || name.starts_with("find");
      }

      // The variable that a text is, or is a part of.
      static auto root(const Expr *e) -> const ValueDecl *
      {
        for (int steps = 0; e && steps < 16; ++steps)
        {
          e = e->IgnoreParenImpCasts();
          if (const auto *r = dyn_cast<DeclRefExpr>(e))
            return r->getDecl();
          if (const auto *m = dyn_cast<CXXMemberCallExpr>(e))
            e = m->getImplicitObjectArgument();
          else if (const auto *m = dyn_cast<MemberExpr>(e))
            return m->getMemberDecl();
          else if (const auto *o = dyn_cast<CXXOperatorCallExpr>(e); o && o->getNumArgs() > 0)
            e = o->getArg(0);
          else if (const auto *c = dyn_cast<CXXConstructExpr>(e); c && c->getNumArgs() > 0)
            e = c->getArg(0);
          else if (const auto *t = dyn_cast<MaterializeTemporaryExpr>(e))
            e = t->getSubExpr();
          else if (const auto *b = dyn_cast<CXXBindTemporaryExpr>(e))
            e = b->getSubExpr();
          else if (const auto *c = dyn_cast<ExplicitCastExpr>(e))
            e = c->getSubExpr();
          else
            return nullptr;
        }
        return nullptr;
      }

      auto look_at(const Expr *text) -> void
      {
        if (const ValueDecl *d = root(text))
          m_looked.insert(d);
      }

      // The call that a number comes from, also through `*n`, `n.unwrap()` and AU_TRY. Not if something was added.
      auto source(const Expr *e) -> const CallExpr *
      {
        for (int steps = 0; e && steps < 24; ++steps)
        {
          e = e->IgnoreParenImpCasts();
          if (const auto *r = dyn_cast<DeclRefExpr>(e))
          {
            const auto it = m_numbers.find(r->getDecl());
            return it == m_numbers.end() ? nullptr : it->second;
          }
          if (const auto *m = dyn_cast<CXXMemberCallExpr>(e))
            e = m->getImplicitObjectArgument();
          else if (const auto *o = dyn_cast<CXXOperatorCallExpr>(e))
            e = o->getOperator() == OO_Star ? o->getArg(0) : nullptr;
          else if (const auto *c = dyn_cast<CallExpr>(e))
          {
            if (reads_sign(c))
              return c;
            const FunctionDecl *f = c->getDirectCallee();
            e = f && f->getIdentifier() && f->getName() == "move" && c->getNumArgs() == 1 ? c->getArg(0) : nullptr;
          }
          else if (const auto *s = dyn_cast<StmtExpr>(e)) // AU_TRY: the variable in it, and its value at the end.
          {
            for (const Stmt *x : s->getSubStmt()->body())
              if (const auto *d = dyn_cast<DeclStmt>(x))
                for (const Decl *one : d->decls())
                  if (auto *v = dyn_cast<VarDecl>(const_cast<Decl *>(one)))
                    VisitVarDecl(v);
            const auto *last = s->getSubStmt()->body_empty() ? nullptr : s->getSubStmt()->body_back();
            e = dyn_cast_or_null<Expr>(last);
          }
          else if (const auto *c = dyn_cast<CXXConstructExpr>(e))
            e = c->getNumArgs() == 1 ? c->getArg(0) : nullptr;
          else if (const auto *t = dyn_cast<MaterializeTemporaryExpr>(e))
            e = t->getSubExpr();
          else if (const auto *b = dyn_cast<CXXBindTemporaryExpr>(e))
            e = b->getSubExpr();
          else if (const auto *w = dyn_cast<ExprWithCleanups>(e))
            e = w->getSubExpr();
          else if (const auto *c = dyn_cast<ExplicitCastExpr>(e))
            e = c->getSubExpr();
          else
            return nullptr;
        }
        return nullptr;
      }

      auto compare(const Expr *number, BinaryOperatorKind op, const Expr *with, const BinaryOperator *whole) -> void
      {
        Expr::EvalResult value;
        if (with->isValueDependent() || !with->getType()->isIntegralOrEnumerationType() ||
            !with->EvaluateAsInt(value, m_unit.ctx))
          return;
        const CallExpr *from = source(number);
        if (!from)
          return;
        const llvm::APSInt &n = value.Val.getInt();
        const bool zero = n == 0;
        const bool one = n == 1;
        const bool minus = n == -1;
        if ((zero && (op == BO_LT || op == BO_GE)) || (minus && (op == BO_LE || op == BO_GT)))
        {
          if (llvm::none_of(m_from_zero, [&](const auto &x) { return x.first == from; }))
            m_from_zero.emplace_back(from, whole->getOperatorLoc());
        }
        else if ((zero && (op == BO_LE || op == BO_GT || op == BO_EQ || op == BO_NE)) ||
                 (one && (op == BO_LT || op == BO_GE)))
          m_not_zero.insert(from);
      }
    };
  } // namespace

  auto check_digits(Unit &unit, ArrayRef<const FunctionDecl *> functions) -> void
  {
    std::set<const FunctionDecl *> seen;
    for (const FunctionDecl *f : functions)
      if (f->hasBody() && !trusted_reason(f) && !f->isTemplateInstantiation() &&
          seen.insert(f->getCanonicalDecl()).second)
      {
        Reader reader(unit);
        reader.TraverseStmt(f->getBody());
        reader.report();
      }
  }
} // namespace av
