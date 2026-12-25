// auxid-validator: finds a flag that was set, and that nobody looks at in one case.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// A parser that notes a mistake and goes on often looks like this:
//
//   bool bad = false; int words = 0;
//   for (...) { if (!valid(word)) { bad = true; break; } ++words; }
//   if (words == 0) continue;     // A line whose first word is wrong looks like an empty one.
//   if (bad) return error();
//
// This follows the ways through a function and remembers the numbers that it is sure of, such as `words` here. A flag
// is only reported if they decide everything that happens after it was set. So nothing is said if it is not certain.

#include "common.hpp"

#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Analysis/CFG.h>

using namespace clang;

namespace av
{
  namespace
  {
    constexpr size_t MOST_STEPS = 20'000; // For one flag.

    // Variables that only the function itself can change, by their name.
    struct Names : RecursiveASTVisitor<Names>
    {
      std::set<const ValueDecl *> found;
      std::vector<const Stmt *> logical;

      auto VisitDeclRefExpr(DeclRefExpr *e) -> bool
      {
        found.insert(e->getDecl());
        return true;
      }

      auto VisitBinaryOperator(BinaryOperator *e) -> bool
      {
        if (e->isLogicalOp())
          logical.push_back(e);
        return true;
      }
    };

    struct Locals : RecursiveASTVisitor<Locals>
    {
      std::set<const VarDecl *> numbers;
      std::set<const VarDecl *> shared;
      std::set<const Expr *> plain; // Names that are read or changed right there.
      std::vector<const VarDecl *> flags;
      // The variables in the whole condition that a part of it belongs to. In `if (!closed || bad)`, `bad` is not read
      // if the first part is true, but it is not forgotten either.
      std::map<const Stmt *, std::set<const ValueDecl *>> asked;

      auto VisitVarDecl(VarDecl *v) -> bool
      {
        if (!v->isLocalVarDecl() || v->isStaticLocal() || !v->hasInit() || v->getType().isVolatileQualified() ||
            !v->getType()->isIntegerType() || v->getType()->isDependentType())
          return true;
        numbers.insert(v);
        const auto *start = dyn_cast<CXXBoolLiteralExpr>(v->getInit()->IgnoreParenImpCasts());
        if (start && !start->getValue())
          flags.push_back(v);
        return true;
      }

      auto VisitImplicitCastExpr(ImplicitCastExpr *e) -> bool
      {
        if (e->getCastKind() == CK_LValueToRValue)
          plain.insert(e->getSubExpr()->IgnoreParens());
        return true;
      }

      auto VisitBinaryOperator(BinaryOperator *e) -> bool
      {
        if (e->isAssignmentOp())
          plain.insert(e->getLHS()->IgnoreParens());
        if (e->isLogicalOp() && asked.count(e) == 0)
        {
          Names names;
          names.TraverseStmt(e);
          for (const Stmt *part : names.logical)
            asked[part] = names.found;
        }
        return true;
      }

      auto VisitUnaryOperator(UnaryOperator *e) -> bool
      {
        if (e->isIncrementDecrementOp())
          plain.insert(e->getSubExpr()->IgnoreParens());
        return true;
      }

      auto TraverseLambdaExpr(LambdaExpr *e) -> bool
      {
        for (const LambdaCapture &c : e->captures())
          if (c.capturesVariable())
            if (const auto *v = dyn_cast<VarDecl>(c.getCapturedVar()))
              shared.insert(v);
        return true;
      }

      std::vector<const DeclRefExpr *> names;

      auto VisitDeclRefExpr(DeclRefExpr *e) -> bool
      {
        names.push_back(e); // Its parent was visited before it.
        return true;
      }

      auto finish() -> void
      {
        for (const DeclRefExpr *e : names)
          if (const auto *v = dyn_cast<VarDecl>(e->getDecl()); v && plain.count(e) == 0)
            shared.insert(v);
        for (const VarDecl *v : shared)
          numbers.erase(v);
        std::erase_if(flags, [&](const VarDecl *v) { return numbers.count(v) == 0; });
      }
    };

    using Numbers = std::map<const VarDecl *, llvm::APSInt>;

    class Follower
    {
  public:
      Follower(Unit &unit, const CFG &cfg, const Locals &locals, const VarDecl *flag)
          : m_unit(unit), m_cfg(cfg), m_locals(locals), m_flag(flag)
      {
      }

      auto run() -> void
      {
        std::vector<State> todo = {{&m_cfg.getEntry(), {}, {}, {}}};
        std::set<std::string> before;
        for (size_t steps = 0; !todo.empty() && steps < MOST_STEPS; ++steps)
        {
          State s = std::move(todo.back());
          todo.pop_back();
          if (!before.insert(key(s)).second || !walk(s))
            continue;
          const CFGBlock *b = s.block;
          if (const auto part = m_locals.asked.find(b->getTerminatorStmt());
              part != m_locals.asked.end() && part->second.count(m_flag) != 0)
            s.set = s.skipped = SourceLocation();
          const Expr *condition = b->succ_size() == 2 ? b->getLastCondition() : nullptr;
          const auto decided = condition ? value_of(condition, s.numbers) : std::nullopt;
          if (b->succ_size() > 1 && !decided && s.set.isValid())
            continue; // Not certain any more.
          unsigned i = 0;
          for (const CFGBlock::AdjacentBlock &next : b->succs())
          {
            const bool taken = !decided || (decided->getBoolValue() == (i == 0));
            ++i;
            if (!taken || !next.getReachableBlock())
              continue;
            State after = s;
            after.block = next.getReachableBlock();
            if (decided && s.set.isValid() && after.skipped.isInvalid())
              after.skipped = condition->getExprLoc();
            todo.push_back(std::move(after));
          }
        }
      }

  private:
      struct State
      {
        const CFGBlock *block;
        Numbers numbers;
        SourceLocation set;     // Where the flag became true, if nobody has read it since.
        SourceLocation skipped; // The first condition after that.
      };

      Unit &m_unit;
      const CFG &m_cfg;
      const Locals &m_locals;
      const VarDecl *m_flag;
      bool m_reported = false;

      static auto key(const State &s) -> std::string
      {
        std::string text = std::to_string(s.block->getBlockID()) + "/" + std::to_string(s.set.getRawEncoding()) + "/" +
                           std::to_string(s.skipped.getRawEncoding());
        for (const auto &[v, n] : s.numbers)
          text += "/" + std::to_string(v->getLocation().getRawEncoding()) + "=" + llvm::toString(n, 10);
        return text;
      }

      static auto variable(const Expr *e) -> const VarDecl *
      {
        const auto *r = dyn_cast<DeclRefExpr>(e->IgnoreParens());
        return r ? dyn_cast<VarDecl>(r->getDecl()) : nullptr;
      }

      auto sized(const llvm::APSInt &n, QualType type) const -> llvm::APSInt
      {
        if (type->isBooleanType())
          return llvm::APSInt(llvm::APInt(1, n != 0 ? 1 : 0), true);
        llvm::APSInt out = n.extOrTrunc(m_unit.ctx.getIntWidth(type));
        out.setIsUnsigned(type->isUnsignedIntegerOrEnumerationType());
        return out;
      }

      auto value_of(const Expr *e, const Numbers &numbers) const -> std::optional<llvm::APSInt>
      {
        e = e->IgnoreParens();
        if (e->isValueDependent() || !e->getType()->isIntegralOrEnumerationType())
          return std::nullopt;
        if (Expr::EvalResult r; e->EvaluateAsInt(r, m_unit.ctx))
          return r.Val.getInt();
        if (const auto *c = dyn_cast<CastExpr>(e))
        {
          if (c->getCastKind() == CK_LValueToRValue)
          {
            const VarDecl *v = variable(c->getSubExpr());
            const auto it = v ? numbers.find(v) : numbers.end();
            return it == numbers.end() ? std::nullopt : std::optional(it->second);
          }
          const auto from = value_of(c->getSubExpr(), numbers);
          return from ? std::optional(sized(*from, e->getType())) : std::nullopt;
        }
        if (const auto *u = dyn_cast<UnaryOperator>(e); u && u->getOpcode() == UO_LNot)
        {
          const auto from = value_of(u->getSubExpr(), numbers);
          return from ? std::optional(sized(llvm::APSInt::get(*from == 0 ? 1 : 0), e->getType())) : std::nullopt;
        }
        const auto *b = dyn_cast<BinaryOperator>(e);
        if (!b || b->isAssignmentOp() || b->isCommaOp())
          return std::nullopt;
        const auto left = value_of(b->getLHS(), numbers);
        const auto right = value_of(b->getRHS(), numbers);
        if (b->isLogicalOp())
        {
          const bool decides = b->getOpcode() == BO_LOr;
          for (const auto &side : {left, right})
            if (side && (*side != 0) == decides)
              return sized(llvm::APSInt::get(decides ? 1 : 0), e->getType());
          return left && right ? std::optional(sized(llvm::APSInt::get(decides ? 0 : 1), e->getType())) : std::nullopt;
        }
        if (!left || !right || left->getBitWidth() != right->getBitWidth() || left->isUnsigned() != right->isUnsigned())
          return std::nullopt;
        const auto yes = [&](bool is) { return sized(llvm::APSInt::get(is ? 1 : 0), e->getType()); };
        switch (b->getOpcode())
        {
        case BO_EQ:
          return yes(*left == *right);
        case BO_NE:
          return yes(*left != *right);
        case BO_LT:
          return yes(*left < *right);
        case BO_LE:
          return yes(*left <= *right);
        case BO_GT:
          return yes(*left > *right);
        case BO_GE:
          return yes(*left >= *right);
        default:
          return std::nullopt; // Nothing that counts up, or this would follow every turn of a loop.
        }
      }

      auto remember(State &s, const VarDecl *v, std::optional<llvm::APSInt> n) const -> void
      {
        if (!v || m_locals.numbers.count(v) == 0)
          return;
        if (n)
          s.numbers.insert_or_assign(v, sized(*n, v->getType()));
        else
          s.numbers.erase(v);
      }

      // False if there is nothing to follow after this.
      auto walk(State &s) -> bool
      {
        for (const CFGElement &element : *s.block)
        {
          if (const auto end = element.getAs<CFGLifetimeEnds>())
          {
            if (end->getVarDecl() == m_flag)
            {
              lost(s);
              s.set = s.skipped = SourceLocation();
            }
            s.numbers.erase(end->getVarDecl());
            continue;
          }
          const auto statement = element.getAs<CFGStmt>();
          if (!statement)
            continue;
          const Stmt *x = statement->getStmt();
          if (const auto *d = dyn_cast<DeclStmt>(x))
          {
            for (const Decl *one : d->decls())
              if (const auto *v = dyn_cast<VarDecl>(one); v && v->hasInit())
                remember(s, v, value_of(v->getInit(), s.numbers));
          }
          else if (const auto *c = dyn_cast<ImplicitCastExpr>(x))
          {
            if (c->getCastKind() == CK_LValueToRValue && variable(c->getSubExpr()) == m_flag)
              s.set = s.skipped = SourceLocation();
          }
          else if (const auto *u = dyn_cast<UnaryOperator>(x); u && u->isIncrementDecrementOp())
            remember(s, variable(u->getSubExpr()), std::nullopt);
          else if (const auto *b = dyn_cast<BinaryOperator>(x); b && b->isAssignmentOp())
          {
            const VarDecl *v = variable(b->getLHS());
            const auto n = b->getOpcode() == BO_Assign ? value_of(b->getRHS(), s.numbers) : std::nullopt;
            remember(s, v, n);
            if (v == m_flag)
            {
              s.set = n && *n != 0 ? b->getOperatorLoc() : SourceLocation();
              s.skipped = SourceLocation();
            }
          }
        }
        return true;
      }

      auto lost(const State &s) -> void
      {
        if (m_reported || s.set.isInvalid() || s.skipped.isInvalid())
          return;
        m_reported = true;
        m_unit.warning(s.set, "lost-flag",
                       "'" + m_flag->getNameAsString() +
                           "' is set here, but it can be that nobody looks at it: the condition in line " +
                           std::to_string(m_unit.note(s.skipped, "").line) + " leaves before that");
      }
    };
  } // namespace

  auto check_flags(Unit &unit, ArrayRef<const FunctionDecl *> functions) -> void
  {
    std::set<const FunctionDecl *> seen;
    for (const FunctionDecl *f : functions)
    {
      if (!f->hasBody() || trusted_reason(f) || f->isTemplateInstantiation() ||
          !seen.insert(f->getCanonicalDecl()).second)
        continue;
      Locals locals;
      locals.TraverseStmt(f->getBody());
      locals.finish();
      if (locals.flags.empty())
        continue;
      CFG::BuildOptions options;
      options.AddLifetime = true;
      options.setAllAlwaysAdd();
      const std::unique_ptr<CFG> cfg = CFG::buildCFG(f, f->getBody(), &unit.ctx, options);
      if (!cfg)
        continue;
      for (const VarDecl *flag : locals.flags)
        Follower(unit, *cfg, locals, flag).run();
    }
  }
} // namespace av
