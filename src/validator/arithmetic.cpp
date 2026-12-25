// auxid-validator: arithmetic that C++ leaves undefined, and whether the program stops at it instead.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#include "common.hpp"

#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Basic/DiagnosticFrontend.h>
#include <clang/Basic/Builtins.h>
#include <clang/Basic/NoSanitizeList.h>
#include <clang/Basic/TargetInfo.h>

using namespace clang;

namespace av
{
  namespace
  {
    enum Needs : unsigned
    {
      Overflow = 1,
      Divide = 2,
      DivideOverflow = 4, // The smallest number divided by -1. Wrapping does not define this.
      Shift = 8,
      Convert = 16,
      Finite = 32, // Flags like -ffast-math make an infinity or a NaN undefined.
      Bounds = 64, // An index into an array.
    };

    auto constant(const Expr *e, const ASTContext &ctx) -> std::optional<llvm::APSInt>
    {
      Expr::EvalResult r;
      if (e->isValueDependent() || !e->getType()->isIntegralOrEnumerationType() || !e->EvaluateAsInt(r, ctx) ||
          r.HasUndefinedBehavior)
        return std::nullopt;
      return r.Val.getInt();
    }

    auto is_signed(QualType t) -> bool
    {
      return t->isSignedIntegerOrEnumerationType();
    }

    // What can go wrong in `e` itself, not in the parts it is made of.
    auto needs_of(const Expr *e, const ASTContext &ctx) -> unsigned
    {
      if (e->isTypeDependent() || e->isValueDependent())
        return 0;
      const auto fixed = [&] {
        Expr::EvalResult r;
        return e->EvaluateAsRValue(r, ctx) && !r.HasSideEffects && !r.HasUndefinedBehavior;
      };
      unsigned needs = 0;
      if (const auto *c = dyn_cast<CastExpr>(e))
        needs = c->getCastKind() == CK_FloatingToIntegral ? Convert : 0;
      else if (const auto *u = dyn_cast<UnaryOperator>(e))
      {
        const QualType t = u->getSubExpr()->getType();
        // Smaller numbers are counted up as an int, which has room for them.
        const bool small =
            u->isIncrementDecrementOp() && t->isIntegerType() && ctx.getIntWidth(t) < ctx.getIntWidth(ctx.IntTy);
        if ((u->getOpcode() == UO_Minus || u->isIncrementDecrementOp()) && is_signed(t) && !small)
          needs = Overflow;
        else if (t->isRealFloatingType() && (u->getOpcode() == UO_Minus || u->isIncrementDecrementOp()))
          needs = Finite;
      }
      else if (const auto *b = dyn_cast<BinaryOperator>(e))
      {
        const auto *assign = dyn_cast<CompoundAssignOperator>(b);
        const QualType t = assign ? assign->getComputationResultType() : b->getType();
        const auto op = assign ? BinaryOperator::getOpForCompoundAssignment(b->getOpcode()) : b->getOpcode();
        if (op == BO_Add || op == BO_Sub || op == BO_Mul)
          needs = is_signed(t) ? Overflow : 0;
        else if ((op == BO_Div || op == BO_Rem) && t->isIntegerType())
        {
          const auto by = constant(b->getRHS(), ctx);
          if (!by || by->isZero())
            needs |= Divide;
          if (is_signed(t) && (!by || (by->isSigned() && by->isAllOnes())))
            needs |= DivideOverflow;
        }
        else if (op == BO_Shl || op == BO_Shr)
        {
          const QualType left = assign ? assign->getComputationLHSType() : b->getLHS()->getType();
          const auto by = constant(b->getRHS(), ctx);
          if (!by || by->isNegative() || by->uge(ctx.getIntWidth(left)))
            needs = Shift;
        }
        if (t->isRealFloatingType() || b->getLHS()->getType()->isRealFloatingType())
          needs |= Finite;
        // `n *= 0.5` turns the result back into an integer, and has no cast that says so.
        if (assign && t->isRealFloatingType() && b->getType()->isIntegerType())
          needs |= Convert;
      }
      else if (const auto *call = dyn_cast<CallExpr>(e))
        switch (call->getBuiltinCallee())
        {
        case Builtin::BIabs:
        case Builtin::BIlabs:
        case Builtin::BIllabs:
        case Builtin::BI__builtin_abs:
        case Builtin::BI__builtin_labs:
        case Builtin::BI__builtin_llabs:
          needs = Overflow;
        }
      return needs == 0 || fixed() ? 0 : needs;
    }

    // Whether the program leaves this check out of the code that runs most.
    auto skips_hot(const CodeGenOptions &codegen, SanitizerMask kind) -> bool
    {
      for (unsigned i = 0; i < SanitizerKind::SO_Count; ++i)
        if (SanitizerMask::bitPosToMask(i) == kind && codegen.SanitizeSkipHotCutoffs[i])
          return true;
      return false;
    }

    // Which flags the program is missing at `loc`.
    auto missing(const Unit &unit, unsigned needs, SourceLocation loc) -> std::set<std::string>
    {
      const LangOptions &lang = unit.ctx.getLangOpts();
      const auto &sm = unit.ctx.getSourceManager();
      const auto &skip = unit.ctx.getNoSanitizeList();
      loc = sm.getExpansionLoc(loc);
      const auto stops = [&](SanitizerMask kind) {
        return lang.Sanitize.has(kind) &&
               (unit.codegen.SanitizeTrap.has(kind) || !unit.codegen.SanitizeRecover.has(kind)) &&
               !skips_hot(unit.codegen, kind) && !skip.containsLocation(kind, loc) &&
               !skip.containsFile(kind, sm.getFilename(loc));
      };
      std::set<std::string> flags;
      const bool overflow = stops(SanitizerKind::SignedIntegerOverflow);
      if ((needs & DivideOverflow) && !overflow)
        flags.insert("signed-integer-overflow");
      if ((needs & Overflow) && !overflow && lang.getSignedOverflowBehavior() != LangOptions::SOB_Defined)
        flags.insert("signed-integer-overflow");
      if ((needs & Divide) && !stops(SanitizerKind::IntegerDivideByZero))
        flags.insert("integer-divide-by-zero");
      if ((needs & Shift) && !stops(SanitizerKind::ShiftExponent))
        flags.insert("shift-exponent");
      if ((needs & Convert) && !stops(SanitizerKind::FloatCastOverflow))
        flags.insert("float-cast-overflow");
      if ((needs & Bounds) && !stops(SanitizerKind::ArrayBounds))
        flags.insert("array-bounds");
      if ((needs & Finite) && (lang.NoHonorNaNs || lang.NoHonorInfs))
        flags.insert("finite");
      return flags;
    }

    // What one library function does, and which others it calls.
    struct Body
    {
      unsigned needs = 0;
      std::vector<const FunctionDecl *> calls;
    };

    struct BodyReader : RecursiveASTVisitor<BodyReader>
    {
      const ASTContext *ctx;
      Body *body;

      auto VisitExpr(Expr *e) -> bool
      {
        body->needs |= needs_of(e, *ctx);
        if (const auto *c = dyn_cast<CallExpr>(e))
          add(c->getDirectCallee());
        else if (const auto *k = dyn_cast<CXXConstructExpr>(e))
          add(k->getConstructor());
        return true;
      }

      auto add(const FunctionDecl *f) -> void
      {
        if (f && ctx->getSourceManager().isInSystemHeader(f->getLocation()))
          body->calls.push_back(f);
      }
    };
  } // namespace

  auto Unit::arithmetic_checks(SourceLocation loc) const -> std::set<std::string>
  {
    std::set<std::string> checks = {"signed-integer-overflow", "integer-divide-by-zero", "shift-exponent",
                                    "float-cast-overflow",     "array-bounds",           "finite"};
    for (const auto &m : missing(*this, Overflow | Divide | DivideOverflow | Shift | Convert | Finite | Bounds, loc))
      checks.erase(m);
    if (checks.erase("finite"))
      checks.insert("no -ffast-math");
    if (codegen.getFiniteLoops() == CodeGenOptions::FiniteLoopsKind::Never)
      checks.insert("no-finite-loops");
    if (codegen.StackClashProtector)
      checks.insert("stack-clash-protection");
    if (frame_limit() != 0 && limits_frames(loc))
      checks.insert("a limit for the size of a frame");
    return checks;
  }

  auto Unit::need(unsigned needs, SourceLocation loc) -> void
  {
    for (const auto &flag : missing(*this, needs, loc))
    {
      found.insert("unchecked-arithmetic: the program is built without a check for " + flag);
      undefined.insert(flag);
      if (undefined_at.isInvalid() || ctx.getSourceManager().isBeforeInTranslationUnit(loc, undefined_at))
        undefined_at = loc;
    }
  }

  auto Unit::need_array_bounds(SourceLocation loc) -> void
  {
    need(Bounds, loc);
  }

  auto Unit::need_arithmetic(const Expr *e) -> void
  {
    if (const unsigned needs = needs_of(e, ctx))
      need(needs, e->getExprLoc());
  }

  auto Unit::need_endless_loops(const FunctionDecl *f) -> void
  {
    if (codegen.getFiniteLoops() == CodeGenOptions::FiniteLoopsKind::Never)
      return;

    // Any loop may run forever, and so may a call, if what it calls could lead back to `f`.
    struct Finder : RecursiveASTVisitor<Finder>
    {
      Unit *unit;
      const FunctionDecl *f;
      SourceLocation at;

      auto shouldVisitTemplateInstantiations() const -> bool
      {
        return true;
      }

      // An example calls the function that it is in, but not while the program runs.
      auto TraverseCallExpr(CallExpr *e) -> bool
      {
        return spec_kind(e) == Spec::Example || RecursiveASTVisitor::TraverseCallExpr(e);
      }

      auto stop_at(SourceLocation loc) -> bool
      {
        at = loc;
        return false;
      }

      auto VisitStmt(Stmt *s) -> bool
      {
        return !isa<WhileStmt, DoStmt, ForStmt>(s) || stop_at(s->getBeginLoc());
      }

      auto VisitCallExpr(CallExpr *e) -> bool
      {
        const FunctionDecl *g = e->getDirectCallee();
        if (!g || is_macro_helper(g) || unit->profile_of(g) == Profile::System)
          return true;
        const FunctionDecl *def = nullptr;
        const auto &sm = unit->ctx.getSourceManager();
        const bool earlier = g->hasBody(def) && !def->isTemplateInstantiation() && !isa<CXXMethodDecl>(def) &&
                             sm.isBeforeInTranslationUnit(def->getLocation(), f->getLocation());
        return earlier || stop_at(e->getExprLoc());
      }
    };

    Finder finder;
    finder.unit = this;
    finder.f = f;
    finder.TraverseDecl(const_cast<FunctionDecl *>(f));
    if (finder.at.isInvalid())
      return;
    found.insert("finite-loops: the program is built without -fno-finite-loops");
    if (endless_at.isInvalid() || ctx.getSourceManager().isBeforeInTranslationUnit(finder.at, endless_at))
      endless_at = finder.at;
  }

  // The largest frame that cannot skip the guard page, where Clang has no better protection. Otherwise 0.
  auto Unit::frame_limit() const -> unsigned
  {
    const llvm::Triple &t = ctx.getTargetInfo().getTriple();
    if (!t.isOSDarwin())
      return 0;
    return t.isAArch64() ? 16384 : 4096;
  }

  auto Unit::limits_frames(SourceLocation loc) const -> bool
  {
    // A compiled module brings the warnings that it was compiled with, which are off. Its source is checked by itself.
    const SourceManager &sm = ctx.getSourceManager();
    if (sm.isLoadedSourceLocation(loc))
      loc = sm.getLocForStartOfFile(sm.getMainFileID());
    return codegen.WarnStackSize <= frame_limit() &&
           ctx.getDiagnostics().getDiagnosticLevel(diag::warn_fe_frame_larger_than, loc) >= DiagnosticsEngine::Error;
  }

  auto Unit::need_stack_probes(const FunctionDecl *f) -> void
  {
    // Clang only knows this flag for these. Elsewhere it ignores it.
    const llvm::Triple &t = ctx.getTargetInfo().getTriple();
    const bool probes = t.isOSLinux() && (t.isX86() || t.isAArch64() || t.isRISCV());
    if (probes ? codegen.StackClashProtector : (frame_limit() == 0 || limits_frames(f->getLocation())))
      return;
    // What a function calls may become a part of it, so its own variables do not say how large its frame gets.
    found.insert(probes ? "stack-probes: the program is built without -fstack-clash-protection"
                        : "stack-probes: the program is built without a limit for the size of a frame");
    if (unprobed_at.isInvalid() || ctx.getSourceManager().isBeforeInTranslationUnit(f->getLocation(), unprobed_at))
      unprobed_at = f->getLocation();
  }

  auto Unit::need_library_arithmetic(const FunctionDecl *f, SourceLocation loc) -> void
  {
    static std::map<const FunctionDecl *, Body> known; // Cleared with each translation unit.
    static unsigned of = 0;
    if (std::exchange(of, unit_number()) != unit_number())
      known.clear();
    std::set<const FunctionDecl *> seen;
    std::vector<const FunctionDecl *> open = {f};
    unsigned needs = 0;
    while (!open.empty())
    {
      const FunctionDecl *g = open.back();
      open.pop_back();
      const FunctionDecl *def = nullptr;
      if (!g->hasBody(def) || !seen.insert(def).second)
        continue;
      const auto [it, added] = known.try_emplace(def);
      if (added)
      {
        BodyReader reader;
        reader.ctx = &ctx;
        reader.body = &it->second;
        reader.TraverseStmt(def->getBody());
        if (const auto *c = dyn_cast<CXXConstructorDecl>(def))
          for (const CXXCtorInitializer *i : c->inits())
            reader.TraverseStmt(i->getInit());
      }
      needs |= it->second.needs;
      open.insert(open.end(), it->second.calls.begin(), it->second.calls.end());
    }
    if (needs)
      need(needs, loc);
  }

  auto Unit::report_arithmetic() -> void
  {
    if (endless_at.isValid())
      error(endless_at, "finite-loops",
            "C++ lets the compiler assume that every loop and every recursion ends. It may remove one that does not, "
            "together with the code after it. Add -fno-finite-loops. The program itself needs the same flag");
    if (unprobed_at.isValid())
      error(unprobed_at, "stack-probes",
            "a function with large variables can skip the guard page at the end of the stack, and then change the "
            "variables of another thread. Add " +
                (frame_limit() == 0
                     ? std::string("-fstack-clash-protection, so that it stops there. The program itself "
                                   "needs the same flag")
                     : "-Wframe-larger-than=" + std::to_string(frame_limit()) +
                           " -Werror=frame-larger-than, so that the compiler refuses it. The program itself "
                           "needs the same flags"));
    if (undefined.empty())
      return;
    std::string kinds;
    for (const auto &k : undefined)
      if (k != "finite")
        kinds += (kinds.empty() ? "" : ",") + k;
    if (!kinds.empty())
      error(undefined_at, "unchecked-arithmetic",
            "C++ leaves it undefined when arithmetic or an index here goes wrong, and the program is built without "
            "checks that stop "
            "it. Add -fsanitize=" +
                kinds + " -fsanitize-trap=" + kinds + ". The program itself needs the same flags");
    if (undefined.count("finite"))
      error(undefined_at, "unchecked-arithmetic",
            "with -ffast-math or -ffinite-math-only, an infinity or a NaN is undefined. Build without it");
  }

  auto in_enum_range(const CastExpr *e, const ASTContext &ctx) -> bool
  {
    const auto *type = e->getType()->getAsCanonical<EnumType>();
    const EnumDecl *d = type ? type->getDecl()->getDefinition() : nullptr;
    if (!d || d->isFixed() || ctx.hasSameUnqualifiedType(e->getType(), e->getSubExpr()->getType()))
      return true;
    const auto value = constant(e->getSubExpr(), ctx);
    if (!value)
      return false;
    llvm::APInt end;
    llvm::APInt first;
    d->getValueRange(end, first);
    return llvm::APSInt::compareValues(*value, llvm::APSInt(first, false)) >= 0 &&
           llvm::APSInt::compareValues(*value, llvm::APSInt(end, d->getNumNegativeBits() == 0)) < 0;
  }
} // namespace av
