// auxid-validator: finds destructors that read globals which may already be destroyed.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// When a program ends, its globals are destroyed one after the other, and across files nobody knows the order. So
// what the destructor of one of them does must not read another, unless that one is surely destroyed later. Here every
// file writes down which globals it has, and what each function calls and reads. Then every path from the end of a
// global is followed through the whole program. Trusted code is not followed, because it says why it is right.

#include "link.hpp"

#include <clang/AST/Mangle.h>
#include <clang/AST/RecursiveASTVisitor.h>

using namespace clang;

namespace av
{
  namespace
  {
    // Fills one ExitNode with what some code calls, reads and destroys.
    class Collector : public RecursiveASTVisitor<Collector>
    {
  public:
      explicit Collector(Unit &unit)
          : m_unit(unit), m_mangler(names_for(unit.ctx)), m_object(unit.results.objects.at(unit.results.object).id),
            m_exits(unit.results.exits[m_object])
      {
      }

      auto shouldVisitImplicitCode() const -> bool
      {
        return true;
      }

      auto TraverseAttributedStmt(AttributedStmt *s) -> bool
      {
        return reason_in(s->getAttrs(), m_unit.ctx.getSourceManager()) ||
               RecursiveASTVisitor::TraverseAttributedStmt(s);
      }

      auto TraverseVarDecl(VarDecl *v) -> bool
      {
        if (!v->hasGlobalStorage())
          destroy(v->getType());
        return trusted_reason(v) || RecursiveASTVisitor::TraverseVarDecl(v);
      }

      auto VisitDeclRefExpr(DeclRefExpr *e) -> bool
      {
        const auto *part = dyn_cast<BindingDecl>(e->getDecl()); // Of `auto [a, b] = x`, which is one variable.
        use(part && part->getDecomposedDecl() ? part->getDecomposedDecl() : e->getDecl(), e->getExprLoc());
        return true;
      }

      auto VisitMemberExpr(MemberExpr *e) -> bool
      {
        use(e->getMemberDecl(), e->getExprLoc());
        return true;
      }

      auto VisitCXXConstructExpr(CXXConstructExpr *e) -> bool
      {
        call(e->getConstructor(), e->getExprLoc());
        destroy(e->getType());
        return true;
      }

      auto VisitCXXBindTemporaryExpr(CXXBindTemporaryExpr *e) -> bool
      {
        destroy(e->getType());
        return true;
      }

      auto VisitCXXDeleteExpr(CXXDeleteExpr *e) -> bool
      {
        destroy(e->getDestroyedType());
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

      auto VisitCallExpr(CallExpr *e) -> bool
      {
        if (!e->getDirectCallee() && !isa<CXXPseudoDestructorExpr>(e->getCallee()->IgnoreParens()))
          m_node->unknown.insert(place(e->getExprLoc()));
        return true;
      }

      // Everything that is queued on the way is looked at too.
      auto function(const FunctionDecl *f) -> void
      {
        m_todo.push_back(f);
        drain();
      }

      // Calls through a base class can end up in every class that is derived from it.
      auto record(const CXXRecordDecl *r) -> void
      {
        for (const CXXMethodDecl *m : r->methods())
          for (const CXXMethodDecl *from : m->overridden_methods())
            fill(m_exits.nodes[name(from)], [&] {
              if (isa<CXXDestructorDecl>(m))
                destroy(m_unit.ctx.getCanonicalTagType(r));
              else
                call(m, m->getLocation());
            });
      }

      auto global(const VarDecl *v) -> void
      {
        if (!is_destroyed(v))
          return;
        const Place at = place(v->getLocation());
        ExitGlobal g;
        g.name = v->getNameAsString();
        g.file = at.first;
        g.line = at.second;
        g.order = m_order++;
        g.thread = v->getTLSKind() != VarDecl::TLS_None;
        g.ordered =
            !v->isStaticLocal() && !v->isInline() && !g.thread && v->getTemplateSpecializationKind() == TSK_Undeclared;
        ExitNode node;
        fill(node, [&] { destroy(v->getType().getNonReferenceType()); });
        g.next = std::move(node.next);
        m_exits.globals[name(v)] = std::move(g);
        drain();
      }

  private:
      using Place = std::pair<std::string, unsigned>;

      Unit &m_unit;
      std::unique_ptr<MangleContext> m_mangler;
      unsigned m_object;
      Exits &m_exits;
      ExitNode *m_node = nullptr;
      unsigned m_order = 0;
      std::vector<const FunctionDecl *> m_todo;
      std::set<const Decl *> m_seen;
      std::set<const CXXRecordDecl *> m_destroyed; // In this node.

      auto drain() -> void
      {
        while (!m_todo.empty())
        {
          const FunctionDecl *next = m_todo.back();
          m_todo.pop_back();
          const FunctionDecl *def = nullptr;
          if (!next->isDefined(def) || def->isDependentContext() || def->isFromASTFile() || trusted(def) ||
              m_unit.profile_of(def) != Profile::Strict || !m_seen.insert(def->getCanonicalDecl()).second)
            continue;
          fill(m_exits.nodes[name(def)], [&] {
            if (const auto *c = dyn_cast<CXXConstructorDecl>(def))
              for (const CXXCtorInitializer *i : c->inits())
                TraverseStmt(i->getInit());
            TraverseStmt(def->getBody());
          });
        }
      }

      template<typename Body> auto fill(ExitNode &node, Body body) -> void
      {
        ExitNode *const before = std::exchange(m_node, &node);
        auto destroyed = std::exchange(m_destroyed, {});
        body();
        m_node = before;
        m_destroyed = std::move(destroyed);
      }

      auto place(SourceLocation loc) const -> Place
      {
        const auto &sm = m_unit.ctx.getSourceManager();
        const PresumedLoc p = sm.getPresumedLoc(sm.getExpansionLoc(loc));
        return p.isValid() ? Place(p.getFilename(), p.getLine()) : Place();
      }

      // The same in every file if others can see it, and otherwise only in this one.
      auto name(const NamedDecl *d) -> std::string
      {
        const auto *m = dyn_cast<CXXMethodDecl>(d);
        if (d->isExternallyVisible() && !(m && m->getParent()->isLambda()) &&
            !d->getDeclContext()->isDependentContext())
          return symbol_name(d, *m_mangler);
        return "#" + std::to_string(m_object) + ":" +
               llvm::utohexstr(reinterpret_cast<uintptr_t>(d->getCanonicalDecl()));
      }

      static auto trusted(const FunctionDecl *f) -> bool
      {
        const FunctionDecl *from = f->getTemplateInstantiationPattern();
        return trusted_reason(f) || (from && trusted_reason(from));
      }

      // Whether something happens to it when the program or its thread ends.
      auto is_destroyed(const VarDecl *v) const -> bool
      {
        if (v->getType()->isDependentType())
          return false;
        // Clang also leaves out the destruction of others if it does nothing, but another compiler may not.
        if (!v->getType()->isReferenceType())
          return (v->isConstexpr() ? v->needsDestruction(m_unit.ctx) : v->getType().isDestructedType()) !=
                 QualType::DK_none;
        // A reference can be the only name of an object that was made for it.
        const Expr *init = v->getAnyInitializer();
        const auto *m = init ? dyn_cast<MaterializeTemporaryExpr>(init->IgnoreImplicit()) : nullptr;
        return m && m->getType().isDestructedType() != QualType::DK_none;
      }

      auto use(const ValueDecl *d, SourceLocation loc) -> void
      {
        if (const auto *f = dyn_cast<FunctionDecl>(d))
          return call(f, loc);
        const auto *v = dyn_cast<VarDecl>(d);
        if (!v || !v->hasGlobalStorage() || m_unit.profile_of(v) == Profile::System)
          return;
        if (is_destroyed(v))
        {
          auto &read = m_node->reads[name(v)];
          read.name = v->getNameAsString();
          read.places.insert(place(loc));
          return;
        }
        // Such as a view of another global.
        if (v->getType()->isArithmeticType() || v->getType()->isEnumeralType())
          return;
        const std::string key = "global " + name(v);
        m_node->next.insert(key);
        const VarDecl *with = nullptr;
        if (const Expr *init = v->getAnyInitializer(with); init && m_seen.insert(v->getCanonicalDecl()).second)
          fill(m_exits.nodes[key], [&] { TraverseStmt(const_cast<Expr *>(init)); });
      }

      auto call(const FunctionDecl *f, SourceLocation loc) -> void
      {
        if (isa<CXXDestructorDecl>(f))
          return destroy(m_unit.ctx.getCanonicalTagType(cast<CXXDestructorDecl>(f)->getParent()));
        if (m_unit.profile_of(f) == Profile::System)
        {
          static const std::set<std::string> wrappers = {"function", "move_only_function", "copyable_function",
                                                         "function_ref", "packaged_task"};
          if (const auto *m = dyn_cast<CXXMethodDecl>(f);
              m && m->getOverloadedOperator() == OO_Call && wrappers.count(std_class_name(m->getParent())))
            m_node->unknown.insert(place(loc));
          return;
        }
        m_node->next.insert(name(f));
        m_todo.push_back(f);
      }

      auto destroy(QualType t) -> void
      {
        const CXXRecordDecl *r =
            t.isNull() || t->isDependentType() ? nullptr : t->getBaseElementTypeUnsafe()->getAsCXXRecordDecl();
        r = r ? r->getDefinition() : nullptr;
        if (!r || r->hasTrivialDestructor() || !m_destroyed.insert(r).second)
          return;
        if (m_unit.profile_of(r) == Profile::System)
        {
          for (const QualType a : type_arguments(r)) // What it holds.
            destroy(a);
          return;
        }
        if (const CXXDestructorDecl *d = r->getDestructor(); d && (d->isUserProvided() || d->isVirtual()))
        {
          m_node->next.insert(name(d));
          m_todo.push_back(d);
        }
        for (const FieldDecl *f : r->fields())
          destroy(f->getType());
        for (const CXXBaseSpecifier &b : r->bases())
          destroy(b.getType());
      }
    };

    class Finder : public RecursiveASTVisitor<Finder>
    {
  public:
      explicit Finder(Unit &unit) : m_unit(unit), m_collector(unit)
      {
      }

      auto shouldVisitTemplateInstantiations() const -> bool
      {
        return true;
      }

      auto TraverseDecl(Decl *d) -> bool
      {
        return !d || !is_ours(m_unit, d) || RecursiveASTVisitor::TraverseDecl(d);
      }

      auto VisitFunctionDecl(FunctionDecl *f) -> bool
      {
        if (f->doesThisDeclarationHaveABody())
          m_collector.function(f);
        return true;
      }

      auto VisitVarDecl(VarDecl *v) -> bool
      {
        if (v->hasGlobalStorage() && !v->getDeclContext()->isDependentContext() && !v->getDescribedVarTemplate() &&
            v->isThisDeclarationADefinition() == VarDecl::Definition)
          m_collector.global(v);
        return true;
      }

      auto VisitCXXRecordDecl(CXXRecordDecl *r) -> bool
      {
        if (r->isThisDeclarationADefinition() && !r->isDependentContext() && !r->isInvalidDecl())
          m_collector.record(r);
        return true;
      }

  private:
      Unit &m_unit;
      Collector m_collector;
    };
  } // namespace

  auto record_exits(Unit &unit) -> void
  {
    Finder(unit).TraverseDecl(unit.ctx.getTranslationUnitDecl());
  }

  auto check_exits(const Results &results, const std::set<unsigned> &objects) -> std::vector<Diagnostic>
  {
    std::map<std::string, std::vector<const ExitNode *>> nodes;
    std::map<std::string, std::vector<std::pair<unsigned, const ExitGlobal *>>> globals;
    for (const unsigned o : objects)
      if (const auto it = results.exits.find(o); it != results.exits.end())
      {
        for (const auto &[name, node] : it->second.nodes)
          nodes[name].push_back(&node);
        for (const auto &[name, g] : it->second.globals)
          globals[name].emplace_back(o, &g);
      }

    // Whether `read` surely still exists while `end` is destroyed. They are destroyed in the opposite order of their
    // definitions, but only within one file.
    const auto lives = [&](const std::string &read, unsigned object, const ExitGlobal &end) {
      const auto it = globals.find(read);
      if (it == globals.end() || it->second.size() != 1)
        return false;
      const auto &[o, g] = it->second.front();
      if (end.thread)
        return !g->thread; // Those of a thread go first.
      return end.ordered && g->ordered && o == object && g->order < end.order;
    };

    std::vector<Diagnostic> out;
    std::set<std::pair<std::string, unsigned>> reported;
    for (const auto &[_, all] : globals)
      for (const auto &[object, end] : all)
      {
        const auto report = [&](const std::pair<std::string, unsigned> &at, const std::string &text) -> Diagnostic * {
          if (!reported.insert(at).second)
            return nullptr;
          out.push_back({at.first, at.second, 1, true, "destroyed-global", text, {}});
          out.back().notes.push_back({end->file, end->line, "'" + end->name + "' is defined here"});
          return &out.back();
        };
        std::set<std::string> seen;
        std::vector<std::string> todo(end->next.begin(), end->next.end());
        while (!todo.empty())
        {
          const std::string name = std::move(todo.back());
          todo.pop_back();
          const auto it = nodes.find(name);
          if (it == nodes.end() || !seen.insert(name).second)
            continue;
          for (const ExitNode *n : it->second)
          {
            todo.insert(todo.end(), n->next.begin(), n->next.end());
            for (const auto &[key, read] : n->reads)
              if (!lives(key, object, *end))
                for (const auto &at : read.places)
                  if (Diagnostic *d = report(at, "'" + read.name +
                                                     "' may already be destroyed when this reads it, because "
                                                     "it also runs when '" +
                                                     end->name + "' is destroyed"))
                    if (const auto g = globals.find(key); g != globals.end())
                      d->notes.push_back({g->second.front().second->file, g->second.front().second->line,
                                          "'" + read.name + "' is defined here"});
            const bool others = std::any_of(globals.begin(), globals.end(), [&](const auto &g) {
              return !lives(g.first, object, *end) && g.second.front().second != end;
            });
            for (const auto &at : n->unknown)
              if (others)
                report(at, "this calls something that is only known while the program runs. It also runs when '" +
                               end->name + "' is destroyed, so it may read globals that are already destroyed");
          }
        }
      }
    return out;
  }
} // namespace av
