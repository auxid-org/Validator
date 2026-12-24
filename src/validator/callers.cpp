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

    // Whether any declaration of `f` says that its parameter `i` is AU_NULL_TERMINATED.
    auto wants_text(const FunctionDecl *f, unsigned i) -> bool
    {
      return llvm::any_of(f->redecls(), [&](const FunctionDecl *d) {
        return i < d->getNumParams() && has_mark(d->getParamDecl(i), "au::null_terminated");
      });
    }

    auto read(Unit &unit, const FunctionDecl *def) -> Body
    {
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
        Named named;
        named.TraverseDecl(const_cast<FunctionDecl *>(written));
        for (const auto *c = dyn_cast<CXXRecordDecl>(written->getDeclContext()); c;
             c = dyn_cast<CXXRecordDecl>(c->getDeclContext()))
          named.classes.insert(pattern_of(c)->getCanonicalDecl());
        llvm::erase_if(calls.marked, [&](const CXXConstructorDecl *c) {
          return named.classes.count(pattern_of(c->getParent())->getCanonicalDecl()) != 0;
        });
      }
      out.hidden = std::move(calls.marked);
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
        // Only a template, or something in one, can meet a type that its author did not know.
        if (!g->hasBody(def) || !def->isTemplateInstantiation() || !seen.insert(def).second)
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
      bool checked = false; // Compared with null.
      SourceLocation read;  // As one object,
      SourceLocation many;  // as an array,
      SourceLocation given; // or by code that knows more about it than its type says.

      auto is_it(const Expr *e) const -> bool
      {
        const auto *r = dyn_cast<DeclRefExpr>(e->IgnoreParenCasts());
        return r && r->getDecl() == p;
      }

      static auto first(SourceLocation &place, const Expr *e) -> void
      {
        if (place.isInvalid())
          place = e->getExprLoc();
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

  auto check_marks(Unit &unit, const FunctionDecl *f) -> void
  {
    const FunctionDecl *def = nullptr;
    if (!f->hasBody(def) || caller_promise(f))
      return;
    const Profile profile = unit.profile_of(def);
    if (unit.origin_of(def->getLocation()) != Origin::Project ||
        (!trusted_reason(def) && profile != Profile::Trusted) || def->isMain())
      return;
    const FunctionDecl *written = pattern_of(def);
    for (unsigned i = 0; i < def->getNumParams(); ++i)
    {
      const ParmVarDecl *p = def->getParamDecl(i);
      const auto w = written_index(written, def, i);
      // Strict code cannot pass a pointer to something that can be changed. And if T is a pointer, the author of
      // f(T x) did not know it.
      if (!w || !p->getType()->isPointerType() || !p->getType()->getPointeeType().isConstQualified() ||
          p->getType()->isFunctionPointerType() || !written->getParamDecl(*w)->getType()->isPointerType() ||
          wants_text(written, *w))
        continue;
      PointerUses uses;
      uses.unit = &unit;
      uses.p = p;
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
      else if (uses.read.isValid() && !uses.checked)
        text = name + " is read" + line(uses.read) +
               " and never compared with null, but Strict code can pass null. Take a reference, or check it first";
      if (!text.empty())
        unit.warning(p->getLocation(), "missing-mark", text);
    }
  }

  auto terminated_text(const FunctionDecl *f) -> std::string
  {
    std::string out;
    const FunctionDecl *written = pattern_of(f);
    for (unsigned i = 0; i < f->getNumParams(); ++i)
      if (const auto w = written_index(written, f, i); w && wants_text(written, *w))
        out += "text " + std::to_string(i) + ";";
    return returns_terminated(f) ? out + "text result;" : out;
  }

  auto returns_terminated(const FunctionDecl *f) -> bool
  {
    return llvm::any_of(pattern_of(f)->redecls(),
                        [](const FunctionDecl *d) { return has_mark(d, "au::null_terminated"); }) &&
           is_char_pointer(f->getReturnType());
  }

  auto is_terminated(const Expr *e) -> bool
  {
    if (const auto *d = dyn_cast<CXXDefaultArgExpr>(e))
      e = d->getExpr();
    e = e->IgnoreParenImpCasts();
    if (isa<StringLiteral, PredefinedExpr>(e))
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
