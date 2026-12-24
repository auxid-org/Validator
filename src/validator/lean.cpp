// auxid-validator: Lean definitions of the functions marked AU_PROVEN.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// How it works
//
// Strict code has no hidden aliases, so a function over values is a mathematical function of its arguments.
// Each C++ statement becomes a binding in Lean's `do` notation, and assigning a variable binds its name again.
// A loop becomes a function from the variables it changes to their next values, which `Auxid.loop` repeats.
// The implicit conversions C++ performs are all in Clang's syntax tree, so none has to be guessed.
//
// Anything not listed here is an error, never a guess.

#include "common.hpp"
#include "system.hpp"

#include <clang/AST/RecursiveASTVisitor.h>

#include <algorithm>
#include <functional>

using namespace clang;

namespace av
{
  namespace
  {
    using Lines = std::vector<std::string>;

    class Emitter
    {
  public:
      explicit Emitter(Unit &unit) : m_unit(unit), m_ctx(unit.ctx)
      {
      }

      auto emit(const FunctionDecl *f) -> bool;
      auto text(const std::string &source) const -> std::string;
      auto possible(const FunctionDecl *f, const CompoundStmt *body, const std::string &name, const std::string &params,
                    const std::string &args) -> void;
      std::vector<std::string> names;

  private:
      Unit &m_unit;
      ASTContext &m_ctx;
      std::string m_types;
      std::string m_functions;
      std::string m_specs;
      std::map<const Decl *, std::string> m_done;
      std::set<const Decl *> m_active;
      std::set<std::string> m_used_names;

      // Per function.
      std::map<const VarDecl *, std::string> m_vars;
      std::set<std::string> m_locals;
      int m_temp = 0;
      size_t m_size = 0;
      bool m_ok = true;
      bool m_returns_value = false;
      std::string m_name;   // Of the function being translated.
      std::string m_result; // Its result type.

      // What the end of the statements, and each way of jumping out of them, turns into.
      struct Frame
      {
        std::function<void(Lines &)> end;   // Also what `continue` does.
        std::function<void(Lines &)> leave; // What `break` does. Empty outside a loop.
        std::function<std::string(const std::string &)> give; // Wraps a returned value.
        std::set<const VarDecl *> fixed;    // Variables from outside the loop that it does not change.
      };
      Frame m_frame;

      struct Loop
      {
        std::string name;
        std::vector<const VarDecl *> state; // Declared outside, changed inside.
        std::vector<const VarDecl *> given; // Declared outside, only read.
        bool returns = false;
      };
      std::map<const Stmt *, Loop> m_loops;
      int m_loop_count = 0;

      auto fail(SourceLocation loc, const std::string &what) -> std::string
      {
        m_unit.error(loc, "not-translatable", what + " cannot be translated to Lean yet");
        m_ok = false;
        return "sorry";
      }

      static auto ident(const std::string &s) -> std::string
      {
        // Guillemets make any name legal, and keep C++ names clear of Lean's keywords.
        static const std::set<std::string> plain_clash = {
            "at",    "by",    "def",   "do",     "else",  "end",    "example", "false", "for",   "from",  "fun",
            "have",  "if",    "import", "in",    "instance", "let", "match",   "mut",   "namespace", "open", "return",
            "section", "show", "sorry", "structure", "then", "theorem", "true", "unless", "variable", "where", "with",
            "some",  "none",  "pure",  "infix",  "prefix", "macro", "syntax", "local", "universe", "notation", "try",
            "class", "deriving", "extends", "private", "protected", "axiom", "inductive", "mutual", "set_option", "Type",
            "Prop",  "Sort",  "calc",  "suffices", "nomatch", "nofun", "termination_by", "opaque", "abbrev", "using",
            "not",   "forall", "exists", "matches", "panic", "Auxid", "Cpp", "Option", "BitVec", "Bool", "Unit"};
        return plain_clash.count(s) ? "«" + s + "»" : s;
      }

      auto global_name(const NamedDecl *d) -> std::string
      {
        std::string out = "Cpp";
        SmallVector<StringRef, 8> parts;
        const std::string q = d->getQualifiedNameAsString();
        StringRef(q).split(parts, "::");
        for (const StringRef p : parts)
          out += "." + ident(p.str());
        return out;
      }

      auto claim(const NamedDecl *d) -> std::string
      {
        const std::string name = global_name(d);
        if (name.find('(') != std::string::npos)
          return fail(d->getLocation(), "a name in an unnamed namespace");
        if (!m_used_names.insert(name).second)
          return fail(d->getLocation(), "an overloaded name");
        return name;
      }

      auto local_name(const VarDecl *v) -> std::string
      {
        const auto it = m_vars.find(v);
        if (it != m_vars.end())
          return it->second;
        const std::string base = v->getNameAsString();
        std::string name = base;
        for (int i = 2; !m_locals.insert(name).second; ++i)
          name = base + "_" + std::to_string(i);
        return m_vars[v] = ident(name);
      }

      auto temp() -> std::string
      {
        std::string name;
        do
          name = "t" + std::to_string(++m_temp);
        while (!m_locals.insert(name).second);
        return name;
      }

      auto bind(Lines &out, const std::string &action) -> std::string
      {
        const std::string t = temp();
        out.push_back("let " + t + " ← " + action);
        return t;
      }

      static auto indent(Lines &to, const Lines &from) -> void
      {
        for (const auto &l : from)
          to.push_back("  " + l);
      }

      // ---- Types

      auto value_type(QualType t) -> QualType
      {
        return t.getNonReferenceType().getCanonicalType().getUnqualifiedType();
      }

      auto width(QualType t) -> unsigned
      {
        return static_cast<unsigned>(m_ctx.getIntWidth(value_type(t)));
      }

      auto is_int(QualType t) -> bool
      {
        t = value_type(t);
        return !t->isBooleanType() && (t->isIntegerType() || t->isEnumeralType());
      }

      auto is_signed(QualType t) -> bool
      {
        t = value_type(t);
        if (const auto *e = t->getAsCanonical<EnumType>())
          t = e->getDecl()->getDefinition() ? e->getDecl()->getDefinition()->getIntegerType() : t;
        return t->isSignedIntegerType();
      }

      auto optional_arg(QualType t) -> std::optional<QualType>
      {
        const auto *r = dyn_cast_or_null<ClassTemplateSpecializationDecl>(value_type(t)->getAsCXXRecordDecl());
        if (!r || !r->isInStdNamespace() || r->getName() != "optional")
          return std::nullopt;
        return r->getTemplateArgs()[0].getAsType();
      }

      auto type(QualType t, SourceLocation loc) -> std::string
      {
        if (t->isReferenceType() && !t->getPointeeType().isConstQualified())
          return fail(loc, "a mutable reference");
        t = value_type(t);
        if (t->isVoidType())
          return "Unit";
        if (t->isBooleanType())
          return "Bool";
        if (is_int(t))
          return "(BitVec " + std::to_string(width(t)) + ")";
        if (const auto arg = optional_arg(t))
          return "(Option " + type(*arg, loc) + ")";
        const CXXRecordDecl *r = t->getAsCXXRecordDecl();
        if (r && r->getDefinition())
          return structure(r->getDefinition(), loc);
        return fail(loc, "the type '" + t.getAsString(m_ctx.getPrintingPolicy()) + "'");
      }

      auto structure(const CXXRecordDecl *r, SourceLocation loc) -> std::string
      {
        const auto it = m_done.find(r);
        if (it != m_done.end())
          return it->second;
        if (r->isInStdNamespace() || !r->isAggregate() || r->getNumBases() != 0 || r->isUnion() ||
            isa<ClassTemplateSpecializationDecl>(r) || r->field_empty())
          return fail(loc, "the class '" + r->getQualifiedNameAsString() + "', which is not a plain struct,");
        // Code the compiler runs by itself, such as a destructor, would silently be missing from the Lean version.
        if (!r->hasTrivialDestructor() || !r->isTriviallyCopyable())
          return fail(loc, "the class '" + r->getQualifiedNameAsString() + "', which runs code when copied or destroyed,");
        std::string body;
        for (const FieldDecl *f : r->fields())
        {
          if (f->isMutable() || f->getType().isVolatileQualified() || f->isBitField() || f->getType()->isReferenceType() || f->isAnonymousStructOrUnion())
            return fail(f->getLocation(), "this field");
          body += "  " + ident(f->getNameAsString()) + " : " + type(f->getType(), f->getLocation()) + "\n";
        }
        const std::string name = claim(r);
        m_types += "structure " + name + " where\n" + body + "  deriving Repr, DecidableEq\n\n";
        return m_done[r] = name;
      }

      // ---- Expressions. Each returns a Lean term, after adding any lines it needs before it.

      auto literal(const llvm::APInt &v) -> std::string
      {
        SmallString<32> s;
        v.toStringUnsigned(s);
        return s.str().str() + "#" + std::to_string(v.getBitWidth());
      }

      // A value that Clang computed. Nothing if it has no simple form in Lean.
      auto constant(const APValue &v, QualType t) -> std::optional<std::string>
      {
        t = value_type(t);
        if (v.isInt())
          return t->isBooleanType() ? (v.getInt() != 0 ? "true" : "false") : literal(v.getInt());
        const CXXRecordDecl *r = t->getAsCXXRecordDecl();
        if (!v.isStruct() || !r || v.getStructNumBases() != 0)
          return std::nullopt;
        std::string fields;
        for (const FieldDecl *f : r->fields())
        {
          const auto one = constant(v.getStructField(f->getFieldIndex()), f->getType());
          if (!one)
            return std::nullopt;
          fields += (fields.empty() ? "" : ", ") + ident(f->getNameAsString()) + " := " + *one;
        }
        return "{ " + fields + " }";
      }

      auto convert(const std::string &v, QualType from, QualType to) -> std::string
      {
        const unsigned a = width(from);
        const unsigned b = width(to);
        if (a == b)
          return v;
        if (b < a)
          return "(BitVec.setWidth " + std::to_string(b) + " " + v + ")";
        return std::string(is_signed(from) ? "(BitVec.signExtend " : "(BitVec.setWidth ") + std::to_string(b) + " " + v + ")";
      }

      auto arithmetic(BinaryOperatorKind op, const std::string &a, const std::string &b, QualType t, Lines &out,
                      SourceLocation loc) -> std::string
      {
        const bool s = is_signed(t);
        const auto pure = [&](const char *o) { return "(" + a + " " + o + " " + b + ")"; };
        const auto act = [&](const char *f) { return bind(out, std::string("Auxid.") + f + " " + a + " " + b); };
        switch (op)
        {
        case BO_Add:
          return s ? act("addS") : pure("+");
        case BO_Sub:
          return s ? act("subS") : pure("-");
        case BO_Mul:
          return s ? act("mulS") : pure("*");
        case BO_Div:
          return act(s ? "divS" : "divU");
        case BO_Rem:
          return act(s ? "remS" : "remU");
        case BO_Shl:
          return act("shl");
        case BO_Shr:
          return act(s ? "shrS" : "shrU");
        case BO_And:
          return pure("&&&");
        case BO_Or:
          return pure("|||");
        case BO_Xor:
          return pure("^^^");
        default:
          return fail(loc, "this operator");
        }
      }

      auto compare(const BinaryOperator *e, Lines &out) -> std::string
      {
        const QualType t = e->getLHS()->getType();
        const std::string a = expr(e->getLHS(), out);
        const std::string b = expr(e->getRHS(), out);
        if (!is_int(t) && !t->isBooleanType())
          return fail(e->getExprLoc(), "this comparison");
        const std::string p = is_signed(t) ? "BitVec.s" : "BitVec.u";
        switch (e->getOpcode())
        {
        case BO_EQ:
          return "(" + a + " == " + b + ")";
        case BO_NE:
          return "(" + a + " != " + b + ")";
        case BO_LT:
          return "(" + p + "lt " + a + " " + b + ")";
        case BO_LE:
          return "(" + p + "le " + a + " " + b + ")";
        case BO_GT:
          return "(" + p + "lt " + b + " " + a + ")";
        case BO_GE:
          return "(" + p + "le " + b + " " + a + ")";
        default:
          return fail(e->getExprLoc(), "this comparison");
        }
      }

      // `if c then a else b`, where either side may be able to panic.
      auto choose(const std::string &c, Lines a_lines, const std::string &a, Lines b_lines, const std::string &b,
                  Lines &out) -> std::string
      {
        if (a_lines.empty() && b_lines.empty())
          return "(if " + c + " then " + a + " else " + b + ")";
        const std::string t = temp();
        a_lines.push_back("pure " + a);
        b_lines.push_back("pure " + b);
        out.push_back("let " + t + " ← if " + c + " then do");
        for (const auto &l : a_lines)
          out.push_back("    " + l);
        out.push_back("  else do");
        for (const auto &l : b_lines)
          out.push_back("    " + l);
        return t;
      }

      auto expr(const Expr *e, Lines &out) -> std::string;
      auto call(const FunctionDecl *f, ArrayRef<const Expr *> args, Lines &out, SourceLocation loc) -> std::string;

      // ---- Statements

      auto assign(const Expr *target, const std::string &value, Lines &out) -> void;
      auto effect(const Expr *e, Lines &out) -> bool;

      auto declare(const VarDecl *v, Lines &out) -> bool
      {
        if (!v)
          return true;
        const std::string t = type(v->getType(), v->getLocation());
        if (!v->getInit() || v->isStaticLocal())
        {
          fail(v->getLocation(), "this variable");
          return false;
        }
        const std::string value = expr(v->getInit(), out);
        out.push_back("let " + local_name(v) + " : " + t + " := " + value);
        return true;
      }

      auto sequence(std::vector<const Stmt *> rest, Lines &out) -> void;
      auto condition(const Lines &pre, const std::string &c, const Lines &yes, const Lines &no, Lines &out) -> void;
      auto switch_statement(const SwitchStmt *s, const std::vector<const Stmt *> &rest, Lines &out) -> void;
      auto loop_function(const Stmt *s) -> const Loop *;
      auto loop_statement(const Stmt *s, const std::vector<const Stmt *> &rest, Lines &out) -> void;

      // The variables a loop changes, as one value.
      auto pack(const Loop &loop) -> std::string
      {
        std::string fields;
        for (const VarDecl *v : loop.state)
          fields += (fields.empty() ? " " : ", ") + m_vars[v] + " := " + m_vars[v];
        return "({" + fields + " } : " + loop.name + ".State)";
      }

      auto unpack(const Loop &loop, const std::string &state, Lines &out) -> void
      {
        for (const VarDecl *v : loop.state)
          out.push_back("let " + m_vars[v] + " := " + state + "." + m_vars[v]);
      }
    };

    auto Emitter::expr(const Expr *e, Lines &out) -> std::string
    {
      e = e->IgnoreParens();
      const auto loc = e->getExprLoc();

      // Constants, including named ones.
      if (!e->isValueDependent() && (is_int(e->getType()) || e->getType()->isBooleanType()))
      {
        Expr::EvalResult v;
        if (e->EvaluateAsRValue(v, m_ctx) && !v.HasSideEffects && !v.HasUndefinedBehavior && v.Val.isInt())
          return e->getType()->isBooleanType() ? (v.Val.getInt().getBoolValue() ? "true" : "false")
                                               : literal(v.Val.getInt());
      }

      if (const auto *c = dyn_cast<FullExpr>(e))
        return expr(c->getSubExpr(), out);
      if (const auto *c = dyn_cast<MaterializeTemporaryExpr>(e))
        return expr(c->getSubExpr(), out);
      if (const auto *c = dyn_cast<CXXBindTemporaryExpr>(e))
        return expr(c->getSubExpr(), out);

      if (const auto *c = dyn_cast<DeclRefExpr>(e))
      {
        const auto *v = dyn_cast<VarDecl>(c->getDecl());
        if (v && m_vars.count(v))
          return m_vars[v];
        return fail(loc, "'" + c->getDecl()->getNameAsString() + "'");
      }

      if (const auto *c = dyn_cast<CastExpr>(e))
      {
        const Expr *sub = c->getSubExpr();
        switch (c->getCastKind())
        {
        case CK_LValueToRValue:
        case CK_NoOp:
        case CK_ConstructorConversion:
        case CK_UserDefinedConversion:
        case CK_UncheckedDerivedToBase:
        case CK_DerivedToBase:
          return expr(sub, out);
        case CK_IntegralCast: {
          const std::string v = expr(sub, out);
          if (sub->getType()->isBooleanType())
            return "(Auxid.ofBool " + std::to_string(width(c->getType())) + " " + v + ")";
          return convert(v, sub->getType(), c->getType());
        }
        case CK_IntegralToBoolean:
          return "(" + expr(sub, out) + " != " + literal(llvm::APInt(width(sub->getType()), 0)) + ")";
        default:
          return fail(loc, std::string("this conversion (") + c->getCastKindName() + ")");
        }
      }

      if (const auto *c = dyn_cast<UnaryOperator>(e))
      {
        if (c->isIncrementDecrementOp())
          return fail(loc, "++ or -- inside an expression");
        const std::string v = expr(c->getSubExpr(), out);
        switch (c->getOpcode())
        {
        case UO_Plus:
          return v;
        case UO_LNot:
          return "(!" + v + ")";
        case UO_Not:
          return "(~~~" + v + ")";
        case UO_Minus:
          return is_signed(c->getType()) ? bind(out, "Auxid.negS " + v) : "(-" + v + ")";
        default:
          return fail(loc, "this operator");
        }
      }

      if (const auto *c = dyn_cast<BinaryOperator>(e))
      {
        if (c->isAssignmentOp() || c->getOpcode() == BO_Comma)
          return fail(loc, "an assignment inside an expression");
        if (c->isLogicalOp())
        {
          const bool is_and = c->getOpcode() == BO_LAnd;
          const std::string a = expr(c->getLHS(), out);
          Lines lines;
          const std::string b = expr(c->getRHS(), lines);
          if (lines.empty())
            return "(" + a + (is_and ? " && " : " || ") + b + ")";
          return is_and ? choose(a, lines, b, {}, "false", out) : choose(a, {}, "true", lines, b, out);
        }
        if (c->isComparisonOp())
          return compare(c, out);
        if (!is_int(c->getType()))
          return fail(loc, "this arithmetic");
        const std::string a = expr(c->getLHS(), out);
        const std::string b = expr(c->getRHS(), out);
        return arithmetic(c->getOpcode(), a, b, c->getType(), out, loc);
      }

      if (const auto *c = dyn_cast<ConditionalOperator>(e))
      {
        const std::string cond = expr(c->getCond(), out);
        Lines a_lines;
        Lines b_lines;
        const std::string a = expr(c->getTrueExpr(), a_lines);
        const std::string b = expr(c->getFalseExpr(), b_lines);
        return choose(cond, a_lines, a, b_lines, b, out);
      }

      if (const auto *c = dyn_cast<MemberExpr>(e))
      {
        const auto *f = dyn_cast<FieldDecl>(c->getMemberDecl());
        if (!f)
          return fail(loc, "this member");
        const std::string base = expr(c->getBase(), out);
        type(m_ctx.getCanonicalTagType(f->getParent()), loc);
        return "(" + base + ")." + ident(f->getNameAsString());
      }

      if (const auto *c = dyn_cast<InitListExpr>(e))
      {
        if (c->isSyntacticForm() && c->getSemanticForm())
          c = c->getSemanticForm();
        if (c->getType()->isScalarType())
          return c->getNumInits() == 1 ? expr(c->getInit(0), out) : fail(loc, "this initializer");
        const CXXRecordDecl *r = c->getType()->getAsCXXRecordDecl();
        if (c->isTransparent())
          return expr(c->getInit(0), out);
        const std::string name = type(c->getType(), loc);
        std::string fields;
        unsigned i = 0;
        for (const FieldDecl *f : r->fields())
          fields += (i ? ", " : "") + ident(f->getNameAsString()) + " := " + expr(c->getInit(i), out), ++i;
        return "({ " + fields + " } : " + name + ")";
      }
      if (const auto *c = dyn_cast<ImplicitValueInitExpr>(e); c && c->getType()->isBooleanType())
        return "false";
      if (const auto *c = dyn_cast<CXXDefaultInitExpr>(e))
        return expr(c->getExpr(), out);

      if (const auto *c = dyn_cast<CXXConstructExpr>(e))
      {
        const std::string t = type(c->getType(), loc);
        const CXXConstructorDecl *ctor = c->getConstructor();
        if (ctor->isCopyOrMoveConstructor() && c->getNumArgs() == 1)
          return expr(c->getArg(0), out);
        if (const auto inner = optional_arg(c->getType()))
        {
          const Expr *arg = c->getNumArgs() ? c->getArg(0) : nullptr;
          const CXXRecordDecl *from = arg ? value_type(arg->getType())->getAsCXXRecordDecl() : nullptr;
          if (!arg || (from && from->getName() == "nullopt_t"))
            return "(none : " + t + ")";
          if (m_ctx.hasSameType(value_type(arg->getType()), value_type(*inner)) && c->getNumArgs() == 1)
            return "(some " + expr(arg, out) + " : " + t + ")";
        }
        return fail(loc, "this constructor");
      }

      if (const auto *c = dyn_cast<CXXOperatorCallExpr>(e))
      {
        if (optional_arg(c->getArg(0)->IgnoreParenImpCasts()->getType()) &&
            (c->getOperator() == OO_Star || c->getOperator() == OO_Arrow) && c->getNumArgs() == 1)
          return bind(out, "Auxid.unwrap " + expr(c->getArg(0), out));
        return fail(loc, "this operator");
      }
      if (const auto *c = dyn_cast<CXXMemberCallExpr>(e))
      {
        const Expr *object = c->getImplicitObjectArgument();
        const auto *m = c->getMethodDecl();
        if (m && optional_arg(object->IgnoreParenImpCasts()->getType()))
        {
          const bool conversion = isa<CXXConversionDecl>(m);
          const std::string name = conversion ? "" : m->getNameAsString();
          if (conversion || name == "has_value")
            return expr(object, out) + ".isSome";
          if (name == "value")
            return bind(out, "Auxid.unwrap " + expr(object, out));
        }
        return fail(loc, "a method call");
      }
      if (const auto *c = dyn_cast<CallExpr>(e))
      {
        const FunctionDecl *f = c->getDirectCallee();
        if (!f)
          return fail(loc, "this call");
        return call(f, ArrayRef<const Expr *>(c->getArgs(), c->getNumArgs()), out, loc);
      }
      return fail(loc, std::string("this expression (") + e->getStmtClassName() + ")");
    }

    auto Emitter::call(const FunctionDecl *f, ArrayRef<const Expr *> args, Lines &out, SourceLocation loc) -> std::string
    {
      const FunctionDecl *def = nullptr;
      if (!f->isDefined(def))
        return fail(loc, "a call to '" + f->getQualifiedNameAsString() + "', whose body is not visible here,");
      if (m_active.count(def->getCanonicalDecl()))
        return fail(loc, "recursion");
      if (!m_done.count(def->getCanonicalDecl()))
      {
        // Translate the callee first, with its own names.
        auto vars = std::move(m_vars);
        auto locals = std::move(m_locals);
        const int temps = m_temp;
        const size_t size = m_size;
        const bool returns = m_returns_value;
        const auto name = m_name;
        const auto result = m_result;
        const auto frame = std::move(m_frame);
        const int loops = m_loop_count;
        const bool ok = emit(def);
        m_name = name;
        m_result = result;
        m_frame = frame;
        m_loop_count = loops;
        m_vars = std::move(vars);
        m_locals = std::move(locals);
        m_temp = temps;
        m_size = size;
        m_returns_value = returns;
        if (!ok)
        {
          m_ok = false;
          return "sorry";
        }
      }
      std::string s = m_done[def->getCanonicalDecl()];
      for (const Expr *a : args)
        s += " " + expr(a, out);
      return bind(out, s);
    }

    auto Emitter::assign(const Expr *target, const std::string &value, Lines &out) -> void
    {
      target = target->IgnoreParens();
      if (const auto *d = dyn_cast<DeclRefExpr>(target))
        if (const auto *v = dyn_cast<VarDecl>(d->getDecl()); v && m_vars.count(v) && !v->getType()->isReferenceType())
        {
          if (m_frame.fixed.count(v))
          {
            fail(target->getExprLoc(), "this assignment inside a loop");
            return;
          }
          out.push_back("let " + m_vars[v] + " := " + value);
          return;
        }
      if (const auto *m = dyn_cast<MemberExpr>(target); m && !m->isArrow() && isa<FieldDecl>(m->getMemberDecl()))
      {
        const std::string base = expr(m->getBase(), out);
        const std::string t = type(m->getBase()->getType(), target->getExprLoc());
        assign(m->getBase(), "({ " + base + " with " + ident(m->getMemberDecl()->getNameAsString()) + " := " + value + " } : " + t + ")", out);
        return;
      }
      fail(target->getExprLoc(), "this assignment");
    }

    // Statements that change something. Returns false if `e` is not one.
    auto Emitter::effect(const Expr *e, Lines &out) -> bool
    {
      e = e->IgnoreParens();
      if (const auto *c = dyn_cast<FullExpr>(e))
        return effect(c->getSubExpr(), out);
      if (const auto *c = dyn_cast<BinaryOperator>(e); c && c->getOpcode() == BO_Comma)
      {
        for (const Expr *side : {c->getLHS(), c->getRHS()})
          if (!effect(side, out))
            expr(side, out); // Kept, because it may panic.
        return true;
      }
      if (const auto *u = dyn_cast<UnaryOperator>(e); u && u->isIncrementDecrementOp())
      {
        const Expr *x = u->getSubExpr();
        if (!is_int(x->getType()))
          return false;
        // Computed as int when the type is narrower, then converted back.
        const QualType t = value_type(x->getType());
        const QualType wide = m_ctx.isPromotableIntegerType(t) ? m_ctx.getPromotedIntegerType(t) : t;
        const std::string old = convert(expr(x, out), t, wide);
        const std::string sum = arithmetic(u->isIncrementOp() ? BO_Add : BO_Sub, old,
                                           literal(llvm::APInt(width(wide), 1)), wide, out, e->getExprLoc());
        assign(x, convert(sum, wide, t), out);
        return true;
      }
      const auto *b = dyn_cast<BinaryOperator>(e);
      if (!b || !b->isAssignmentOp())
      {
        if (const auto *op = dyn_cast<CXXOperatorCallExpr>(e);
            op && op->getOperator() == OO_Equal && op->getDirectCallee() && !op->getDirectCallee()->isUserProvided())
        {
          const std::string v = expr(op->getArg(1), out);
          assign(op->getArg(0), v, out);
          return true;
        }
        return false;
      }
      std::string v = expr(b->getRHS(), out);
      if (const auto *c = dyn_cast<CompoundAssignOperator>(b))
      {
        const QualType t = value_type(c->getLHS()->getType());
        const QualType wide = value_type(c->getComputationLHSType());
        if (!is_int(t) || !is_int(wide))
        {
          fail(e->getExprLoc(), "this assignment");
          return true;
        }
        const std::string old = convert(expr(c->getLHS(), out), t, wide);
        v = arithmetic(BinaryOperator::getOpForCompoundAssignment(c->getOpcode()), old, v,
                       value_type(c->getComputationResultType()), out, e->getExprLoc());
        v = convert(v, value_type(c->getComputationResultType()), t);
      }
      assign(b->getLHS(), v, out);
      return true;
    }

    auto Emitter::condition(const Lines &pre, const std::string &c, const Lines &yes, const Lines &no, Lines &out) -> void
    {
      out.insert(out.end(), pre.begin(), pre.end());
      out.push_back("if " + c + " then do");
      indent(out, yes);
      out.push_back("else do");
      indent(out, no);
    }

    // Translates `rest`, which runs to the end of the function, or of the loop body. When a branch does not return, what follows it
    // is translated inside each branch, so no state has to be merged.
    auto Emitter::sequence(std::vector<const Stmt *> rest, Lines &out) -> void
    {
      size_t at = 0;
      while (m_ok && at < rest.size())
      {
        if (++m_size > 4000)
        {
          fail(rest[at]->getBeginLoc(), "a function with this many paths");
          return;
        }
        const Stmt *s = rest[at++];
        const auto after = [&](const Stmt *first) {
          std::vector<const Stmt *> v;
          if (first)
            v.push_back(first);
          v.insert(v.end(), rest.begin() + static_cast<long>(at), rest.end());
          return v;
        };

        if (!s || isa<NullStmt>(s) || spec_kind(s) != Spec::None)
          continue;
        if (const auto *a = dyn_cast<AttributedStmt>(s))
        {
          if (reason_in(a->getAttrs(), m_unit.ctx.getSourceManager()))
          {
            fail(s->getBeginLoc(), "a trusted block");
            return;
          }
          return sequence(after(a->getSubStmt()), out);
        }
        if (const auto *c = dyn_cast<CompoundStmt>(s))
        {
          std::vector<const Stmt *> v(c->body_begin(), c->body_end());
          v.insert(v.end(), rest.begin() + static_cast<long>(at), rest.end());
          return sequence(std::move(v), out);
        }
        if (const auto *r = dyn_cast<ReturnStmt>(s))
        {
          const std::string v = r->getRetValue() ? expr(r->getRetValue(), out) : std::string("()");
          out.push_back("pure " + (m_frame.give ? m_frame.give(v) : v));
          return;
        }
        if (isa<ContinueStmt>(s) && m_frame.leave)
          return m_frame.end(out);
        if (isa<BreakStmt>(s) && m_frame.leave)
          return m_frame.leave(out);
        if (isa<ForStmt, WhileStmt, DoStmt>(s))
          return loop_statement(s, after(nullptr), out);
        if (const auto *d = dyn_cast<DeclStmt>(s))
        {
          for (const Decl *x : d->decls())
          {
            const auto *v = dyn_cast<VarDecl>(x);
            if (v && !declare(v, out))
              return;
          }
          continue;
        }
        if (const auto *i = dyn_cast<IfStmt>(s))
        {
          if (i->getInit() || i->getConditionVariable())
          {
            fail(s->getBeginLoc(), "an if with a declaration");
            return;
          }
          if (i->isConstexpr())
          {
            const auto taken = i->getNondiscardedCase(m_ctx);
            return sequence(after(taken ? *taken : nullptr), out);
          }
          const std::string c = expr(i->getCond(), out);
          Lines yes;
          Lines no;
          sequence(after(i->getThen()), yes);
          sequence(after(i->getElse()), no);
          condition({}, c, yes, no, out);
          return;
        }
        if (const auto *w = dyn_cast<SwitchStmt>(s))
          return switch_statement(w, after(nullptr), out);
        if (const auto *e = dyn_cast<Expr>(s))
        {
          if (!effect(e, out))
            expr(e, out); // Kept, because it may panic.
          continue;
        }
        fail(s->getBeginLoc(), std::string("this statement (") + s->getStmtClassName() + ")");
        return;
      }
      if (m_frame.end)
        return m_frame.end(out);
      // Falling off the end is undefined when a value was promised.
      out.push_back(m_returns_value ? "Auxid.Exec.panic" : "pure ()");
    }

    // True when `s` has a `break` that belongs to something around `s`.
    auto has_break(const Stmt *s) -> bool
    {
      if (!s || isa<ForStmt, WhileStmt, DoStmt, CXXForRangeStmt, SwitchStmt, LambdaExpr>(s))
        return false;
      if (isa<BreakStmt>(s))
        return true;
      return std::any_of(s->child_begin(), s->child_end(), [](const Stmt *c) { return has_break(c); });
    }

    // Translates one round of a loop to a function of its own, so that proofs can talk about it.
    auto Emitter::loop_function(const Stmt *s) -> const Loop *
    {
      // The code after an `if` is translated once per branch, but one definition is enough.
      if (const auto it = m_loops.find(s); it != m_loops.end())
        return &it->second;

      struct Uses : RecursiveASTVisitor<Uses>
      {
        std::set<const VarDecl *> inside;
        std::set<const VarDecl *> changed;
        std::vector<const VarDecl *> mentioned;
        bool returns = false;
        auto change(const Expr *e) -> void
        {
          e = e->IgnoreParenImpCasts();
          while (const auto *m = dyn_cast<MemberExpr>(e))
            e = m->getBase()->IgnoreParenImpCasts();
          if (const auto *d = dyn_cast<DeclRefExpr>(e))
            if (const auto *v = dyn_cast<VarDecl>(d->getDecl()))
              changed.insert(v);
        }
        auto VisitVarDecl(VarDecl *v) -> bool
        {
          inside.insert(v);
          return true;
        }
        auto VisitDeclRefExpr(DeclRefExpr *e) -> bool
        {
          if (const auto *v = dyn_cast<VarDecl>(e->getDecl());
              v && std::find(mentioned.begin(), mentioned.end(), v) == mentioned.end())
            mentioned.push_back(v);
          return true;
        }
        auto VisitBinaryOperator(BinaryOperator *e) -> bool
        {
          if (e->isAssignmentOp())
            change(e->getLHS());
          return true;
        }
        auto VisitUnaryOperator(UnaryOperator *e) -> bool
        {
          if (e->isIncrementDecrementOp())
            change(e->getSubExpr());
          return true;
        }
        auto VisitCXXOperatorCallExpr(CXXOperatorCallExpr *e) -> bool
        {
          if (e->isAssignmentOp())
            change(e->getArg(0));
          return true;
        }
        auto VisitReturnStmt(ReturnStmt *) -> bool
        {
          returns = true;
          return true;
        }
      } uses;

      const Expr *condition = nullptr;
      const Stmt *body = nullptr;
      const Expr *next = nullptr;
      bool declares = false;
      if (const auto *f = dyn_cast<ForStmt>(s))
        condition = f->getCond(), body = f->getBody(), next = f->getInc(), declares = f->getConditionVariable();
      else if (const auto *w = dyn_cast<WhileStmt>(s))
        condition = w->getCond(), body = w->getBody(), declares = w->getConditionVariable();
      else if (const auto *d = dyn_cast<DoStmt>(s))
        condition = d->getCond(), body = d->getBody();
      if (declares)
      {
        fail(s->getBeginLoc(), "a loop that declares a variable in its condition");
        return nullptr;
      }
      // Not the first part of a for: it runs once, before the loop.
      for (const Stmt *part : {static_cast<const Stmt *>(condition), body, static_cast<const Stmt *>(next)})
        uses.TraverseStmt(const_cast<Stmt *>(part));

      Loop loop;
      loop.name = m_name + ".loop" + std::to_string(++m_loop_count);
      loop.returns = uses.returns;
      Frame frame;
      std::string fields;
      std::string params;
      for (const VarDecl *v : uses.mentioned)
      {
        if (uses.inside.count(v) || !m_vars.count(v))
          continue;
        const std::string t = type(v->getType(), v->getLocation());
        if (uses.changed.count(v))
        {
          loop.state.push_back(v);
          fields += "  " + m_vars[v] + " : " + t + "\n";
        }
        else
        {
          loop.given.push_back(v);
          frame.fixed.insert(v);
          params += " (" + m_vars[v] + " : " + t + ")";
        }
      }
      const std::string state_type = loop.name + ".State";
      const std::string result = loop.returns ? "(Auxid.Exit " + state_type + " " + m_result + ")" : state_type;

      const auto stop = [this, loop](Lines &out) {
        const std::string now = pack(loop);
        out.push_back("pure (.stop " + (loop.returns ? "(.left " + now + ")" : now) + ")");
      };
      const auto go_on = [this, loop](Lines &out) { out.push_back("pure (.next " + pack(loop) + ")"); };
      // `if` the condition holds, `yes`, and otherwise the loop is over.
      const auto test = [this, condition, stop](Lines &out, const std::function<void(Lines &)> &yes) {
        const std::string c = condition ? expr(condition, out) : "true";
        if (c == "true")
          return yes(out);
        Lines a;
        Lines b;
        yes(a);
        stop(b);
        this->condition({}, c, a, b, out);
      };
      const bool body_first = isa<DoStmt>(s);
      frame.leave = stop;
      frame.give = [](const std::string &v) { return "(.stop (.returned " + v + "))"; };
      frame.end = [this, body_first, next, test, go_on](Lines &out) {
        if (next && !effect(next, out))
          expr(next, out);
        if (body_first)
          test(out, go_on);
        else
          go_on(out);
      };

      std::string state;
      for (int i = 1; !m_locals.insert(state = i == 1 ? "state" : "state_" + std::to_string(i)).second; ++i)
      {
      }
      Lines lines;
      unpack(loop, state, lines);
      const Frame outer = std::exchange(m_frame, frame);
      const auto run = [&](Lines &out) { sequence({body}, out); };
      if (body_first)
        run(lines);
      else
        test(lines, run);
      m_frame = outer;

      m_functions += "/-- What a loop in " + m_name.substr(4) + " changes. -/\n" +
                     "structure " + state_type + " where\n" + fields + "  deriving Repr, DecidableEq\n\n";
      m_functions += "/-- One round of that loop. -/\ndef " + loop.name + params + " (" + state + " : " + state_type +
                     ") : Auxid.Exec (Auxid.Step " + state_type + " " + result + ") := do\n";
      for (const auto &l : lines)
        m_functions += "  " + l + "\n";
      m_functions += "\n";
      return &(m_loops[s] = loop);
    }

    auto Emitter::loop_statement(const Stmt *s, const std::vector<const Stmt *> &rest, Lines &out) -> void
    {
      if (const auto *f = dyn_cast<ForStmt>(s); f && f->getInit())
      {
        if (const auto *d = dyn_cast<DeclStmt>(f->getInit()))
        {
          for (const Decl *x : d->decls())
            if (!declare(dyn_cast<VarDecl>(x), out))
              return;
        }
        else if (const auto *e = cast<Expr>(f->getInit()); !effect(e, out))
          expr(e, out);
      }
      if (!m_ok)
        return;
      const Loop *found = loop_function(s);
      if (!found || !m_ok)
        return;
      const Loop loop = *found;
      std::string run = "Auxid.loop (" + loop.name;
      for (const VarDecl *v : loop.given)
        run += " " + m_vars[v];
      run += ") " + pack(loop);
      if (!loop.returns)
      {
        unpack(loop, bind(out, run), out);
        return sequence(rest, out);
      }
      const std::string t = temp();
      out.push_back("match ← " + run + " with");
      out.push_back("| .returned " + t + " => pure " + (m_frame.give ? m_frame.give(t) : t));
      out.push_back("| .left " + t + " => do");
      Lines after;
      unpack(loop, t, after);
      sequence(rest, after);
      indent(out, after);
    }

    auto Emitter::switch_statement(const SwitchStmt *s, const std::vector<const Stmt *> &rest, Lines &out) -> void
    {
      const auto *body = dyn_cast<CompoundStmt>(s->getBody());
      if (!body || s->getInit() || s->getConditionVariable() || !is_int(s->getCond()->getType()))
      {
        fail(s->getBeginLoc(), "this switch");
        return;
      }
      const std::string value = expr(s->getCond(), out);

      struct Group
      {
        std::vector<const CaseStmt *> labels;
        bool is_default = false;
        size_t start = 0; // Where it enters the flat list of statements.
      };
      std::vector<Group> groups;
      std::vector<const Stmt *> flat;
      for (const Stmt *c : body->body())
      {
        if (isa<SwitchCase>(c))
          groups.push_back({{}, false, flat.size()});
        while (const auto *label = dyn_cast<SwitchCase>(c))
        {
          if (const auto *k = dyn_cast<CaseStmt>(label))
            groups.back().labels.push_back(k);
          else
            groups.back().is_default = true;
          c = label->getSubStmt();
        }
        flat.push_back(c);
      }

      // The statements a label runs: up to a break, falling through later labels.
      const auto run = [&](size_t start) {
        std::vector<const Stmt *> v;
        for (size_t i = start; i < flat.size(); ++i)
        {
          const Stmt *c = flat[i];
          if (isa<BreakStmt>(c))
            break;
          if (const auto *block = dyn_cast<CompoundStmt>(c);
              block && !block->body_empty() && isa<BreakStmt>(block->body_back()))
          {
            v.insert(v.end(), block->body_begin(), block->body_end() - 1);
            break;
          }
          v.push_back(c);
          if (isa<ReturnStmt>(c))
            break;
        }
        // Any other break would be taken for one that leaves a loop around the switch.
        for (const Stmt *c : v)
          if (has_break(c))
            fail(s->getBeginLoc(), "a switch with a break that is not at the end of a case");
        v.insert(v.end(), rest.begin(), rest.end());
        return v;
      };

      Lines otherwise;
      const auto def = std::find_if(groups.begin(), groups.end(), [](const Group &g) { return g.is_default; });
      sequence(def == groups.end() ? rest : run(def->start), otherwise);

      // Built from the last case outwards.
      for (auto g = groups.rbegin(); g != groups.rend(); ++g)
      {
        if (g->is_default || g->labels.empty())
          continue;
        std::string c;
        for (const CaseStmt *k : g->labels)
        {
          if (k->getRHS())
            fail(k->getBeginLoc(), "a case range");
          Lines none;
          c += (c.empty() ? "" : " || ") + ("(" + value + " == " + expr(k->getLHS(), none) + ")");
        }
        Lines yes;
        sequence(run(g->start), yes);
        Lines whole;
        condition({}, "(" + c + ")", yes, otherwise, whole);
        otherwise = std::move(whole);
      }
      out.insert(out.end(), otherwise.begin(), otherwise.end());
    }

    auto Emitter::emit(const FunctionDecl *f) -> bool
    {
      const FunctionDecl *key = f->getCanonicalDecl();
      if (m_done.count(key))
        return true;
      const auto loc = f->getLocation();
      if (m_unit.profile_of(f) != Profile::Strict || trusted_reason(f))
      {
        fail(loc, "'" + f->getNameAsString() + "', which is not Strict,");
        return false;
      }
      const auto &sm = m_ctx.getSourceManager();
      if (!sm.isWrittenInMainFile(sm.getExpansionLoc(loc)))
      {
        fail(loc, "'" + f->getNameAsString() + "', which is defined in a header,");
        return false;
      }
      if (isa<CXXMethodDecl>(f) || f->isTemplateInstantiation() || !f->getBody())
      {
        fail(loc, "a method or a template");
        return false;
      }

      m_active.insert(key);
      m_vars.clear();
      m_locals.clear();
      m_temp = 0;
      m_size = 0;
      const bool was_ok = m_ok;
      m_ok = true;
      m_returns_value = !f->getReturnType()->isVoidType();
      m_frame = {};
      m_loop_count = 0;

      const std::string name = claim(f);
      m_name = name;
      std::string params;
      std::string args;
      for (const ParmVarDecl *p : f->parameters())
      {
        const std::string n = p->getNameAsString().empty() ? temp() : local_name(p);
        m_vars[p] = n;
        params += " (" + n + " : " + type(p->getType(), p->getLocation()) + ")";
        args += " " + n;
      }
      const std::string result = type(f->getReturnType(), loc);
      m_result = result;
      const auto define = [&](const std::string &head, const Lines &lines) {
        std::string s = head + " := do\n";
        for (const auto &l : lines)
          s += "  " + l + "\n";
        return s + "\n";
      };

      const auto *body = cast<CompoundStmt>(f->getBody());
      const auto vars = m_vars;
      const auto locals = m_locals;
      Lines lines;
      sequence({body}, lines);
      m_functions += "/-- " + f->getQualifiedNameAsString() + " -/\n" +
                     define("def " + name + params + " : Auxid.Exec " + result, lines);

      if (m_ok && is_proven(f))
      {
        // What must hold before, and what must hold after.
        for (const Spec kind : {Spec::Requires, Spec::Ensures})
        {
          Lines spec;
          const std::string res = "result";
          m_vars = vars;
          m_locals = locals;
          m_locals.insert(res);
          for (const Stmt *s : body->body())
          {
            if (spec_kind(s) != kind)
              continue;
            const VarDecl *r = nullptr;
            const Expr *c = spec_condition(m_unit, f, s, r);
            if (!c)
            {
              fail(s->getBeginLoc(), "this specification");
              break;
            }
            if (r)
              m_vars[r] = res;
            const std::string v = expr(c, spec);
            spec.push_back("if !" + v + " then pure false else do");
          }
          spec.push_back("pure true");
          m_specs += define("def " + name + (kind == Spec::Requires ? ".Requires" + params : ".Ensures" + params + " (" + res + " : " + result + ")") +
                                " : Auxid.Exec Bool",
                            spec);
        }
        m_specs += "/-- What must be proven: whenever the requirements hold, the function finishes without a panic,\n"
                   "and its result is as promised. -/\n";
        m_specs += "def " + name + ".Spec : Prop :=\n  ";
        if (!params.empty())
          m_specs += "∀" + params + ",\n    ";
        m_specs += name + ".Requires" + args + " = .ok true →\n    ∃ result, " + name + args + " = .ok result ∧ " + name +
                   ".Ensures" + args + " result = .ok true\n\n";
        possible(f, body, name, params, args);
        names.push_back(name);
      }
      m_active.erase(key);
      const bool ok = m_ok;
      m_ok = m_ok && was_ok;
      m_done[key] = name;
      return ok;
    }

    // Requirements that no value satisfies would prove anything, so there is a second statement: some value does.
    auto Emitter::possible(const FunctionDecl *f, const CompoundStmt *body, const std::string &name,
                           const std::string &params, const std::string &args) -> void
    {
      std::vector<const Stmt *> specs;
      for (const Stmt *s : body->body())
        if (spec_kind(s) == Spec::Requires)
          specs.push_back(s);
      if (specs.empty() || !m_ok)
        return;
      std::vector<std::string> values;
      const auto found = find_accepted(m_unit, f, specs);
      for (size_t i = 0; found && i < found->size(); ++i)
        if (const auto v = constant((*found)[i], f->getParamDecl(static_cast<unsigned>(i))->getType()))
          values.push_back(*v);
      const bool all = found && values.size() == found->size();

      m_specs += "/-- What must be true too: the requirements can hold. Otherwise `Spec` would say nothing. -/\n";
      m_specs += "def " + name + ".Possible : Prop :=\n  " + (params.empty() ? "" : "∃" + params + ", ") + name +
                 ".Requires" + args + " = .ok true\n\n";
      std::string list;
      for (const auto &v : values)
        list += v + ", ";
      // Lean cannot simply run a loop, so that needs a proof by hand.
      if (all && m_functions.find("Auxid.loop") == std::string::npos)
        m_specs += "/-- The validator found values for which they do. -/\ntheorem " + name + ".possible : " + name +
                   ".Possible := by\n  unfold " + name + ".Possible\n  exact " +
                   (values.empty() ? "by decide" : "⟨" + list + "by decide⟩") + "\n\n";
      else
      {
        m_specs += "-- `" + name + ".possible : " + name + ".Possible` has to be proven in the .proof.lean file, because ";
        m_specs += all ? "there is a loop. These values work: " + (values.empty() ? "" : list.substr(0, list.size() - 2))
                       : "the validator found no values for which it is true.";
        m_specs += "\n\n";
      }
    }

    auto Emitter::text(const std::string &source) const -> std::string
    {
      return "/-\nGenerated by auxid-validator from " + source +
             ". Do not edit.\n\nEach `Spec` below needs a theorem named `proof` next to it, in the .proof.lean file.\n-/\n"
             "import Auxid\n\nset_option linter.unusedVariables false\n\n" +
             m_types + m_functions + m_specs;
    }
  } // namespace

  auto emit_unit(Unit &unit) -> void
  {
    struct Collect : RecursiveASTVisitor<Collect>
    {
      Unit *unit;
      std::vector<const FunctionDecl *> found;
      auto VisitFunctionDecl(FunctionDecl *f) -> bool
      {
        const auto &sm = unit->ctx.getSourceManager();
        if (f->doesThisDeclarationHaveABody() && sm.isWrittenInMainFile(sm.getExpansionLoc(f->getLocation())) &&
            !f->isDependentContext() && is_proven(f))
          found.push_back(f);
        return true;
      }
    } collect;
    collect.unit = &unit;
    collect.TraverseDecl(unit.ctx.getTranslationUnitDecl());
    if (collect.found.empty())
      return;

    Emitter emitter(unit);
    for (const FunctionDecl *f : collect.found)
      emitter.emit(f);
    const auto &sm = unit.ctx.getSourceManager();
    const auto file = sm.getFileEntryRefForID(sm.getMainFileID());
    if (!file)
      return;
    const std::string path = file->getName().str();
    unit.results.lean[path] = emitter.text(file_name(path));
    unit.results.lean_names[path] = emitter.names;
  }
} // namespace av
