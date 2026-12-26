// auxid-validator: what functions need from their callers that their types do not show.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// A trusted function vouches for itself: Strict code may call it with anything. Some cannot do that, because they are
// only right if the caller keeps a promise that nothing checks, like an index without a bounds check. Those say
// AU_NEEDS_TRUSTED("the promise"), and only trusted code may call them, or name them.
//
// A constructor can also run inside a library function, as in optional<View>().emplace(p, 100). Whoever wrote that
// function did not know which constructor it would be, so its trusted code does not vouch for the promise. What such
// functions call is followed, and a marked constructor counts unless the template itself names its class.
//
// AU_NULL_TERMINATED const char *s is a promise that can be checked: s has to be a literal, or come from something that
// says the same.

#include "common.hpp"

#include <clang/AST/RecursiveASTVisitor.h>

using namespace clang;

namespace av
{
  namespace
  {
    auto is_char_pointer(QualType t) -> bool
    {
      t = t.getNonReferenceType();
      const QualType to = t->isPointerType() ? t->getPointeeType()
                          : t->isArrayType() ? QualType(t->getPointeeOrArrayElementType(), 0)
                                             : QualType();
      return !to.isNull() && to->isAnyCharacterType();
    }

    // Nested namespaces too, such as std::filesystem.
    auto in_library(const Decl *d) -> bool
    {
      for (const DeclContext *c = d->getDeclContext(); c; c = c->getParent())
        if (c->isStdNamespace())
          return true;
      return false;
    }

    // The classes that a function names itself, not through its template arguments.
    struct Named : RecursiveASTVisitor<Named>
    {
      std::set<const CXXRecordDecl *> classes;

      auto add(QualType t) -> void
      {
        if (t.isNull())
          return;
        if (const auto *r = t.getNonReferenceType()->getAsCXXRecordDecl())
          classes.insert(pattern_of(r)->getCanonicalDecl());
        else if (const auto *s = t.getNonReferenceType()->getAs<TemplateSpecializationType>())
          if (const auto *c = dyn_cast_or_null<ClassTemplateDecl>(s->getTemplateName().getAsTemplateDecl()))
            classes.insert(c->getTemplatedDecl()->getCanonicalDecl());
      }

      auto VisitTypeLoc(TypeLoc l) -> bool
      {
        add(l.getType());
        return true;
      }

      auto VisitExpr(Expr *e) -> bool
      {
        if (isa<CXXConstructExpr>(e))
          add(e->getType());
        return true;
      }
    };

    struct Calls : RecursiveASTVisitor<Calls>
    {
      std::vector<const FunctionDecl *> functions;
      std::vector<const CXXConstructorDecl *> marked;

      auto shouldVisitImplicitCode() const -> bool
      {
        return true;
      }

      auto VisitCallExpr(CallExpr *e) -> bool
      {
        if (const FunctionDecl *f = e->getDirectCallee())
          functions.push_back(f);
        return true;
      }

      auto VisitCXXConstructExpr(CXXConstructExpr *e) -> bool
      {
        functions.push_back(e->getConstructor());
        if (caller_promise(e->getConstructor()) || !terminated_text(e->getConstructor()).empty())
          marked.push_back(e->getConstructor());
        return true;
      }
    };

    struct Body
    {
      std::vector<const FunctionDecl *> calls;
      std::vector<const CXXConstructorDecl *> hidden;
    };

    auto has_mark(const Decl *d, StringRef mark) -> bool
    {
      return d->hasAttrs() && llvm::any_of(d->specific_attrs<AnnotateAttr>(),
                                           [&](const AnnotateAttr *a) { return a->getAnnotation() == mark; });
    }

    // Whether any declaration of `f` has this mark on its parameter `i`.
    auto has_param_mark(const FunctionDecl *f, unsigned i, StringRef mark) -> bool
    {
      return llvm::any_of(pattern_of(f)->redecls(), [&](const FunctionDecl *d) {
        return i < d->getNumParams() && has_mark(d->getParamDecl(i), mark);
      });
    }

    auto wants_text(const FunctionDecl *f, unsigned i) -> bool
    {
      return has_param_mark(f, i, "au::null_terminated");
    }

    // Whether the compiler wrote this constructor.
    auto is_implied(const FunctionDecl *f) -> bool
    {
      return isa<CXXConstructorDecl>(f) && !f->isUserProvided();
    }

    auto read(Unit &unit, const FunctionDecl *def) -> Body
    {
      if (is_implied(def))
      {
        // Nobody wrote its calls, so nobody vouched for them, unless the member itself is trusted.
        Body out;
        if (unit.profile_of(def) == Profile::Trusted)
          return out;
        for (const CXXCtorInitializer *i : cast<CXXConstructorDecl>(def)->inits())
        {
          if (i->isAnyMemberInitializer() && trusted_reason(i->getAnyMember()))
            continue;
          Calls calls;
          calls.TraverseStmt(i->getInit());
          llvm::append_range(out.calls, calls.functions);
          llvm::append_range(out.hidden, calls.marked);
        }
        return out;
      }
      Calls calls;
      calls.TraverseDecl(const_cast<FunctionDecl *>(def));
      Body out;
      out.calls = std::move(calls.functions);
      if (calls.marked.empty())
        return out;
      if (unit.profile_of(def) != Profile::System)
      {
        const FunctionDecl *written = pattern_of(def);
        if (written == def)
          return out; // Its own code, which is checked or trusted.
        // The template may only be declared in its class, and be written outside of it.
        if (const FunctionDecl *with_body = nullptr; written->hasBody(with_body))
          written = with_body;
        Named named;
        named.TraverseDecl(const_cast<FunctionDecl *>(written));
        for (const auto *c = dyn_cast<CXXRecordDecl>(written->getDeclContext()); c;
             c = dyn_cast<CXXRecordDecl>(c->getDeclContext()))
          named.classes.insert(pattern_of(c)->getCanonicalDecl());
        // A constructor also builds the bases and fields of its class.
        if (isa<CXXConstructorDecl>(written))
        {
          const auto *c = cast<CXXRecordDecl>(written->getDeclContext());
          for (const CXXBaseSpecifier &b : c->bases())
            named.add(b.getType());
          for (const FieldDecl *f : c->fields())
            named.add(f->getType());
        }
        llvm::erase_if(calls.marked, [&](const CXXConstructorDecl *c) {
          return named.classes.count(pattern_of(c->getParent())->getCanonicalDecl()) != 0;
        });
      }
      out.hidden = std::move(calls.marked);
      return out;
    }

    // The same for a constructor that has no body, because it does nothing. That is what `X x{}` leaves of one that is
    // defaulted. But the promises of its bases and members count all the same.
    auto read_trivial(const CXXConstructorDecl *f) -> Body
    {
      Body out;
      const auto add = [&](QualType t) {
        const CXXRecordDecl *c = t->getBaseElementTypeUnsafe()->getAsCXXRecordDecl();
        if (!c || !c->hasDefinition())
          return;
        for (const CXXConstructorDecl *d : c->getDefinition()->ctors())
          if (!d->isDefaultConstructor() || d->isDeleted())
            continue;
          else if (caller_promise(d))
            out.hidden.push_back(d);
          else
            out.calls.push_back(d);
      };
      for (const CXXBaseSpecifier &b : f->getParent()->bases())
        add(b.getType());
      for (const FieldDecl *m : f->getParent()->fields())
        if (!trusted_reason(m))
          add(m->getType());
      return out;
    }

    // The marked constructors that run inside `f` without the author of `f` knowing.
    auto hidden_in(Unit &unit, const FunctionDecl *f) -> std::vector<const CXXConstructorDecl *>
    {
      std::vector<const CXXConstructorDecl *> out;
      static std::map<const FunctionDecl *, Body> known; // Cleared with each translation unit.
      static unsigned of = 0;
      if (std::exchange(of, unit_number()) != unit_number())
        known.clear();
      std::set<const FunctionDecl *> seen;
      std::vector<const FunctionDecl *> open = {f};
      while (!open.empty())
      {
        const FunctionDecl *g = open.back();
        open.pop_back();
        const FunctionDecl *def = nullptr;
        if (const auto *c = dyn_cast<CXXConstructorDecl>(g);
            c && !g->hasBody() && is_implied(c) && c->isDefaultConstructor() && !c->isDeleted())
        {
          if (!seen.insert(c->getCanonicalDecl()).second || unit.profile_of(c) == Profile::Trusted)
            continue;
          Body body = read_trivial(c);
          llvm::append_range(out, body.hidden);
          llvm::append_range(open, body.calls);
          continue;
        }
        // Only a template, or something in one, can meet a type that its author did not know. And nobody wrote the
        // constructors that the compiler makes.
        if (!g->hasBody(def) || !(def->isTemplateInstantiation() || is_implied(def)) || !seen.insert(def).second)
          continue;
        auto it = known.find(def);
        if (it == known.end())
          it = known.emplace(def, read(unit, def)).first;
        out.insert(out.end(), it->second.hidden.begin(), it->second.hidden.end());
        open.insert(open.end(), it->second.calls.begin(), it->second.calls.end());
      }
      return out;
    }

    // std::move(x) and std::forward<T>(x) are x.
    auto passes_on(const CallExpr *e) -> bool
    {
      const FunctionDecl *f = e->getDirectCallee();
      return f && f->isInStdNamespace() && e->getNumArgs() == 1 && f->getDeclName().isIdentifier() &&
             (f->getName() == "move" || f->getName() == "forward");
    }

    // Whether a function never changes one of its parameters: all it does with it is read its value.
    auto only_read(const ParmVarDecl *p) -> bool
    {
      struct Uses : RecursiveASTVisitor<Uses>
      {
        const ParmVarDecl *p;
        int uses = 0;
        int reads = 0;

        auto VisitDeclRefExpr(DeclRefExpr *e) -> bool
        {
          uses += e->getDecl() == p;
          return true;
        }

        auto is_it(const Expr *e) const -> bool
        {
          const auto *r = dyn_cast<DeclRefExpr>(e->IgnoreParens());
          return r && r->getDecl() == p;
        }

        auto VisitImplicitCastExpr(ImplicitCastExpr *e) -> bool
        {
          reads += e->getCastKind() == CK_LValueToRValue && is_it(e->getSubExpr());
          return true;
        }

        auto VisitCallExpr(CallExpr *e) -> bool
        {
          reads += passes_on(e) && is_it(e->getArg(0));
          return true;
        }
      };

      const auto *f = dyn_cast<FunctionDecl>(p->getDeclContext());
      const FunctionDecl *def = nullptr;
      if (!f || !f->isDefined(def))
        return false;
      Uses look;
      look.p = p;
      look.TraverseDecl(const_cast<FunctionDecl *>(def));
      return look.uses == look.reads;
    }

    // What a function does with a pointer that it gets.
    struct PointerUses : RecursiveASTVisitor<PointerUses>
    {
      Unit *unit;
      const ParmVarDecl *p;
      bool checked = false;   // Compared with null.
      SourceLocation read;    // As one object,
      SourceLocation many;    // as an array,
      SourceLocation given;   // or by code that knows more about it than its type says,
      SourceLocation kept;    // or it stays in a member, for later.
      bool everywhere = true; // The whole function is trusted, and not only parts of it.
      int trusted = 0;

      auto TraverseAttributedStmt(AttributedStmt *s) -> bool
      {
        const int is = reason_in(s->getAttrs(), unit->ctx.getSourceManager()).has_value();
        trusted += is;
        const bool go_on = RecursiveASTVisitor::TraverseAttributedStmt(s);
        trusted -= is;
        return go_on;
      }

      auto is_it(const Expr *e) const -> bool
      {
        const auto *l = dyn_cast<ParenListExpr>(e); // In a template, m(p) is not a conversion yet.
        e = l && l->getNumExprs() == 1 ? l->getExpr(0) : e;
        const auto *r = dyn_cast<DeclRefExpr>(e->IgnoreParenCasts());
        return r && r->getDecl() == p;
      }

      // The borrow checker looks at the rest.
      auto first(SourceLocation &place, const Expr *e) const -> void
      {
        if (place.isInvalid() && (everywhere || trusted > 0))
          place = e->getExprLoc();
      }

      auto TraverseConstructorInitializer(CXXCtorInitializer *i) -> bool
      {
        if (i->isAnyMemberInitializer() && is_it(i->getInit()))
          keep(i->getAnyMember(), i->getInit());
        return RecursiveASTVisitor::TraverseConstructorInitializer(i);
      }

      // A const pointer that is lent for a while is what lifetimes are for. Only trusted code can use the others.
      auto keep(const FieldDecl *f, const Expr *e) -> void
      {
        if (f && f->getType()->isPointerType() &&
            (trusted_reason(f) || !f->getType()->getPointeeType().isConstQualified()))
          first(kept, e);
      }

      // AU_REQUIRES and AU_ASSERT do nothing in an ordinary build.
      auto TraverseCallExpr(CallExpr *e) -> bool
      {
        const FunctionDecl *f = e->getDirectCallee();
        return (f && is_macro_helper(f)) || RecursiveASTVisitor::TraverseCallExpr(e);
      }

      auto VisitCastExpr(CastExpr *e) -> bool
      {
        checked = checked || (e->getCastKind() == CK_PointerToBoolean && is_it(e->getSubExpr()));
        return true;
      }

      auto VisitUnaryOperator(UnaryOperator *e) -> bool
      {
        if (is_it(e->getSubExpr()))
        {
          if (e->getOpcode() == UO_Deref)
            first(read, e);
          else if (e->isIncrementDecrementOp())
            first(many, e);
        }
        return true;
      }

      auto VisitMemberExpr(MemberExpr *e) -> bool
      {
        if (e->isArrow() && is_it(e->getBase()))
          first(read, e);
        return true;
      }

      auto VisitArraySubscriptExpr(ArraySubscriptExpr *e) -> bool
      {
        if (is_it(e->getBase()))
          first(many, e);
        return true;
      }

      auto VisitBinaryOperator(BinaryOperator *e) -> bool
      {
        const bool left = is_it(e->getLHS());
        const bool right = is_it(e->getRHS());
        if (!left && !right)
          return true;
        const Expr *other = left ? e->getRHS() : e->getLHS();
        if (const auto *m = dyn_cast<MemberExpr>(e->getLHS()->IgnoreParens()); m && right && e->isAssignmentOp())
          keep(dyn_cast<FieldDecl>(m->getMemberDecl()), e);
        if (e->isEqualityOp())
          checked = checked || other->isNullPointerConstant(unit->ctx, Expr::NPC_ValueDependentIsNotNull);
        else if (e->isAdditiveOp() || e->isRelationalOp() || (left && e->isCompoundAssignmentOp()))
          first(many, e);
        return true;
      }

      auto VisitCallExpr(CallExpr *e) -> bool
      {
        const FunctionDecl *f = e->getDirectCallee();
        // The project's own functions get a warning of their own, unless they say what they need.
        if (!f || (unit->profile_of(f) != Profile::System && !caller_promise(f)) || passes_on(e))
          return true;
        for (const Expr *a : e->arguments())
          if (is_it(a) && a->getType()->isPointerType())
            first(given, a);
        return true;
      }
    };
  } // namespace

  namespace
  {
    // Where a function steps through raw memory with a number, which only trusted code can do.
    struct IndexUses : RecursiveASTVisitor<IndexUses>
    {
      std::map<const ParmVarDecl *, SourceLocation> steps;
      std::map<const FieldDecl *, SourceLocation> fields; // Of the object itself, pointers and numbers.
      std::set<const ParmVarDecl *> compared;
      const SourceManager *sm;
      bool everywhere = true; // The whole function is trusted, and not only parts of it.
      int trusted = 0;

      auto TraverseAttributedStmt(AttributedStmt *s) -> bool
      {
        const int is = reason_in(s->getAttrs(), *sm).has_value();
        trusted += is;
        const bool go_on = RecursiveASTVisitor::TraverseAttributedStmt(s);
        trusted -= is;
        return go_on;
      }

      static auto is_raw(const Expr *e) -> bool
      {
        return e->IgnoreParenImpCasts()->getType()->isPointerType();
      }

      auto own_field(const Expr *e) -> void
      {
        const auto *m = dyn_cast<MemberExpr>(e->IgnoreParenCasts());
        const auto *f = m ? dyn_cast<FieldDecl>(m->getMemberDecl()) : nullptr;
        if (f && (everywhere || trusted > 0) && isa<CXXThisExpr>(m->getBase()->IgnoreParenImpCasts()))
          fields.try_emplace(f, e->getExprLoc());
      }

      auto step(const Expr *e) -> void
      {
        own_field(e);
        e = e->IgnoreParenCasts();
        if (const auto *b = dyn_cast<BinaryOperator>(e); b && (b->isAdditiveOp() || b->isMultiplicativeOp()))
        {
          step(b->getLHS());
          step(b->getRHS());
        }
        else if (const auto *r = dyn_cast<DeclRefExpr>(e))
          if (const auto *p = dyn_cast<ParmVarDecl>(r->getDecl());
              p && p->getType()->isIntegerType() && (everywhere || trusted > 0))
            steps.try_emplace(p, e->getExprLoc());
      }

      auto look_at(const Expr *e) -> void
      {
        struct Names : RecursiveASTVisitor<Names>
        {
          std::set<const ParmVarDecl *> *out;

          auto VisitDeclRefExpr(DeclRefExpr *r) -> bool
          {
            if (const auto *p = dyn_cast<ParmVarDecl>(r->getDecl()))
              out->insert(p);
            return true;
          }
        };

        Names names;
        names.out = &compared;
        names.TraverseStmt(const_cast<Expr *>(e));
      }

      auto TraverseCallExpr(CallExpr *e) -> bool
      {
        const FunctionDecl *f = e->getDirectCallee();
        return (f && is_macro_helper(f)) || RecursiveASTVisitor::TraverseCallExpr(e);
      }

      auto VisitArraySubscriptExpr(ArraySubscriptExpr *e) -> bool
      {
        if (is_raw(e->getBase()))
        {
          own_field(e->getBase());
          step(e->getIdx());
        }
        return true;
      }

      auto VisitUnaryOperator(UnaryOperator *e) -> bool
      {
        if (e->getOpcode() == UO_Deref && is_raw(e->getSubExpr()))
          own_field(e->getSubExpr());
        return true;
      }

      auto VisitBinaryOperator(BinaryOperator *e) -> bool
      {
        if (e->isComparisonOp() || e->getOpcode() == BO_Rem)
          look_at(e);
        else if (e->isAdditiveOp() && is_raw(e->getLHS()) != is_raw(e->getRHS()))
        {
          step(e->getLHS());
          step(e->getRHS());
        }
        return true;
      }

      // Whatever another function does with the number may be the check.
      auto VisitCallExpr(CallExpr *e) -> bool
      {
        for (const Expr *a : e->arguments())
          look_at(a);
        return true;
      }
    };

    auto check_steps(Unit &unit, const FunctionDecl *def, const FunctionDecl *written) -> void
    {
      IndexUses uses;
      uses.sm = &unit.ctx.getSourceManager();
      uses.everywhere = trusted_reason(def) || unit.profile_of(def) == Profile::Trusted;
      uses.TraverseDecl(const_cast<FunctionDecl *>(def));
      const auto line = [&](SourceLocation at) { return " in line " + std::to_string(unit.note(at, "").line); };
      for (const auto &[p, at] : uses.steps)
        if (p->getDeclContext() == def && !uses.compared.count(p) &&
            p->getFunctionScopeIndex() < written->getNumParams())
          unit.warning(p->getLocation(), "missing-mark",
                       "'" + p->getNameAsString() + "' leads to a place in raw memory" + line(at) +
                           " and is never compared with anything, but Strict code can pass any number. Check it first, "
                           "or write AU_NEEDS_TRUSTED");
      for (const auto &[f, at] : uses.fields)
        if (f->getAccess() == AS_public && !f->getType().isConstQualified() && !f->getParent()->isLambda() &&
            f->getParent()->getAccess() != AS_private)
          unit.warning(f->getLocation(), "missing-mark",
                       "trusted code relies on '" + f->getNameAsString() + "'" + line(at) +
                           ", but Strict code can change it, because it is public. Make it private");
    }
  } // namespace

  auto check_marks(Unit &unit, const FunctionDecl *f) -> void
  {
    const FunctionDecl *def = nullptr;
    if (!f->hasBody(def) || caller_promise(f))
      return;
    const Profile profile = unit.profile_of(def);
    if (unit.origin_of(def->getLocation()) != Origin::Project ||
        (!trusted_reason(def) && profile != Profile::Trusted && profile != Profile::Strict) || def->isMain())
      return;
    const FunctionDecl *written = pattern_of(def);
    check_steps(unit, def, written);
    for (unsigned i = 0; i < def->getNumParams(); ++i)
    {
      const ParmVarDecl *p = def->getParamDecl(i);
      const auto w = written_index(written, def, i);
      // If T is a pointer, the author of f(T x) did not know it.
      if (!w || !p->getType()->isPointerType() || p->getType()->isFunctionPointerType() ||
          !written->getParamDecl(*w)->getType()->isPointerType() || wants_text(written, *w))
        continue;
      PointerUses uses;
      uses.unit = &unit;
      uses.p = p;
      uses.everywhere = trusted_reason(def) || profile == Profile::Trusted;
      uses.TraverseDecl(const_cast<FunctionDecl *>(def));
      const std::string name = "'" + p->getNameAsString() + "'";
      const auto line = [&](SourceLocation at) { return " in line " + std::to_string(unit.note(at, "").line); };
      const std::string anything =
          std::string(", but Strict code can pass null, or the address of a single ") +
          (is_char_pointer(p->getType()) ? "character. Write AU_NULL_TERMINATED or AU_NEEDS_TRUSTED"
                                         : "object. Take a std::span, or write AU_NEEDS_TRUSTED");
      std::string text;
      if (uses.many.isValid())
        text = name + " is used as an array" + line(uses.many) + anything;
      else if (uses.given.isValid())
        text = name + " is passed on" + line(uses.given) + " to a function that may need more" + anything;
      else if (uses.kept.isValid())
        text = name + " is kept" + line(uses.kept) + " for trusted code to use later" + anything;
      else if (uses.read.isValid() && !uses.checked)
        text = name + " is read" + line(uses.read) +
               " and never compared with null, but Strict code can pass null. Take a reference, or check it first";
      if (!text.empty())
        unit.warning(p->getLocation(), "missing-mark", text);
    }
  }

  auto is_called_later(const FunctionDecl *f, unsigned i) -> bool
  {
    const FunctionDecl *written = pattern_of(f);
    if (const auto w = written_index(written, f, i))
      return has_param_mark(written, *w, "au::called_later");
    for (unsigned k = 0; k < written->getNumParams(); ++k)
      if (written->getParamDecl(k)->isParameterPack() && has_param_mark(written, k, "au::called_later"))
        return true;
    return false;
  }

  auto terminated_text(const FunctionDecl *f) -> std::string
  {
    std::string out;
    const FunctionDecl *written = pattern_of(f);
    for (unsigned i = 0; i < f->getNumParams(); ++i)
      if (const auto w = written_index(written, f, i); w && wants_text(written, *w))
        out += "text " + std::to_string(i) + ";";
    for (unsigned i = 0; i < f->getNumParams(); ++i)
      if (is_called_later(f, i))
        out += "later " + std::to_string(i) + ";";
    return returns_terminated(f) ? out + "text result;" : out;
  }

  auto check_override(Unit &unit, const CXXMethodDecl *f) -> void
  {
    for (const CXXMethodDecl *base : f->overridden_methods())
    {
      std::string text;
      if (caller_promise(f) && !caller_promise(base))
        text = "only trusted code may call this, but Strict code can call it through the function that it overrides. "
               "That one needs an AU_NEEDS_TRUSTED too";
      else if (returns_terminated(base) && !returns_terminated(f))
        text = "the function that this overrides promises an AU_NULL_TERMINATED result, so this must, too";
      for (unsigned i = 0; text.empty() && i < f->getNumParams(); ++i)
        for (const StringRef mark : {"au::null_terminated", "au::needs_send", "au::needs_sync", "au::called_later"})
          if (has_param_mark(f, i, mark) && !has_param_mark(base, i, mark))
            text = "this needs more from '" + f->getParamDecl(i)->getNameAsString() +
                   "' than the function that it overrides, which is all that callers see. Write the same mark there";
      if (!text.empty())
        unit.error(f->getLocation(), "annotation-mismatch", text,
                   {unit.note(base->getLocation(), "it overrides this one")});
    }
  }

  auto returns_terminated(const FunctionDecl *f) -> bool
  {
    return llvm::any_of(pattern_of(f)->redecls(),
                        [](const FunctionDecl *d) { return has_mark(d, "au::null_terminated"); }) &&
           is_char_pointer(f->getReturnType());
  }

  // Whether `e` is what a range-based for gets from a list or a constant array of literals, as in
  // `for (const std::string_view word : {"yes", "no"})`. So `e` is `*__begin`.
  static auto is_from_literals(const Expr *e) -> bool
  {
    const auto hidden = [](const Expr *x) -> const VarDecl * {
      const auto *r = dyn_cast<DeclRefExpr>(x->IgnoreParenImpCasts());
      const auto *v = r ? dyn_cast<VarDecl>(r->getDecl()) : nullptr;
      return v && v->isImplicit() && v->hasInit() ? v : nullptr;
    };
    const auto *star = dyn_cast<UnaryOperator>(e);
    const VarDecl *begin = star && star->getOpcode() == UO_Deref ? hidden(star->getSubExpr()) : nullptr;
    if (!begin)
      return false;
    const Expr *from = begin->getInit()->IgnoreParenImpCasts();
    if (const auto *c = dyn_cast<CXXMemberCallExpr>(from))
      from = c->getImplicitObjectArgument();
    const VarDecl *range = hidden(from);
    if (!range)
      return false;
    const Expr *all = range->getInit()->IgnoreImplicit()->IgnoreParenImpCasts();
    if (const auto *r = dyn_cast<DeclRefExpr>(all))
    {
      const auto *v = dyn_cast<VarDecl>(r->getDecl());
      const ASTContext &ctx = r->getDecl()->getASTContext();
      if (!v || !v->getType()->isArrayType() || !ctx.getBaseElementType(v->getType()).isConstQualified() ||
          !v->hasInit())
        return false;
      all = v->getInit()->IgnoreImplicit();
    }
    else if (const auto *l = dyn_cast<CXXStdInitializerListExpr>(all))
      all = l->getSubExpr()->IgnoreImplicit();
    const auto *list = dyn_cast<InitListExpr>(all);
    return list && !list->hasArrayFiller() && list->getNumInits() != 0 &&
           llvm::all_of(list->inits(), [](const Expr *x) { return isa<StringLiteral>(x->IgnoreParenImpCasts()); });
  }

  auto is_terminated(const Expr *e) -> bool
  {
    if (const auto *d = dyn_cast<CXXDefaultArgExpr>(e))
      e = d->getExpr();
    e = e->IgnoreParenImpCasts();
    if (isa<StringLiteral, PredefinedExpr>(e) || is_from_literals(e))
      return true;
    if (const auto *c = dyn_cast<ConditionalOperator>(e))
      return is_terminated(c->getTrueExpr()) && is_terminated(c->getFalseExpr());
    if (const auto *c = dyn_cast<CallExpr>(e))
    {
      const FunctionDecl *f = c->getDirectCallee();
      if (!f)
        return false;
      if (passes_on(c))
        return is_terminated(c->getArg(0));
      if (returns_terminated(f))
        return true;
      const std::string name = f->getNameAsString();
      const auto *m = dyn_cast<CXXMethodDecl>(f);
      return m && in_library(m) && (name == "c_str" || name == "file_name" || name == "function_name");
    }
    const auto *r = dyn_cast<DeclRefExpr>(e);
    const auto *v = r ? dyn_cast<VarDecl>(r->getDecl()) : nullptr;
    if (!v)
      return false;
    // Only what cannot change after it was looked at.
    const QualType t = v->getType().getNonReferenceType();
    if (!t.isConstQualified() && !(isa<ParmVarDecl>(v) && only_read(cast<ParmVarDecl>(v))) &&
        !(t->isArrayType() && t->getPointeeOrArrayElementType()->isAnyCharacterType() &&
          v->getASTContext().getBaseElementType(t).isConstQualified()))
      return false;
    if (const auto *p = dyn_cast<ParmVarDecl>(v))
    {
      const auto *f = dyn_cast<FunctionDecl>(p->getDeclContext());
      if (!f)
        return false;
      const auto w = written_index(pattern_of(f), f, p->getFunctionScopeIndex());
      return w && wants_text(pattern_of(f), *w);
    }
    return v->getAnyInitializer() && is_terminated(v->getAnyInitializer());
  }

  auto caller_promise(const FunctionDecl *f) -> std::optional<std::string>
  {
    const auto promise_at = [](const Decl *d) -> std::optional<std::string> {
      if (d->hasAttrs())
        for (const auto *a : d->specific_attrs<AnnotateAttr>())
          if (a->getAnnotation() == "au::needs_trusted")
          {
            const Expr *e = a->args_size() ? *a->args_begin() : nullptr;
            if (const auto *c = dyn_cast_or_null<ConstantExpr>(e))
              e = c->getSubExpr();
            const auto *s = e ? dyn_cast<StringLiteral>(e->IgnoreParenImpCasts()) : nullptr;
            return s ? s->getString().str() : std::string();
          }
      return std::nullopt;
    };
    for (const FunctionDecl *d : {f, pattern_of(f)})
      for (const FunctionDecl *r : d->redecls())
      {
        if (auto promise = promise_at(r))
          return promise;
        // It may also stand at the parameter that it is about.
        for (const ParmVarDecl *p : r->parameters())
          if (auto promise = promise_at(p))
            return promise;
      }
    return std::nullopt;
  }

  auto check_caller(Unit &unit, const FunctionDecl *f, ArrayRef<const Expr *> args, SourceLocation loc) -> bool
  {
    if (const auto promise = caller_promise(f))
    {
      unit.error(loc, "needs-trusted",
                 "only trusted code may use '" + f->getQualifiedNameAsString() +
                     "', because nothing checks what it needs: " + *promise,
                 {unit.note(f->getLocation(), "it is declared here")});
      return false;
    }
    check_marks(unit, f);
    const auto unknown_text = [&](const Expr *a) {
      unit.error(a->getExprLoc(), "raw-pointer",
                 "'" + f->getQualifiedNameAsString() +
                     "' would read through this pointer, which may be null or not null-terminated",
                 {unit.note(f->getLocation(), "it is declared here")});
      return false;
    };
    const FunctionDecl *written = pattern_of(f);
    for (unsigned i = 0; i < args.size() && i < f->getNumParams(); ++i)
      if (const auto w = written_index(written, f, i);
          w && wants_text(written, *w) && is_char_pointer(f->getParamDecl(i)->getType()) && !is_terminated(args[i]))
        return unknown_text(args[i]);
    for (const CXXConstructorDecl *c : hidden_in(unit, f))
    {
      if (!caller_promise(c))
      {
        // Which argument goes there is not known, so every one that could must be right.
        for (const Expr *a : args)
          if (is_char_pointer(a->getType()) && !is_terminated(a))
            return unknown_text(a);
        continue;
      }
      unit.error(loc, "needs-trusted",
                 "'" + f->getQualifiedNameAsString() + "' passes this on to a constructor of '" +
                     c->getParent()->getNameAsString() +
                     "' that only trusted code may use, because nothing checks what it needs: " + *caller_promise(c),
                 {unit.note(c->getLocation(), "it is declared here")});
      return false;
    }
    return true;
  }

  auto check_promise(Unit &unit, const FunctionDecl *f) -> void
  {
    const auto promise = caller_promise(f);
    if (!promise)
      return;
    if (promise->empty())
      unit.error(f->getLocation(), "trusted-reason",
                 "AU_NEEDS_TRUSTED must say what the caller promises: AU_NEEDS_TRUSTED(\"i is below size()\")");
    if (isa<CXXDestructorDecl>(f))
      unit.error(f->getLocation(), "spec", "a destructor runs by itself, so it cannot need a promise from its caller");
  }
} // namespace av
