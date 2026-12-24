// auxid-validator: whether code follows the rules of the Rigid C++ contract that are not about borrows.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#include "common.hpp"
#include "system.hpp"

#include <clang/AST/RecursiveASTVisitor.h>

#include <algorithm>

using namespace clang;

namespace av
{
  namespace
  {
    // Looks at the code as it was written, so templates are read once and not per instantiation.
    class Reader : public RecursiveASTVisitor<Reader>
    {
  public:
      explicit Reader(Unit &unit) : m_unit(unit)
      {
      }

      auto TraverseDecl(Decl *d) -> bool
      {
        return !d || !is_ours(m_unit, d) || RecursiveASTVisitor::TraverseDecl(d);
      }

      auto VisitFunctionDecl(FunctionDecl *f) -> bool
      {
        const auto *m = dyn_cast<CXXMethodDecl>(f);
        if (f->doesThisDeclarationHaveABody())
          m_unit.source(f->getLocation());
        if (f->isImplicit() || f->isDefaulted() || isa<CXXConstructorDecl>(f) || isa<CXXDestructorDecl>(f) ||
            isa<CXXConversionDecl>(f) || isa<CXXDeductionGuideDecl>(f) || (m && m->getParent()->isLambda()))
          return true;
        if (f->isExternC())
          return true; // C has no other way to write it, and may share the header.
        const auto *type = f->getType()->getAs<FunctionProtoType>();
        if (type && !type->hasTrailingReturn())
          add(f->getLocation(), "trailing-return", "'" + f->getNameAsString() + "' has no trailing return type");
        return true;
      }

      auto VisitCXXNewExpr(CXXNewExpr *e) -> bool
      {
        const FunctionDecl *op = e->getOperatorNew();
        const bool placement = op ? op->isReservedGlobalPlacementOperator() : e->getNumPlacementArgs() > 0;
        if (!placement && !(op && isa<CXXMethodDecl>(op)))
          add(e->getBeginLoc(), "global-new", "allocates with the global new");
        return true;
      }

      auto VisitCXXDeleteExpr(CXXDeleteExpr *e) -> bool
      {
        if (const FunctionDecl *op = e->getOperatorDelete(); !op || !isa<CXXMethodDecl>(op))
          add(e->getBeginLoc(), "global-new", "frees with the global delete");
        return true;
      }

      auto VisitCXXThrowExpr(CXXThrowExpr *e) -> bool
      {
        add(e->getBeginLoc(), "exceptions", "throws an exception");
        return true;
      }

      auto VisitCXXTryStmt(CXXTryStmt *s) -> bool
      {
        add(s->getBeginLoc(), "exceptions", "catches exceptions");
        return true;
      }

      auto VisitCXXDynamicCastExpr(CXXDynamicCastExpr *e) -> bool
      {
        add(e->getBeginLoc(), "rtti", "uses dynamic_cast");
        return true;
      }

      auto VisitCXXTypeidExpr(CXXTypeidExpr *e) -> bool
      {
        add(e->getBeginLoc(), "rtti", "uses typeid");
        return true;
      }

      auto VisitSwitchStmt(SwitchStmt *s) -> bool
      {
        if (m_unit.profile_of(s->getBeginLoc()) != Profile::Strict)
          return true; // Only a rule of Strict.
        const auto *e = s->getCond()->IgnoreParenImpCasts()->getType()->getAs<EnumType>();
        if (!e || m_unit.profile_of(e->getDecl()) == Profile::System)
          return true;
        for (const SwitchCase *c = s->getSwitchCaseList(); c; c = c->getNextSwitchCase())
          if (isa<DefaultStmt>(c))
            add(c->getBeginLoc(), "switch-default", "a default hides new values of the enum");
        return true;
      }

      auto add(SourceLocation loc, const char *rule, std::string text) -> void
      {
        if (loc.isValid() && m_unit.profile_of(loc) != Profile::System)
          m_unit.breach(loc, rule, std::move(text));
      }

  private:
      Unit &m_unit;
    };

    struct Kind
    {
      const char *rule;
      const char *one;
      const char *many;
    };

    constexpr Kind KINDS[] = {
        {"trailing-return", "function without a trailing return type", "functions without a trailing return type"},
        {"global-new", "use of the global new or delete", "uses of the global new or delete"},
        {"exceptions", "place that needs exceptions off", "places that need exceptions off"},
        {"rtti", "place that needs RTTI off", "places that need RTTI off"},
        {"iostream", "include of <iostream>", "includes of <iostream>"},
        {"switch-default", "default label in a switch over an enum", "default labels in a switch over an enum"},
    };
  } // namespace

  auto check_compliance(Unit &unit) -> void
  {
    const auto &sm = unit.ctx.getSourceManager();
    const SourceLocation main = sm.getLocForStartOfFile(sm.getMainFileID());
    unit.source(main);
    Reader reader(unit);
    reader.TraverseDecl(unit.ctx.getTranslationUnitDecl());
    if (unit.ctx.getLangOpts().CXXExceptions)
      reader.add(main, "exceptions", "this file is compiled with exceptions on. Use -fno-exceptions");
    if (unit.ctx.getLangOpts().RTTI)
      reader.add(main, "rtti", "this file is compiled with RTTI on. Use -fno-rtti");
    for (unsigned i = 0; i < sm.local_sloc_entry_size(); ++i)
    {
      const auto &entry = sm.getLocalSLocEntry(i);
      if (!entry.isFile() || !entry.getFile().getContentCache().OrigEntry)
        continue;
      const StringRef path = entry.getFile().getContentCache().OrigEntry->getName();
      if (file_name(path) == "iostream")
        reader.add(entry.getFile().getIncludeLoc(), "iostream", "includes <iostream>");
    }
  }

  auto summarize(Results &results, const Options &options) -> void
  {
    const auto add = [&](const std::string &file, const char *rule, std::string text, const std::set<Spot> &places) {
      Diagnostic d{file, 1, 1, options.compliance == Compliance::Error, rule, std::move(text), {}};
      for (const Spot &p : places)
        d.notes.push_back({file, p.line, p.text});
      results.diagnostics.push_back(std::move(d));
    };
    for (const auto &[file, seen] : results.sources)
    {
      if (options.compliance != Compliance::Off && !seen.breaches.empty())
      {
        std::string text;
        std::set<Spot> places;
        for (const Kind &k : KINDS)
          if (const auto it = seen.breaches.find(k.rule); it != seen.breaches.end())
          {
            text += (text.empty() ? "" : ", ") + std::to_string(it->second.size()) + " " +
                    (it->second.size() == 1 ? k.one : k.many);
            places.insert(it->second.begin(), it->second.end());
          }
        add(file, "not-compliant", "this file isn't Rigid C++ compliant, so some checks may be skipped: " + text,
            places);
      }
      if (seen.profile != Profile::Legacy && seen.profile != Profile::Standard)
        continue;
      // Without this, a file that nobody looked at would seem to have passed.
      std::string text = "this file was not borrow checked, because ";
      text += seen.stated ? std::string("checking ") + profile_name(seen.profile) + " files is not built yet"
                          : "it has no AU_PROFILE. Write AU_PROFILE(strict), or pass --profile=strict";
      if (!seen.unmarked.empty())
        text += ". " + std::to_string(seen.unmarked.size()) +
                (seen.unmarked.size() == 1 ? " borrow in it has" : " borrows in it have") +
                " no lifetime marked yet, which borrow checking needs";
      add(file, "not-checked", std::move(text), seen.unmarked);
    }
  }
} // namespace av
