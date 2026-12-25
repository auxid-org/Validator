// auxid-validator: finds a copy that is changed, and that nobody looks at.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// One missing `&` makes a copy, and then the change is lost:
//
//   auto item = items[i];
//   item.count = 3;                      // items[i] stays as it was.
//   for (auto [name, price] : prices)
//     price *= 2;                        // So do the prices.
//
// Only a variable that nothing reads at all is reported, and only if its type owns everything in it. So the change
// cannot be seen from anywhere else. A call that this does not know counts as reading.

#include "common.hpp"

#include <clang/AST/RecursiveASTVisitor.h>

using namespace clang;

namespace av
{
  namespace
  {
    auto class_of(QualType t) -> const CXXRecordDecl *
    {
      const CXXRecordDecl *r = t->getAsCXXRecordDecl();
      return r && r->hasDefinition() ? r->getDefinition() : nullptr;
    }

    // A container or a value of the standard library or of Auxid that owns what is in it.
    auto is_container(const CXXRecordDecl *r) -> bool
    {
      const std::string name = r->getQualifiedNameAsString();
      const StringRef n = r->getName();
      if (r->isInStdNamespace())
        return llvm::is_contained({"basic_string", "vector", "array", "deque", "list", "map", "multimap", "set",
                                   "multiset", "unordered_map", "unordered_set", "optional", "pair", "tuple", "variant",
                                   "bitset", "queue", "stack", "priority_queue"},
                                  n);
      return StringRef(name).starts_with("au::containers::") &&
             llvm::is_contained(
                 {"BasicString", "CompactVec", "TinyVec", "HashMap", "HashSet", "SlotMap", "Option", "Pair"}, n);
    }

    // True if a change of such a value can only be seen in the value itself.
    auto owns_all(QualType t, std::set<const Type *> &seen) -> bool
    {
      t = t.getCanonicalType().getUnqualifiedType();
      if (t->isArithmeticType() || t->isEnumeralType() || !seen.insert(t.getTypePtr()).second)
        return true;
      if (const auto *a = dyn_cast<ConstantArrayType>(t.getTypePtr()))
        return owns_all(a->getElementType(), seen);
      const CXXRecordDecl *r = class_of(t);
      if (!r)
        return false;
      if (is_container(r))
      {
        const auto *s = dyn_cast<ClassTemplateSpecializationDecl>(r);
        const auto one = [&](const TemplateArgument &a, const auto &self) -> bool {
          if (a.getKind() == TemplateArgument::Pack)
            return llvm::all_of(a.pack_elements(), [&](const TemplateArgument &x) { return self(x, self); });
          // The other arguments, such as an allocator or a comparison, have no value to change.
          return a.getKind() != TemplateArgument::Type ||
                 (class_of(a.getAsType()) && class_of(a.getAsType())->isEmpty()) || owns_all(a.getAsType(), seen);
        };
        return !s ||
               llvm::all_of(s->getTemplateArgs().asArray(), [&](const TemplateArgument &a) { return one(a, one); });
      }
      const CXXDestructorDecl *end = r->getDestructor();
      if (r->isInStdNamespace() || r->isUnion() || r->isLambda() || (end && end->isUserProvided()))
        return false;
      return llvm::all_of(r->bases(), [&](const CXXBaseSpecifier &b) { return owns_all(b.getType(), seen); }) &&
             llvm::all_of(r->fields(), [&](const FieldDecl *f) { return owns_all(f->getType(), seen); });
    }

    struct Copies : RecursiveASTVisitor<Copies>
    {
      std::map<const VarDecl *, SourceLocation> changed; // Copies, and where the first change is.
      std::set<const VarDecl *> copies;
      std::set<const VarDecl *> read;

      auto shouldVisitImplicitCode() const -> bool
      {
        return true; // The variable of a range-based for is copied in there.
      }

      // What `auto [a, b]` does with a std::pair, in hidden code, is no use of it.
      auto TraverseBindingDecl(BindingDecl *) -> bool
      {
        return true;
      }

      auto VisitVarDecl(VarDecl *v) -> bool
      {
        QualType t = v->getType();
        std::set<const Type *> seen;
        if (v->isImplicit() || v->isInitCapture() || !v->hasLocalStorage() || t->isDependentType() ||
            t->isReferenceType() || t.isConstQualified() || t.isVolatileQualified() || v->hasAttr<UnusedAttr>() ||
            !(isa<ParmVarDecl>(v) || copied(v->getInit())) || !owns_all(t, seen))
          return true;
        copies.insert(v);
        return true;
      }

      // The results of these are not used.
      auto VisitCompoundStmt(CompoundStmt *s) -> bool
      {
        for (Stmt *x : s->body())
          unused(x);
        return true;
      }

      auto VisitIfStmt(IfStmt *s) -> bool
      {
        unused(s->getThen());
        unused(s->getElse());
        return true;
      }

      auto VisitForStmt(ForStmt *s) -> bool
      {
        unused(s->getInc());
        unused(s->getBody());
        return true;
      }

      auto VisitCXXForRangeStmt(CXXForRangeStmt *s) -> bool
      {
        unused(s->getBody());
        return true;
      }

      auto VisitWhileStmt(WhileStmt *s) -> bool
      {
        unused(s->getBody());
        return true;
      }

      auto VisitDoStmt(DoStmt *s) -> bool
      {
        unused(s->getBody());
        return true;
      }

      auto VisitSwitchCase(SwitchCase *s) -> bool
      {
        unused(s->getSubStmt());
        return true;
      }

      auto VisitLambdaExpr(LambdaExpr *e) -> bool
      {
        for (const LambdaCapture &c : e->captures())
          if (c.capturesVariable())
            if (const auto *v = dyn_cast<VarDecl>(c.getCapturedVar()))
              read.insert(v);
        return true;
      }

      auto VisitDeclRefExpr(DeclRefExpr *e) -> bool
      {
        const VarDecl *v = variable(e);
        if (!v)
          return true;
        if (m_changes.count(e))
          changed.try_emplace(v, e->getLocation());
        else
          read.insert(v);
        return true;
      }

  private:
      std::set<const DeclRefExpr *> m_changes;

      // For `auto [a, b] = x`, the hidden variable that `a` is a part of.
      static auto variable(const DeclRefExpr *e) -> const VarDecl *
      {
        if (const auto *b = dyn_cast<BindingDecl>(e->getDecl()))
          return dyn_cast_or_null<VarDecl>(b->getDecomposedDecl());
        return dyn_cast<VarDecl>(e->getDecl());
      }

      // True if this copies something that is still there afterwards.
      static auto copied(const Expr *init) -> bool
      {
        if (!init)
          return false;
        const Expr *e = init->IgnoreUnlessSpelledInSource();
        if (const auto *c = dyn_cast<CXXConstructExpr>(init->IgnoreImplicit()))
        {
          if (!c->getConstructor()->isCopyConstructor() || c->getNumArgs() == 0)
            return false;
          e = c->getArg(0);
        }
        e = e->IgnoreParenImpCasts();
        // A literal and the like are no lvalues, and a number that starts at another one is an everyday thing.
        return e->isLValue() && !isa<StringLiteral>(e) && (init->getType()->isRecordType() || !isa<DeclRefExpr>(e));
      }

      auto unused(const Stmt *s) -> void
      {
        const auto *e = dyn_cast_or_null<Expr>(s);
        if (!e)
          return;
        e = e->IgnoreParenImpCasts();
        if (const auto *c = dyn_cast<ExprWithCleanups>(e))
          return unused(c->getSubExpr());
        if (const auto *b = dyn_cast<CXXBindTemporaryExpr>(e))
          return unused(b->getSubExpr());
        if (const auto *b = dyn_cast<BinaryOperator>(e))
        {
          if (b->isAssignmentOp())
            change(b->getLHS());
        }
        else if (const auto *u = dyn_cast<UnaryOperator>(e))
        {
          if (u->isIncrementDecrementOp())
            change(u->getSubExpr());
        }
        else if (const auto *o = dyn_cast<CXXOperatorCallExpr>(e))
        {
          const CXXRecordDecl *r = class_of(o->getNumArgs() ? o->getArg(0)->getType() : QualType(o->getType()));
          const auto *m = dyn_cast_or_null<CXXMethodDecl>(o->getDirectCallee());
          // An assignment that somebody wrote may do anything.
          if (o->isAssignmentOp() && m && r && (is_container(r) || !m->isUserProvided()))
            change(o->getArg(0));
        }
        else if (const auto *c = dyn_cast<CXXMemberCallExpr>(e))
        {
          const CXXMethodDecl *m = c->getMethodDecl();
          if (m && !m->isConst() && !m->isStatic() && is_container(m->getParent()))
            change(c->getImplicitObjectArgument());
        }
      }

      // Follows the way from what is changed to the variable that it is in.
      auto change(const Expr *e) -> void
      {
        while (true)
        {
          e = e->IgnoreParenImpCasts();
          if (const auto *d = dyn_cast<DeclRefExpr>(e))
          {
            m_changes.insert(d);
            return;
          }
          if (const auto *m = dyn_cast<MemberExpr>(e); m && !m->isArrow() && isa<FieldDecl>(m->getMemberDecl()))
            e = m->getBase();
          else if (const auto *a = dyn_cast<ArraySubscriptExpr>(e);
                   a && a->getBase()->IgnoreParenImpCasts()->getType()->isArrayType())
            e = a->getBase();
          else if (const auto *o = dyn_cast<CXXOperatorCallExpr>(e);
                   o && o->getOperator() == OO_Subscript && in_container(o->getArg(0)))
            e = o->getArg(0);
          else if (const auto *c = dyn_cast<CXXMemberCallExpr>(e);
                   c && c->getMethodDecl() && c->getMethodDecl()->getIdentifier() &&
                   llvm::is_contained({"at", "front", "back", "value"}, c->getMethodDecl()->getName()) &&
                   in_container(c->getImplicitObjectArgument()))
            e = c->getImplicitObjectArgument();
          else
            return;
        }
      }

      static auto in_container(const Expr *e) -> bool
      {
        const CXXRecordDecl *r = class_of(e->IgnoreParenImpCasts()->getType());
        return r && is_container(r);
      }
    };
  } // namespace

  auto check_copies(Unit &unit, ArrayRef<const FunctionDecl *> functions) -> void
  {
    std::set<const VarDecl *> reported;
    for (const FunctionDecl *f : functions)
    {
      if (!f->hasBody() || trusted_reason(f) || f->isTemplateInstantiation())
        continue;
      const FunctionDecl *body = nullptr;
      f->hasBody(body);
      Copies copies;
      for (ParmVarDecl *p : body->parameters())
        copies.VisitVarDecl(p);
      copies.TraverseStmt(body->getBody());
      for (const auto &[v, where] : copies.changed)
        if (copies.copies.count(v) && !copies.read.count(v) && reported.insert(v).second)
        {
          const std::string name = v->getNameAsString();
          unit.error(where, "lost-change",
                     (name.empty() ? std::string("this") : "'" + name + "'") +
                         " is a copy, and this changes only the copy: nobody reads it afterwards. To change the "
                         "original, take a reference, as in 'auto &'",
                     {unit.note(v->getLocation(), "the copy is made here")});
        }
    }
  }
} // namespace av
