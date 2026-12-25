// auxid-validator: finds lists that crash the program when they are freed.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// In `struct Node { std::unique_ptr<Node> next; };`, the destructor of a node calls that of the next one. So a list
// with 100000 nodes needs as many calls inside each other, and uses up the stack. No function in the code calls itself.
// A tree has two or more such members, and is seldom that deep, so only a class with one is reported.

#include "common.hpp"

using namespace clang;

namespace av
{
  namespace
  {
    auto is_one_of(const ClassTemplateSpecializationDecl *s, std::initializer_list<StringRef> names) -> bool
    {
      return s->getIdentifier() && llvm::is_contained(names, s->getName());
    }

    // The class that a smart pointer owns, also inside an optional. `single` is false for containers.
    auto owned_class(QualType type, bool &single) -> const CXXRecordDecl *
    {
      for (int steps = 0; steps < 4; ++steps)
      {
        const auto *s = dyn_cast_or_null<ClassTemplateSpecializationDecl>(type->getAsCXXRecordDecl());
        if (!s || s->getTemplateArgs().size() == 0 || s->getTemplateArgs()[0].getKind() != TemplateArgument::Type)
          return nullptr;
        type = s->getTemplateArgs()[0].getAsType();
        if (is_one_of(s, {"unique_ptr", "shared_ptr", "Arc", "Rc"}))
        {
          const CXXRecordDecl *r = type->getAsCXXRecordDecl();
          return r ? r->getCanonicalDecl() : nullptr;
        }
        if (!is_one_of(s, {"optional", "Option"}))
          single = false;
        if (const CXXRecordDecl *r = type->getAsCXXRecordDecl(); r && !isa<ClassTemplateSpecializationDecl>(r))
          return single ? nullptr : r->getCanonicalDecl();
      }
      return nullptr;
    }
  } // namespace

  auto check_chains(Unit &unit, ArrayRef<const CXXRecordDecl *> classes) -> void
  {
    std::vector<const FieldDecl *> chains;
    std::set<const CXXRecordDecl *> freed; // Something that owns one has a destructor, which may use a loop.
    for (const CXXRecordDecl *r : classes)
    {
      const CXXDestructorDecl *d = r->getDestructor();
      const bool frees = d && d->isUserProvided();
      const FieldDecl *next = nullptr;
      unsigned own = 0;
      for (const FieldDecl *f : r->fields())
      {
        bool single = true;
        const CXXRecordDecl *to = owned_class(f->getType(), single);
        if (to && frees)
          freed.insert(to);
        if (to != r->getCanonicalDecl())
          continue;
        own += single ? 1 : 2;
        next = f;
      }
      if (own == 1)
        chains.push_back(next);
    }
    std::set<SourceLocation> seen; // Of a template, every use has its own class.
    for (const FieldDecl *next : chains)
      if (freed.count(cast<CXXRecordDecl>(next->getParent()->getCanonicalDecl())) == 0 &&
          seen.insert(next->getLocation()).second)
        unit.warning(next->getLocation(), "recursion",
                     "each '" + next->getParent()->getNameAsString() +
                         "' frees the next one in its destructor, so a long list uses up the stack when it is freed. "
                         "Keep the items in a Vec, or free them in a loop, in the destructor of the class that has the "
                         "list");
  }
} // namespace av
