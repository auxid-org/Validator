// auxid-validator: finds the calls that can fail, for --failures.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// Memory runs out and files cannot be read, but hardly ever while tests run. So --failures compiles changed copies of
// the files, in which each such call can be made to fail:
//
//   p = malloc(n);        p = ([]{ ... au_validator_fails("a.cpp:7:malloc") ... }() ? nullptr : malloc(n));
//
// sanitize.cpp links that function into the program. The first run writes down which calls the tests reach.

#include "common.hpp"

#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Lex/Lexer.h>

using namespace clang;

namespace av
{
  namespace
  {
    // What a function returns when it fails, and what it leaves in errno.
    struct Fails
    {
      const char *result;
      const char *error;
    };

    auto fails_of(const FunctionDecl *f) -> std::optional<Fails>
    {
      constexpr Fails MEMORY{"nullptr", "ENOMEM"};
      constexpr Fails FILES{"nullptr", "EMFILE"};
      constexpr Fails MINUS{"-1", "EIO"};
      // Left out: those that also mean something else by it, such as fread at the end of a file, and those that have
      // to happen anyway, such as close.
      static const std::map<StringRef, Fails> all = {
          {"malloc", MEMORY},
          {"calloc", MEMORY},
          {"realloc", MEMORY},
          {"aligned_alloc", MEMORY},
          {"strdup", MEMORY},
          {"strndup", MEMORY},
          {"mmap", {"reinterpret_cast<void *>(-1)", "ENOMEM"}},
          {"posix_memalign", {"12", "ENOMEM"}},
          {"fopen", FILES},
          {"fdopen", FILES},
          {"tmpfile", FILES},
          {"popen", FILES},
          {"opendir", FILES},
          {"dlopen", {"nullptr", "0"}},
          {"open", {"-1", "EMFILE"}},
          {"openat", {"-1", "EMFILE"}},
          {"creat", {"-1", "EMFILE"}},
          {"socket", {"-1", "EMFILE"}},
          {"accept", {"-1", "EMFILE"}},
          {"pipe", {"-1", "EMFILE"}},
          {"dup", {"-1", "EMFILE"}},
          {"dup2", {"-1", "EMFILE"}},
          {"fork", {"-1", "EAGAIN"}},
          {"pthread_create", {"11", "EAGAIN"}}, // Any number but 0.
          {"read", MINUS},
          {"write", MINUS},
          {"pread", MINUS},
          {"pwrite", MINUS},
          {"recv", MINUS},
          {"send", MINUS},
          {"stat", MINUS},
          {"fstat", MINUS},
          {"lstat", MINUS},
          {"lseek", MINUS},
          {"ftruncate", {"-1", "ENOSPC"}},
          {"mkdir", {"-1", "ENOSPC"}},
          {"bind", {"-1", "EADDRINUSE"}},
          {"listen", {"-1", "EADDRINUSE"}},
          {"connect", {"-1", "ECONNREFUSED"}},
      };
      if (!f->isExternC() || !f->getIdentifier())
        return std::nullopt;
      if (const auto it = all.find(f->getName()); it != all.end())
        return it->second;
      // Other allocators say it with an attribute.
      if (f->hasAttr<RestrictAttr>() && f->getReturnType()->isVoidPointerType())
        return MEMORY;
      return std::nullopt;
    }

    class Finder : public RecursiveASTVisitor<Finder>
    {
  public:
      explicit Finder(Unit &unit) : m_unit(unit), m_sm(unit.ctx.getSourceManager())
      {
      }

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

      auto VisitCallExpr(CallExpr *e) -> bool
      {
        const FunctionDecl *f = e->getDirectCallee();
        if (const auto fails = f ? fails_of(f) : std::nullopt)
          wrap(e, f->getNameAsString(), *fails);
        return true;
      }

      auto VisitCXXNewExpr(CXXNewExpr *e) -> bool
      {
        const FunctionDecl *f = e->getOperatorNew();
        const auto *second = f && f->getNumParams() == 2 ? f->getParamDecl(1) : nullptr;
        const CXXRecordDecl *r = second ? second->getType().getNonReferenceType()->getAsCXXRecordDecl() : nullptr;
        if (r && r->isInStdNamespace() && r->getName() == "nothrow_t")
          wrap(e, "new (nothrow)", {"nullptr", "ENOMEM"});
        return true;
      }

  private:
      Unit &m_unit;
      const SourceManager &m_sm;

      auto wrap(const Expr *e, const std::string &name, const Fails &fails) -> void
      {
        const SourceLocation begin = e->getBeginLoc();
        const SourceLocation end = Lexer::getLocForEndOfToken(e->getEndLoc(), 0, m_sm, m_unit.ctx.getLangOpts());
        if (!begin.isFileID() || !end.isFileID() || begin.isInvalid() || end.isInvalid() ||
            m_sm.getFileID(begin) != m_sm.getFileID(end))
          return; // A macro made a part of it.
        PromisedFile *file = promised_file(m_unit, m_sm.getFileID(begin));
        if (!file)
          return;
        std::string site;
        for (const char c : m_unit.position(begin) + ":" + name)
          site += c == '\\' ? '/' : c == '"' ? '_' : c;
        // The name of the symbol is given, because a declaration in here belongs to the namespace or module around it.
        // Every line keeps its number, so all of this stands in one line.
        const std::string test =
            "([]() noexcept -> bool { extern int au_validator_fails(const char *, unsigned *, const "
            "char *) __asm__(\"au_validator_fails\"); static unsigned hits = 0; return "
            "au_validator_fails(\"" +
            site + "\", &hits, \"" + fails.error + "\") != 0; }() ? ";
        file->calls[m_sm.getFileOffset(begin)] = {0, test + fails.result + " : "};
        file->calls[m_sm.getFileOffset(end)] = {0, ")"};
      }
    };
  } // namespace

  auto find_failures(Unit &unit) -> void
  {
    Finder(unit).TraverseDecl(unit.ctx.getTranslationUnitDecl());
  }
} // namespace av
