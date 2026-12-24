// auxid-validator: finds out whether a comparison puts things in an order.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// std::sort may leave the container if its comparison contradicts itself, as `a.id <= b.id` does. So Strict only takes
// one whose text shows that it cannot: it compares the same part of both elements with < or >, and may go on to the
// next part where those are equal. What a class of the project does there has to be promised with AU_SORTABLE.

#include "common.hpp"

#include <clang/AST/ExprCXX.h>

using namespace clang;

namespace av
{
  namespace
  {
    struct Order
    {
      const VarDecl *a; // The parameters of the comparison.
      const VarDecl *b;

      struct Compared
      {
        BinaryOperatorKind op;
        const Expr *left;
        const Expr *right;
      };

      static auto bare(const Expr *e) -> const Expr *
      {
        return e->IgnoreUnlessSpelledInSource()->IgnoreParenImpCasts();
      }

      static auto text(QualType t) -> bool
      {
        const std::string n = std_class_name(t->getAsCXXRecordDecl());
        return n == "basic_string" || n == "basic_string_view";
      }

      // What always compares the same way, and is not NaN.
      static auto leaf(QualType t) -> bool
      {
        t = t.getNonReferenceType().getCanonicalType();
        return !t.isVolatileQualified() &&
               (t->isIntegralOrEnumerationType() || text(t) || is_sortable(t->getAsCXXRecordDecl()));
      }

      // Whether an operator is the library's, or belongs to a class that says AU_SORTABLE.
      static auto known(const FunctionDecl *f) -> bool
      {
        if (!f)
          return false;
        if (f->isInStdNamespace())
          return true;
        // is_sortable() has made sure that no other file has one for it.
        const auto *m = dyn_cast<CXXMethodDecl>(f);
        return (m && is_sortable(m->getParent())) || llvm::any_of(f->parameters(), [](const ParmVarDecl *p) {
                 return is_sortable(p->getType().getNonReferenceType()->getAsCXXRecordDecl());
               });
      }

      // The member that a function does nothing but return.
      static auto getter(const CXXMethodDecl *m) -> const FieldDecl *
      {
        const FunctionDecl *def = nullptr;
        if (!m || !m->isConst() || m->isVirtual() || m->getNumParams() != 0 || !m->hasBody(def))
          return nullptr;
        const auto *body = dyn_cast<CompoundStmt>(def->getBody());
        const auto *r = body && body->size() == 1 ? dyn_cast<ReturnStmt>(body->body_front()) : nullptr;
        const auto *e = r && r->getRetValue() ? dyn_cast<MemberExpr>(bare(r->getRetValue())) : nullptr;
        const auto *field = e ? dyn_cast<FieldDecl>(e->getMemberDecl()) : nullptr;
        // An atomic would turn into a number here, and be another one the next time.
        const bool plain =
            field && (leaf(field->getType()) || m->getASTContext().hasSameUnqualifiedType(
                                                    m->getReturnType().getNonReferenceType(), field->getType()));
        return plain && isa<CXXThisExpr>(e->getBase()->IgnoreParenImpCasts()) ? field : nullptr;
      }

      // Whether `x` is to `from` what `y` is to `to`.
      auto same(const Expr *x, const VarDecl *from, const Expr *y, const VarDecl *to) const -> bool
      {
        x = bare(x);
        y = bare(y);
        if (const auto *r = dyn_cast<DeclRefExpr>(x))
        {
          const auto *s = dyn_cast<DeclRefExpr>(y);
          return s && r->getDecl() == from && s->getDecl() == to;
        }
        if (const auto *m = dyn_cast<MemberExpr>(x))
        {
          const auto *n = dyn_cast<MemberExpr>(y);
          return n && isa<FieldDecl>(m->getMemberDecl()) && m->getMemberDecl() == n->getMemberDecl() && !m->isArrow() &&
                 !n->isArrow() && !m->getType().isVolatileQualified() && same(m->getBase(), from, n->getBase(), to);
        }
        if (const auto *c = dyn_cast<CXXMemberCallExpr>(x))
        {
          const auto *d = dyn_cast<CXXMemberCallExpr>(y);
          const CXXMethodDecl *f = c->getMethodDecl();
          if (!d || !f || f != d->getMethodDecl() || c->getNumArgs() != 0 ||
              c->getImplicitObjectArgument()->getType()->isPointerType())
            return false;
          static const std::set<std::string> sizes = {"size", "length", "empty"};
          const std::string cls = std_class_name(f->getParent());
          const bool size =
              !cls.empty() && f->isConst() && f->getDeclName().isIdentifier() && sizes.count(f->getNameAsString()) != 0;
          return (size || getter(f)) && same(c->getImplicitObjectArgument(), from, d->getImplicitObjectArgument(), to);
        }
        return false;
      }

      // Every part of two std::tie(...), or the two sides themselves.
      auto same_parts(const Expr *x, const VarDecl *from, const Expr *y, const VarDecl *to) const -> bool
      {
        const auto *c = dyn_cast<CallExpr>(bare(x));
        const auto *d = dyn_cast<CallExpr>(bare(y));
        const FunctionDecl *f = c ? c->getDirectCallee() : nullptr;
        const FunctionDecl *g = d ? d->getDirectCallee() : nullptr;
        if (f && g && !isa<CXXMethodDecl>(f) && f->isInStdNamespace() && g->isInStdNamespace() &&
            f->getDeclName().isIdentifier() && g->getDeclName().isIdentifier() && f->getName() == "tie" &&
            g->getName() == "tie")
        {
          if (c->getNumArgs() != d->getNumArgs() || c->getNumArgs() == 0)
            return false;
          for (unsigned i = 0; i < c->getNumArgs(); ++i)
            // The library would compare an enum by an operator< of the project, if there is one.
            if (!leaf(c->getArg(i)->getType()) || c->getArg(i)->getType()->isEnumeralType() ||
                !same(c->getArg(i), from, d->getArg(i), to))
              return false;
          return true;
        }
        return leaf(bare(x)->getType()) && leaf(bare(y)->getType()) && same(x, from, y, to);
      }

      auto compared(const Expr *e) const -> std::optional<Compared>
      {
        e = e->IgnoreParenImpCasts();
        if (const auto *c = dyn_cast<ExprWithCleanups>(e))
          e = c->getSubExpr()->IgnoreParenImpCasts();
        if (const auto *o = dyn_cast<BinaryOperator>(e))
          return Compared{o->getOpcode(), o->getLHS(), o->getRHS()};
        if (const auto *r = dyn_cast<CXXRewrittenBinaryOperator>(e))
        {
          const auto form = r->getDecomposedForm();
          // `a < b` may be made of an operator<=> that somebody wrote.
          const auto *made = dyn_cast<CXXOperatorCallExpr>(form.InnerBinOp->IgnoreImplicit());
          if (made ? !known(made->getDirectCallee()) : !isa<BinaryOperator>(form.InnerBinOp->IgnoreImplicit()))
            return std::nullopt;
          return Compared{form.Opcode, form.LHS, form.RHS};
        }
        const auto *o = dyn_cast<CXXOperatorCallExpr>(e);
        if (!o || o->getNumArgs() != 2 || !known(o->getDirectCallee()) || !o->isInfixBinaryOp())
          return std::nullopt;
        return Compared{BinaryOperator::getOverloadedOpcode(o->getOperator()), o->getArg(0), o->getArg(1)};
      }

      // Whether both sides are the same part, one of each element.
      auto is_pair(const Compared &c) const -> bool
      {
        return same_parts(c.left, a, c.right, b) || same_parts(c.left, b, c.right, a);
      }

      auto equal_parts(const Compared &x, const Compared &y) const -> bool
      {
        // Of `y`, one side belongs to `a`, as one side of `x` does.
        return same_parts(x.left, a, y.left, a) || same_parts(x.left, b, y.left, b) ||
               same_parts(x.left, a, y.right, a) || same_parts(x.left, b, y.right, b);
      }

      auto less(const Expr *e) const -> std::optional<Compared>
      {
        const auto c = compared(e);
        return c && (c->op == BO_LT || c->op == BO_GT) && is_pair(*c) ? c : std::nullopt;
      }

      // `x != y ? x < y : rest`, however it is written.
      auto chosen(const Expr *condition, const Expr *yes, const Expr *no) const -> bool
      {
        const auto c = compared(condition);
        if (!c || (c->op != BO_NE && c->op != BO_EQ) || !is_pair(*c))
          return false;
        if (c->op == BO_EQ)
          std::swap(yes, no);
        const auto first = less(yes);
        return first && equal_parts(*c, *first) && is_order(no);
      }

      auto is_order(const Expr *e) const -> bool
      {
        e = e->IgnoreParenImpCasts();
        if (const auto *c = dyn_cast<ExprWithCleanups>(e))
          e = c->getSubExpr()->IgnoreParenImpCasts();
        if (const auto *c = dyn_cast<ConditionalOperator>(e))
          return chosen(c->getCond(), c->getTrueExpr(), c->getFalseExpr());
        // `x < y || (x == y && rest)`
        if (const auto *o = dyn_cast<BinaryOperator>(e); o && o->getOpcode() == BO_LOr)
        {
          const auto first = less(o->getLHS());
          const auto *both = dyn_cast<BinaryOperator>(o->getRHS()->IgnoreParenImpCasts());
          const auto equal = both && both->getOpcode() == BO_LAnd ? compared(both->getLHS()) : std::nullopt;
          return first && equal && equal->op == BO_EQ && is_pair(*equal) && equal_parts(*first, *equal) &&
                 is_order(both->getRHS());
        }
        return less(e).has_value();
      }

      auto is_order(ArrayRef<const Stmt *> body) const -> bool
      {
        if (body.empty())
          return false;
        if (const auto *r = dyn_cast<ReturnStmt>(body.front()))
          return r->getRetValue() && is_order(r->getRetValue());
        // `if (x != y) return x < y;`, and then the rest.
        const auto *i = dyn_cast<IfStmt>(body.front());
        if (!i || i->getElse() || i->getInit() || i->getConditionVariable())
          return false;
        const Stmt *then = i->getThen();
        if (const auto *block = dyn_cast<CompoundStmt>(then); block && block->size() == 1)
          then = block->body_front();
        const auto *r = dyn_cast<ReturnStmt>(then);
        const auto c = compared(i->getCond());
        const auto first = r && r->getRetValue() ? less(r->getRetValue()) : std::nullopt;
        return c && c->op == BO_NE && is_pair(*c) && first && equal_parts(*c, *first) && is_order(body.drop_front());
      }
    };
  } // namespace

  auto sortable_reason(const CXXRecordDecl *r) -> std::optional<std::string>
  {
    for (const auto *a : pattern_of(r)->specific_attrs<AnnotateAttr>())
    {
      if (a->getAnnotation() != "au::sortable")
        continue;
      const Expr *e = a->args_size() > 0 ? a->args_begin()[0] : nullptr;
      if (const auto *c = dyn_cast_or_null<ConstantExpr>(e))
        e = c->getSubExpr();
      const auto *s = e ? dyn_cast<StringLiteral>(e->IgnoreParenImpCasts()) : nullptr;
      return s ? s->getString().str() : std::string();
    }
    return std::nullopt;
  }

  auto is_sortable(const CXXRecordDecl *r) -> bool
  {
    if (!r || !sortable_reason(r))
      return false;
    r = pattern_of(r);
    ASTContext &ctx = r->getASTContext();
    const SourceManager &sm = ctx.getSourceManager();
    const auto file_of = [&](const Decl *d) { return sm.getFilename(sm.getExpansionLoc(d->getLocation())); };
    const auto takes_it = [&](const FunctionDecl *f) {
      return llvm::any_of(f->parameters(), [&](const ParmVarDecl *p) {
        const QualType t = p->getType().getNonReferenceType();
        const CXXRecordDecl *of = t->getAsCXXRecordDecl();
        if (const auto *s = t->getAs<TemplateSpecializationType>(); s && !of)
          if (const auto *c = dyn_cast_or_null<ClassTemplateDecl>(s->getTemplateName().getAsTemplateDecl()))
            of = c->getTemplatedDecl();
        return of && pattern_of(of) == r;
      });
    };
    // The one who wrote the class only spoke for the comparisons next to it.
    for (const OverloadedOperatorKind op : {OO_Less, OO_Greater, OO_Spaceship, OO_EqualEqual, OO_ExclaimEqual})
      for (const NamedDecl *d : r->getEnclosingNamespaceContext()->lookup(ctx.DeclarationNames.getCXXOperatorName(op)))
        if (const FunctionDecl *f = d->getAsFunction(); f && takes_it(f) && file_of(f) != file_of(r))
          return false;
    return true;
  }

  auto is_order(const FunctionDecl *f) -> bool
  {
    const auto *body = dyn_cast_or_null<CompoundStmt>(f->getBody());
    if (!body || f->getNumParams() != 2)
      return false;
    const Order order{f->getParamDecl(0), f->getParamDecl(1)};
    const std::vector<const Stmt *> statements(body->body_begin(), body->body_end());
    return order.is_order(statements);
  }
} // namespace av
