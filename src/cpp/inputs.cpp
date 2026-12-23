// auvld: tries functions with generated inputs, for AU_REQUIRES and AU_ENSURES.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// AU_REQUIRES says which inputs a function accepts, so auvld can make some up and see whether AU_ENSURES holds. The
// functions do not really run, because that could do anything: Clang evaluates them, as it does for constexpr. That
// changes nothing outside, and notices undefined behavior by itself. Nothing in it needs to be constexpr: this marks
// what the function calls as such for a while.
//
// What Clang cannot evaluate, such as a call to a C function, is no error. The summary counts those functions.

#include "common.hpp"

#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Basic/DiagnosticAST.h>
#include <clang/Lex/Lexer.h>
#include <clang/Sema/Sema.h>

#include <random>

using namespace clang;

namespace av
{
  namespace
  {
    constexpr const char *FALSE_CONDITION = "au_false_condition";
    constexpr unsigned STEPS = 200'000; // For one call.

    // Everything that a function may call, as far as it is known here.
    struct Reached : RecursiveASTVisitor<Reached>
    {
      std::vector<const FunctionDecl *> todo;
      std::set<const FunctionDecl *> seen;
      std::set<llvm::APInt, bool (*)(const llvm::APInt &, const llvm::APInt &)> numbers{
          [](const llvm::APInt &a, const llvm::APInt &b) { return a.ult(b); }};
      std::set<SourceLocation> float_divisions;
      std::set<SourceLocation> stops; // Where the program stops itself, as in the checks of the standard library.
      bool reading_numbers = true;

      auto shouldVisitImplicitCode() const -> bool
      {
        return true;
      }

      auto shouldVisitTemplateInstantiations() const -> bool
      {
        return true;
      }

      auto add(const FunctionDecl *f) -> void
      {
        const FunctionDecl *with_body = nullptr;
        if (f && f->hasBody(with_body) && !with_body->isDependentContext() && seen.insert(with_body).second)
          todo.push_back(with_body);
      }

      auto add_destructor(QualType type) -> void
      {
        const CXXRecordDecl *r = type.isNull() ? nullptr : type->getBaseElementTypeUnsafe()->getAsCXXRecordDecl();
        if (r && r->hasDefinition())
          add(r->getDestructor());
      }

      auto VisitDeclRefExpr(DeclRefExpr *e) -> bool
      {
        add(dyn_cast<FunctionDecl>(e->getDecl()));
        return true;
      }

      auto VisitMemberExpr(MemberExpr *e) -> bool
      {
        add(dyn_cast<FunctionDecl>(e->getMemberDecl()));
        return true;
      }

      auto VisitCXXConstructExpr(CXXConstructExpr *e) -> bool
      {
        add(e->getConstructor());
        add_destructor(e->getType());
        return true;
      }

      auto VisitVarDecl(VarDecl *v) -> bool
      {
        add_destructor(v->getType());
        return true;
      }

      auto VisitCXXDefaultArgExpr(CXXDefaultArgExpr *e) -> bool
      {
        return TraverseStmt(e->getExpr());
      }

      auto VisitCXXDefaultInitExpr(CXXDefaultInitExpr *e) -> bool
      {
        return TraverseStmt(e->getExpr());
      }

      auto VisitLambdaExpr(LambdaExpr *e) -> bool
      {
        add(e->getCallOperator());
        return true;
      }

      auto VisitIntegerLiteral(IntegerLiteral *e) -> bool
      {
        if (reading_numbers && numbers.size() < 32)
          numbers.insert(e->getValue().zextOrTrunc(128));
        return true;
      }

      auto VisitCallExpr(CallExpr *e) -> bool
      {
        const FunctionDecl *f = e->getBuiltinCallee() != 0 ? e->getDirectCallee() : nullptr;
        if (f && (f->getName() == "__builtin_trap" || f->getName() == "__builtin_verbose_trap" ||
                  f->getName() == "__builtin_unreachable"))
          stops.insert(e->getExprLoc());
        return true;
      }

      // Clang calls it undefined, but computers and the sanitizers do not.
      auto VisitBinaryOperator(BinaryOperator *e) -> bool
      {
        if (e->getType()->isFloatingType() && (e->getOpcode() == BO_Div || e->getOpcode() == BO_DivAssign))
          float_divisions.insert(e->getExprLoc());
        return true;
      }

      auto run(const FunctionDecl *f) -> void
      {
        add(f);
        while (!todo.empty() && seen.size() < 5000)
        {
          const FunctionDecl *next = todo.back();
          todo.pop_back();
          if (const auto *c = dyn_cast<CXXConstructorDecl>(next))
            for (const CXXCtorInitializer *i : c->inits())
              TraverseStmt(i->getInit());
          if (const auto *d = dyn_cast<CXXDestructorDecl>(next))
          {
            for (const FieldDecl *field : d->getParent()->fields())
              add_destructor(field->getType());
            for (const CXXBaseSpecifier &b : d->getParent()->bases())
              add_destructor(b.getType());
          }
          TraverseStmt(next->getBody());
          reading_numbers = false;
        }
      }
    };

    // The places where a condition mentions one of the variables.
    struct Uses : RecursiveASTVisitor<Uses>
    {
      std::vector<const VarDecl *> variables;
      std::vector<std::pair<DeclRefExpr *, size_t>> found;

      auto shouldVisitImplicitCode() const -> bool
      {
        return true;
      }

      auto VisitDeclRefExpr(DeclRefExpr *e) -> bool
      {
        for (size_t i = 0; i < variables.size(); ++i)
          if (e->getDecl() == variables[i])
            found.emplace_back(e, i);
        return true;
      }
    };

    struct Condition
    {
      const Stmt *stmt = nullptr;
      const Expr *expr = nullptr;
      std::vector<std::pair<DeclRefExpr *, size_t>> uses; // The last variable is the result.
    };

    struct Failure
    {
      SourceLocation at;
      std::string text;
      std::string result;
      std::vector<Note> notes;
    };

    enum class Outcome
    {
      Held,
      Refused, // By an AU_REQUIRES.
      Unknown,
      Failed,
    };

    class Trial
    {
  public:
      Trial(Unit &unit, FunctionDecl *f) : m_unit(unit), m_ctx(unit.ctx), m_f(f)
      {
      }

      ~Trial()
      {
        for (const auto &[f, kind] : m_marked)
          f->setConstexprKind(kind);
        for (const auto &[f, body] : m_bodies)
          f->setBody(body);
      }

      Trial(const Trial &) = delete;
      auto operator=(const Trial &) -> Trial & = delete;

      std::string unknown; // Why Clang could not evaluate it, the last time that it could not.
      unsigned accepted = 0;

      auto run(const std::vector<const Stmt *> &specs, unsigned count) -> bool
      {
        for (const ParmVarDecl *p : m_f->parameters())
          if (!can_make(p->getType().getNonReferenceType()) ||
              (p->getType()->isReferenceType() && !p->getType().getNonReferenceType().isConstQualified()))
          {
            unknown = "no values can be made for '" + p->getNameAsString() + "'";
            return false;
          }
        if (!read(specs))
          return false;
        prepare();

        std::mt19937_64 random(1); // The same every time.
        unsigned slow = 0;
        const unsigned tries = m_f->getNumParams() == 0 ? 1 : count * 50;
        std::set<std::vector<std::string>> before;
        for (unsigned i = 0; i < tries && accepted < count && slow < 3; ++i)
        {
          const std::vector<APValue> inputs = choose(i, random);
          if (!before.insert(shown(inputs)).second)
            continue;
          Failure why;
          const Outcome o = attempt(inputs, why);
          if (o == Outcome::Held || o == Outcome::Failed)
            ++accepted;
          if (o == Outcome::Unknown && m_slow)
            ++slow;
          if (o == Outcome::Failed)
          {
            report(simpler(inputs, why), why);
            return true;
          }
        }
        if (accepted == 0 && unknown.empty())
          unknown = "no value was found that its AU_REQUIRES accepts";
        return accepted != 0;
      }

  private:
      Unit &m_unit;
      ASTContext &m_ctx;
      FunctionDecl *m_f;
      std::vector<Condition> m_requires;
      std::vector<Condition> m_ensures;
      std::vector<std::vector<APValue>> m_values; // For each parameter, the simplest ones first.
      std::vector<std::pair<FunctionDecl *, ConstexprSpecKind>> m_marked;
      std::vector<std::pair<FunctionDecl *, Stmt *>> m_bodies;
      std::set<SourceLocation> m_float_divisions;
      std::set<SourceLocation> m_stops;
      bool m_slow = false;

      // A public class of numbers, or a number.
      auto can_make(QualType type, bool nested = false) const -> bool
      {
        type = type.getCanonicalType();
        if (type.isVolatileQualified())
          return false;
        if (const auto *e = type->getAsEnumDecl())
          return e->isComplete() && !e->enumerators().empty();
        if (type->isIntegerType())
          return !type->isBitIntType() && m_ctx.getIntWidth(type) <= 128;
        const CXXRecordDecl *r = type->getAsCXXRecordDecl();
        if (nested || !r || !r->hasDefinition() || !r->isAggregate() || r->isUnion() || r->getNumBases() != 0 ||
            !r->hasTrivialDestructor() || !r->hasTrivialCopyConstructor() || r->field_empty())
          return false;
        return std::all_of(r->field_begin(), r->field_end(), [&](const FieldDecl *f) {
          return !f->isBitField() && !f->getType()->isReferenceType() && can_make(f->getType(), true);
        });
      }

      auto read(const std::vector<const Stmt *> &specs) -> bool
      {
        for (const Stmt *s : specs)
        {
          const Spec kind = spec_kind(s);
          if (kind != Spec::Requires && kind != Spec::Ensures)
            continue;
          if (kind == Spec::Ensures && (m_f->getReturnType()->isReferenceType() || m_f->getReturnType()->isVoidType()))
          {
            unknown = "it returns a reference";
            return false;
          }
          const VarDecl *result = nullptr;
          Condition c;
          c.stmt = s;
          c.expr = spec_condition(m_unit, m_f, s, result);
          if (!c.expr)
          {
            unknown = "its conditions cannot be read";
            return false;
          }
          Uses uses;
          uses.variables.assign(m_f->param_begin(), m_f->param_end());
          if (result)
            uses.variables.push_back(result);
          uses.TraverseStmt(const_cast<Expr *>(c.expr));
          c.uses = std::move(uses.found);
          (kind == Spec::Requires ? m_requires : m_ensures).push_back(std::move(c));
        }
        return true;
      }

      auto prepare() -> void
      {
        Reached reached;
        reached.add(m_f);
        for (const auto *all : {&m_requires, &m_ensures})
          for (const Condition &c : *all)
            reached.TraverseStmt(const_cast<Expr *>(c.expr));
        reached.run(m_f);
        m_float_divisions = std::move(reached.float_divisions);
        m_stops = std::move(reached.stops);
        for (const FunctionDecl *f : reached.seen)
        {
          auto *changed = const_cast<FunctionDecl *>(f);
          if (is_macro_helper(f) && f->getNumParams() == 1 && f->getNameAsString() != "ensures_")
            check_when_called(changed);
          if (!f->isConstexpr())
          {
            m_marked.emplace_back(changed, f->getConstexprKind());
            changed->setConstexprKind(ConstexprSpecKind::Constexpr);
          }
        }
        for (const ParmVarDecl *p : m_f->parameters())
          m_values.push_back(values(p->getType().getNonReferenceType().getCanonicalType().getUnqualifiedType(),
                                    {reached.numbers.begin(), reached.numbers.end()}));
      }

      // Makes the function behind AU_REQUIRES or AU_ASSERT look at its condition: `if (!f()) au_false_condition();`.
      // Clang cannot evaluate a function without a body, and says so.
      auto check_when_called(FunctionDecl *helper) -> void
      {
        ParmVarDecl *p = helper->getParamDecl(0);
        const CXXRecordDecl *lambda = p->getType().getNonReferenceType()->getAsCXXRecordDecl();
        CXXMethodDecl *call = lambda && lambda->isLambda() ? lambda->getLambdaCallOperator() : nullptr;
        if (!call)
          return;
        const SourceLocation loc = helper->getLocation();
        const auto name = [&](ValueDecl *d) -> Expr * {
          return DeclRefExpr::Create(m_ctx, NestedNameSpecifierLoc(), SourceLocation(), d, false, loc,
                                     d->getType().getNonReferenceType(), VK_LValue);
        };
        const auto function = [&](FunctionDecl *f) -> Expr * {
          return ImplicitCastExpr::Create(m_ctx, m_ctx.getPointerType(f->getType()), CK_FunctionToPointerDecay, name(f),
                                          nullptr, VK_PRValue, FPOptionsOverride());
        };
        Expr *holds = CXXOperatorCallExpr::Create(m_ctx, OO_Call, function(call), {name(p)}, m_ctx.BoolTy, VK_PRValue,
                                                  loc, FPOptionsOverride());
        const QualType type = m_ctx.getFunctionType(m_ctx.VoidTy, {}, FunctionProtoType::ExtProtoInfo());
        auto *stop = FunctionDecl::Create(m_ctx, m_ctx.getTranslationUnitDecl(), loc, loc,
                                          DeclarationName(&m_ctx.Idents.get(FALSE_CONDITION)), type, nullptr, SC_None);
        Expr *stopping =
            CallExpr::Create(m_ctx, function(stop), {}, m_ctx.VoidTy, VK_PRValue, loc, FPOptionsOverride());
        Stmt *checked = IfStmt::Create(m_ctx, loc, IfStatementKind::Ordinary, nullptr, nullptr, holds, loc, loc,
                                       new (m_ctx) NullStmt(loc), loc, stopping);
        m_bodies.emplace_back(helper, helper->getBody());
        helper->setBody(CompoundStmt::Create(m_ctx, {checked}, FPOptionsOverride(), loc, loc));
      }

      auto values(QualType type, const std::vector<llvm::APInt> &numbers) const -> std::vector<APValue>
      {
        if (const CXXRecordDecl *r = type->getAsCXXRecordDecl())
        {
          // The same position in every field, and then mixed.
          std::vector<std::vector<APValue>> fields;
          size_t longest = 0;
          for (const FieldDecl *f : r->fields())
          {
            fields.push_back(values(f->getType().getCanonicalType().getUnqualifiedType(), numbers));
            longest = std::max(longest, fields.back().size());
          }
          std::vector<APValue> all;
          std::mt19937_64 random(2);
          for (size_t i = 0; i < longest * 4; ++i)
          {
            APValue v(APValue::UninitStruct(), 0, static_cast<unsigned>(fields.size()));
            for (size_t f = 0; f < fields.size(); ++f)
              v.getStructField(static_cast<unsigned>(f)) =
                  fields[f][(i < longest ? i : static_cast<size_t>(random())) % fields[f].size()];
            all.push_back(std::move(v));
          }
          return all;
        }
        std::vector<APValue> all;
        if (const EnumDecl *e = type->getAsEnumDecl())
        {
          for (const EnumConstantDecl *c : e->enumerators())
            all.emplace_back(sized(c->getInitVal(), type));
          return all;
        }
        std::vector<llvm::APInt> plain;
        const unsigned width = m_ctx.getIntWidth(type);
        const bool is_signed = type->isSignedIntegerOrEnumerationType();
        const auto add = [&](llvm::APInt n) -> void {
          n = n.zextOrTrunc(width);
          if (std::find(plain.begin(), plain.end(), n) == plain.end())
            plain.push_back(std::move(n));
        };
        for (const uint64_t n : {0, 1, 2, 3, 4, 7, 8, 10, 16, 100})
          add(llvm::APInt(128, n));
        if (is_signed)
          for (const uint64_t n : {1, 2, 8, 100})
            add(-llvm::APInt(128, n));
        for (const llvm::APInt &n : numbers)
          for (const llvm::APInt &near : {n, n + 1, n - 1})
            add(near);
        const llvm::APInt most = is_signed ? llvm::APInt::getSignedMaxValue(width) : llvm::APInt::getMaxValue(width);
        add(most);
        add(most - 1);
        if (is_signed)
        {
          add(llvm::APInt::getSignedMinValue(width));
          add(llvm::APInt::getSignedMinValue(width) + 1);
        }
        for (unsigned bit = 5; bit < width; ++bit)
          add(llvm::APInt::getOneBitSet(width, bit));
        for (const llvm::APInt &n : plain)
          all.emplace_back(llvm::APSInt(n, !is_signed));
        return all;
      }

      auto sized(const llvm::APSInt &n, QualType type) const -> llvm::APSInt
      {
        llvm::APSInt out = n.extOrTrunc(m_ctx.getIntWidth(type));
        out.setIsSigned(type->isSignedIntegerOrEnumerationType());
        return out;
      }

      // Try number `i`: first the simplest values of all parameters together, and then more and more mixed.
      auto choose(unsigned i, std::mt19937_64 &random) const -> std::vector<APValue>
      {
        std::vector<APValue> all;
        size_t rest = i;
        for (const std::vector<APValue> &v : m_values)
        {
          const size_t few = m_values.size() == 1 ? v.size() : std::min<size_t>(v.size(), 6);
          all.push_back(v[rest % few]);
          rest /= few;
        }
        if (rest == 0)
          return all;
        for (size_t p = 0; p < all.size(); ++p)
        {
          const std::vector<APValue> &v = m_values[p];
          all[p] = v[static_cast<size_t>(random()) % v.size()];
          if (!all[p].isInt() ||
              m_f->getParamDecl(static_cast<unsigned>(p))->getType().getNonReferenceType()->isEnumeralType())
            continue;
          llvm::APSInt &n = all[p].getInt();
          const uint64_t how = random() % 4;
          if (how == 0) // Any number, of any size.
          {
            const llvm::APInt any = llvm::APInt(128, {random(), random()}).zextOrTrunc(n.getBitWidth());
            n = llvm::APSInt(any.lshr(static_cast<unsigned>(random() % n.getBitWidth())), n.isUnsigned());
          }
          else if (how == 1 && p > 0 && all[p - 1].isInt()) // Close to the parameter before it.
            n = llvm::APSInt(all[p - 1].getInt().extOrTrunc(n.getBitWidth()) + (random() % 3) - 1, n.isUnsigned());
        }
        return all;
      }

      auto shown(const APValue &value, QualType type) const -> std::string
      {
        if (const EnumDecl *e = type->getAsEnumDecl(); e && value.isInt())
          for (const EnumConstantDecl *c : e->enumerators())
            if (llvm::APSInt::isSameValue(c->getInitVal(), value.getInt()))
              return (e->isScoped() ? e->getNameAsString() + "::" : "") + c->getNameAsString();
        return value.getAsString(m_ctx, type);
      }

      auto shown(const std::vector<APValue> &inputs) const -> std::vector<std::string>
      {
        std::vector<std::string> all;
        for (size_t i = 0; i < inputs.size(); ++i)
          all.push_back(shown(inputs[i], m_f->getParamDecl(static_cast<unsigned>(i))->getType().getNonReferenceType()));
        return all;
      }

      // An expression with this value.
      auto constant(const APValue &value, QualType type) const -> Expr *
      {
        auto *nothing = new (m_ctx) OpaqueValueExpr(m_f->getLocation(), type, VK_PRValue);
        return ConstantExpr::Create(m_ctx, nothing, value);
      }

      // A constant with this value.
      auto variable(const APValue &value, QualType type) const -> VarDecl *
      {
        type = type.getNonReferenceType().getUnqualifiedType();
        const SourceLocation loc = m_f->getLocation();
        auto *v = VarDecl::Create(m_ctx, m_ctx.getTranslationUnitDecl(), loc, loc, &m_ctx.Idents.get("au_input"),
                                  type.withConst(), nullptr, SC_Static);
        v->setConstexpr(true);
        v->setInit(constant(value, type));
        SmallVector<PartialDiagnosticAt> notes;
        v->checkForConstantInitialization(notes);
        return v;
      }

      auto evaluate(const Expr *e, APValue &value, SmallVectorImpl<PartialDiagnosticAt> &notes) const -> bool
      {
        Expr::EvalResult result;
        result.Diag = &notes;
        if (!e->EvaluateAsConstantExpr(result, m_ctx) || result.HasSideEffects || !notes.empty())
          return false;
        value = std::move(result.Val);
        return true;
      }

      // Whether a condition is true with these variables. Nothing if that cannot be known.
      auto holds(const Condition &c, const std::vector<VarDecl *> &variables) -> std::optional<bool>
      {
        std::vector<ValueDecl *> before;
        for (const auto &[use, i] : c.uses)
        {
          before.push_back(use->getDecl());
          use->setDecl(variables[i]);
        }
        APValue value;
        SmallVector<PartialDiagnosticAt> notes;
        const bool known = evaluate(c.expr, value, notes) && value.isInt();
        for (size_t i = 0; i < c.uses.size(); ++i)
          c.uses[i].first->setDecl(before[i]);
        if (!known)
        {
          note_unknown(notes);
          return std::nullopt;
        }
        return value.getInt() != 0;
      }

      auto attempt(const std::vector<APValue> &inputs, Failure &why) -> Outcome
      {
        m_slow = false;
        std::vector<VarDecl *> variables;
        for (size_t i = 0; i < inputs.size(); ++i)
          variables.push_back(variable(inputs[i], m_f->getParamDecl(static_cast<unsigned>(i))->getType()));
        for (const Condition &c : m_requires)
        {
          const auto accepts = holds(c, variables);
          if (!accepts)
            return Outcome::Unknown;
          if (!*accepts)
            return Outcome::Refused;
        }

        const SourceLocation loc = m_f->getLocation();
        std::vector<Expr *> args;
        for (size_t i = 0; i < inputs.size(); ++i)
        {
          const QualType type = m_f->getParamDecl(static_cast<unsigned>(i))->getType();
          args.push_back(type->isReferenceType()
                             ? DeclRefExpr::Create(m_ctx, NestedNameSpecifierLoc(), SourceLocation(), variables[i],
                                                   false, loc, variables[i]->getType(), VK_LValue)
                             : constant(inputs[i], type.getUnqualifiedType()));
        }
        Expr *name = DeclRefExpr::Create(m_ctx, NestedNameSpecifierLoc(), SourceLocation(), m_f, false, loc,
                                         m_f->getType(), VK_LValue);
        name = ImplicitCastExpr::Create(m_ctx, m_ctx.getPointerType(m_f->getType()), CK_FunctionToPointerDecay, name,
                                        nullptr, VK_PRValue, FPOptionsOverride());
        const QualType returns = m_f->getReturnType();
        const Expr *call = CallExpr::Create(m_ctx, name, args, returns.getNonReferenceType(),
                                            Expr::getValueKindForType(returns), loc, FPOptionsOverride());
        APValue result;
        SmallVector<PartialDiagnosticAt> notes;
        if (!evaluate(call, result, notes))
          return judge(notes, why);
        if (m_ensures.empty())
          return Outcome::Held;
        variables.push_back(variable(result, returns));
        for (const Condition &c : m_ensures)
        {
          const auto kept = holds(c, variables);
          if (!kept)
            return Outcome::Unknown;
          if (!*kept)
          {
            why = {c.stmt->getBeginLoc(), said(c.stmt->getBeginLoc()), shown(result, returns), {}};
            return Outcome::Failed;
          }
        }
        return Outcome::Held;
      }

      auto text_of(const PartialDiagnosticAt &n) const -> std::string
      {
        SmallString<256> text;
        n.second.EmitToString(m_unit.sema.getDiagnostics(), text);
        return text.str().str();
      }

      auto note_unknown(ArrayRef<PartialDiagnosticAt> notes) -> void
      {
        m_slow = !notes.empty() && notes.front().second.getDiagID() == diag::note_constexpr_step_limit_exceeded;
        const unsigned id = notes.empty() ? 0 : notes.front().second.getDiagID();
        if (m_slow)
          unknown = "it takes too long";
        else if (id == diag::note_constexpr_invalid_function)
          unknown = "it calls something that Clang cannot evaluate";
        else if (id == diag::note_constexpr_modify_global || id == diag::note_constexpr_ltor_non_constexpr ||
                 id == diag::note_constexpr_ltor_non_const_int || id == diag::note_constexpr_access_mutable)
          unknown = "it uses a global variable";
        else
          unknown = "Clang cannot evaluate it";
      }

      // Whether the function did something wrong, or only something that Clang cannot evaluate.
      auto judge(ArrayRef<PartialDiagnosticAt> notes, Failure &why) -> Outcome
      {
        static const std::set<unsigned> wrong = {
            diag::note_constexpr_overflow,       diag::note_expr_divide_by_zero,
            diag::note_constexpr_negative_shift, diag::note_constexpr_large_shift,
            diag::note_constexpr_access_null,    diag::note_constexpr_access_past_end,
            diag::note_constexpr_access_uninit,  diag::note_constexpr_access_deleted_object,
            diag::note_constexpr_array_index,    diag::note_constexpr_dereferencing_null,
            diag::note_constexpr_double_delete,  diag::note_constexpr_double_destroy,
            diag::note_constexpr_no_return,      diag::note_constexpr_memcpy_null,
            diag::note_constexpr_memcpy_overlap,
        };
        if (notes.empty())
        {
          note_unknown(notes);
          return Outcome::Unknown;
        }
        const PartialDiagnosticAt &first = notes.front();
        const std::string text = text_of(first);
        if (StringRef(text).contains(FALSE_CONDITION) && notes.size() > 1)
        {
          why = {notes[1].first, said(notes[1].first), "", {}};
          if (notes.size() > 2 && notes[2].first != m_f->getLocation()) // Which is the call that was made up.
            why.notes.push_back(m_unit.note(notes[2].first, "called from here"));
          return Outcome::Failed;
        }
        const bool stops = m_stops.count(first.first) != 0 || StringRef(text).contains("__glibcxx_assert_fail");
        if ((!stops && !wrong.count(first.second.getDiagID())) || m_float_divisions.count(first.first))
        {
          note_unknown(notes);
          return Outcome::Unknown;
        }
        const StringRef said = StringRef(text).split(" is not allowed in a constant expression").first;
        why = {first.first, stops ? "this stops the program" : said.str(), "", {}};
        // In the library, the place that called it says more.
        const auto &sm = m_ctx.getSourceManager();
        for (const PartialDiagnosticAt &n : notes.drop_front())
          if (n.first.isValid() && sm.isInSystemHeader(why.at))
            why.at = n.first;
        if (why.at.isInvalid() || sm.isInSystemHeader(why.at))
          why.at = m_f->getLocation();
        return Outcome::Failed;
      }

      // "AU_ENSURES failed: r > x", from where the macro stands.
      auto said(SourceLocation loc) const -> std::string
      {
        const auto &sm = m_ctx.getSourceManager();
        const CharSourceRange range = sm.getExpansionRange(loc);
        StringRef text = Lexer::getSourceText(range, sm, m_ctx.getLangOpts());
        const auto [name, rest] = text.split('(');
        StringRef condition = rest.drop_back(rest.ends_with(")") ? 1 : 0);
        if (name.trim() == "AU_ENSURES")
          condition = condition.split(',').second;
        return name.trim().str() + " failed: " + condition.trim().str();
      }

      // Replaces the inputs by simpler ones that fail too.
      auto simpler(std::vector<APValue> inputs, Failure &why) -> std::vector<APValue>
      {
        for (size_t p = 0; p < inputs.size(); ++p)
        {
          const std::string now = shown(inputs)[p];
          for (size_t i = 0; i < std::min<size_t>(m_values[p].size(), 40); ++i)
          {
            std::vector<APValue> other = inputs;
            other[p] = m_values[p][i];
            if (shown(other)[p] == now)
              break;
            Failure again;
            if (attempt(other, again) != Outcome::Failed || again.at != why.at)
              continue;
            inputs = std::move(other);
            why = std::move(again);
            break;
          }
        }
        return inputs;
      }

      auto report(const std::vector<APValue> &inputs, Failure &why) -> void
      {
        std::string call = m_f->getNameAsString() + "(";
        for (const std::string &s : shown(inputs))
          call += (call.back() == '(' ? "" : ", ") + s;
        call += ")";
        if (!why.result.empty())
          m_unit.error(why.at, "runtime", why.text + ", because " + call + " returns " + why.result);
        else
        {
          why.notes.push_back(m_unit.note(m_f->getLocation(), "its conditions allow this call"));
          m_unit.error(why.at, "runtime", why.text + ", in " + call, std::move(why.notes));
        }
      }
    };

    class Finder : public RecursiveASTVisitor<Finder>
    {
  public:
      explicit Finder(Unit &unit) : m_unit(unit)
      {
      }

      std::vector<std::pair<FunctionDecl *, std::vector<const Stmt *>>> found;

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
        const auto *body = f->doesThisDeclarationHaveABody() ? dyn_cast_or_null<CompoundStmt>(f->getBody()) : nullptr;
        if (!body || f->isDependentContext())
          return true;
        std::vector<const Stmt *> specs;
        bool wanted = false;
        for (const Stmt *s : body->body())
        {
          const Spec kind = spec_kind(s);
          if (kind == Spec::None)
            break;
          wanted = wanted || kind == Spec::Requires || kind == Spec::Ensures;
          specs.push_back(s);
        }
        if (wanted)
          found.emplace_back(f, std::move(specs));
        return true;
      }

  private:
      Unit &m_unit;
    };
  } // namespace

  auto try_inputs(Unit &unit) -> void
  {
    Finder finder(unit);
    finder.TraverseDecl(unit.ctx.getTranslationUnitDecl());
    auto &options = const_cast<LangOptions &>(unit.ctx.getLangOpts());
    const unsigned before = options.ConstexprStepLimit;
    options.ConstexprStepLimit = STEPS;
    for (const auto &[f, specs] : finder.found)
    {
      std::string name = unit.position(f->getLocation()) + " ";
      llvm::raw_string_ostream(name) << f->getQualifiedNameAsString() << " " << f->getType().getAsString();
      if (!unit.results.tried.emplace(name, Tried()).second)
        continue; // From a header that another file includes too.
      Tried t;
      const auto *m = dyn_cast<CXXMethodDecl>(f);
      if ((m && !m->isStatic()) || f->isVariadic() || f->isMain())
        t.problem = "it needs an object";
      else
      {
        Trial trial(unit, f);
        if (!trial.run(specs, unit.options.inputs))
          t.problem = trial.unknown;
        t.calls = trial.accepted;
      }
      t.name = f->getQualifiedNameAsString();
      unit.results.tried[name] = std::move(t);
    }
    options.ConstexprStepLimit = before;
  }

  auto tried_summary(const Results &results) -> std::string
  {
    size_t calls = 0;
    size_t functions = 0;
    std::vector<std::string> not_tried;
    for (const auto &[place, t] : results.tried)
      if (t.problem.empty())
      {
        ++functions;
        calls += t.calls;
      }
      else
        not_tried.push_back(t.name + " (" + t.problem + ")");
    if (results.tried.empty())
      return "";
    std::string out = "generated inputs: " + std::to_string(functions) + (functions == 1 ? " function" : " functions") +
                      " with conditions tried, " + std::to_string(calls) + (calls == 1 ? " call" : " calls");
    if (!not_tried.empty())
    {
      out += ". Not tried: ";
      for (size_t i = 0; i < std::min<size_t>(not_tried.size(), 5); ++i)
        out += (i == 0 ? "" : ", ") + not_tried[i];
      if (not_tried.size() > 5)
        out += " and " + std::to_string(not_tried.size() - 5) + " more";
    }
    return out;
  }
} // namespace av
