// auxid-validator: compares the files of a program with each other.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// The borrow checker sees one file at a time and believes what a declaration says about code in another file. Here
// every file writes down what it declares, defines and assumes, under the name that the linker uses. Then the files
// that end up in one program are compared.

#include "link.hpp"
#include "system.hpp"

#include <clang/AST/Mangle.h>
#include <clang/AST/RecordLayout.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <llvm/Demangle/Demangle.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/Program.h>

#include <algorithm>
#include <filesystem>

using namespace clang;
namespace fs = std::filesystem;

namespace av
{
  // Names as Linux and macOS have them, on every system. Those of Windows also have the type of the result and more,
  // so files that disagree about it would not seem to be about the same function.
  auto names_for(ASTContext &ctx) -> std::unique_ptr<MangleContext>
  {
    return std::unique_ptr<MangleContext>(ItaniumMangleContext::create(ctx, ctx.getDiagnostics()));
  }

  auto symbol_name(const NamedDecl *d, MangleContext &mangler) -> std::string
  {
    GlobalDecl whole;
    if (const auto *c = dyn_cast<CXXConstructorDecl>(d))
      whole = GlobalDecl(c, Ctor_Complete);
    else if (const auto *c = dyn_cast<CXXDestructorDecl>(d))
      whole = GlobalDecl(c, Dtor_Complete);
    else if (const auto *f = dyn_cast<FunctionDecl>(d))
      whole = GlobalDecl(f);
    else
      whole = GlobalDecl(cast<VarDecl>(d));
    std::string name;
    llvm::raw_string_ostream out(name);
    if (mangler.shouldMangleDeclName(d))
      mangler.mangleName(whole, out);
    else
      out << d->getName();
    return name;
  }

  namespace
  {
    auto type_text(QualType t, const ASTContext &ctx) -> std::string
    {
      PrintingPolicy policy = ctx.getPrintingPolicy();
      policy.FullyQualifiedName = true;
      policy.PrintAsCanonical = true;
      return t.getCanonicalType().getAsString(policy);
    }

    class Recorder : public RecursiveASTVisitor<Recorder>
    {
  public:
      explicit Recorder(Unit &unit)
          : m_unit(unit), m_mangler(names_for(unit.ctx)), m_object(unit.results.objects.at(unit.results.object).id)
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
        // As in `T::~T() = default;`, which defines what other files only see declared.
        const bool defaulted = f->isDefaulted() && f->isOutOfLine();
        if (f->isImplicit() || (f->isDefaulted() && !defaulted) || f->isDeleted() || f->isMain() ||
            f->isDependentContext() || f->isConsteval() || isa<CXXDeductionGuideDecl>(f) || !f->isExternallyVisible() ||
            f->getBuiltinID() != 0)
          return true;
        if (const auto *m = dyn_cast<CXXMethodDecl>(f); m && m->getParent()->isLambda())
          return true;
        Symbol s = symbol(f, Symbol::Function, f->getQualifiedNameAsString());
        const FunctionDecl *from = f->getTemplateInstantiationPattern();
        s.trusted = trusted_reason(f).has_value() || (from && trusted_reason(from));
        s.defined = defaulted || f->doesThisDeclarationHaveABody();
        s.inside = f->doesThisDeclarationHaveABody() && has_trusted_code(m_unit, f);
        s.shared = f->isInlined() || f->isTemplateInstantiation();
        s.type = type_text(f->getType(), m_unit.ctx) + (f->isNoReturn() ? " that never returns" : "");
        s.type_id = name_of(m_unit.ctx.getFunctionTypeWithExceptionSpec(f->getType(), EST_None)) +
                    (f->isNoReturn() ? " noreturn" : "");
        // Whether these can throw is only worked out in files that need to know.
        if (!f->isTemplateInstantiation() && !isa<CXXDestructorDecl>(f))
          if (const auto *p = f->getType()->getAs<FunctionProtoType>();
              p && !isUnresolvedExceptionSpec(p->getExceptionSpecType()) && p->canThrow() == CT_Cannot)
            s.type_id += " noexcept";
        s.lifetimes = lifetimes_text(f);
        if (s.defined && s.shared)
          s.hash = const_cast<FunctionDecl *>(from && from->hasBody() ? from : f)->getODRHash();
        const bool pure = f->isPureVirtual();
        const std::string name = symbol_name(f, *m_mangler);
        if (!s.defined && !pure && !s.trusted && s.profile == Profile::Strict &&
            m_unit.origin_of(f->getLocation()) != Origin::Believed && f->isUsed() && !f->isDefined() &&
            !(from && from->isDefined()))
          use(name, f->getLocation());
        add(name, std::move(s));
        return true;
      }

      auto VisitVarDecl(VarDecl *v) -> bool
      {
        if (!v->hasGlobalStorage() || v->isStaticLocal() || v->getType()->isDependentType() ||
            v->getDeclContext()->isDependentContext() || v->getDescribedVarTemplate() || !v->isExternallyVisible())
          return true;
        Symbol s = symbol(v, Symbol::Global, v->getQualifiedNameAsString());
        s.trusted = trusted_reason(v).has_value();
        s.defined = v->isThisDeclarationADefinition() == VarDecl::Definition;
        s.shared = v->isInline();
        s.type = type_text(v->getType(), m_unit.ctx);
        s.type_id = name_of(v->getType());
        s.lifetimes = lifetimes_text(v);
        s.constant = s.defined &&
                     (!v->getAnyInitializer() || (!v->getInit()->isValueDependent() && v->hasConstantInitialization()));
        add(symbol_name(v, *m_mangler), std::move(s));
        return true;
      }

      auto VisitCXXRecordDecl(CXXRecordDecl *r) -> bool
      {
        if (!r->isThisDeclarationADefinition() || r->isImplicit() || r->isLambda() || r->isDependentContext() ||
            r->isInvalidDecl() || !r->isExternallyVisible() || !r->getIdentifier())
          return true;
        Symbol s = class_symbol(r);
        s.lifetimes = lifetimes_text(r);
        s.hash = pattern_of(r)->getODRHash();
        add(name_of(m_unit.ctx.getCanonicalTagType(r)), std::move(s));
        return true;
      }

      auto VisitEnumDecl(EnumDecl *e) -> bool
      {
        if (!e->isThisDeclarationADefinition() || e->getDeclContext()->isDependentContext() ||
            !e->isExternallyVisible() || !e->getIdentifier())
          return true;
        Symbol s = symbol(e, Symbol::Class, e->getQualifiedNameAsString());
        s.type = type_text(e->getIntegerType(), m_unit.ctx);
        for (const EnumConstantDecl *c : e->enumerators())
          s.type += "; " + c->getNameAsString() + " = " + llvm::toString(c->getInitVal(), 10);
        s.type_id = s.type;
        s.defined = s.shared = true;
        add(name_of(m_unit.ctx.getCanonicalTagType(e)), std::move(s));
        return true;
      }

      // Strict relies on the members of such a class, so every file has to see the same ones. Its functions may differ.
      auto foreign(const CXXRecordDecl *r) -> void
      {
        if (!r || !r->hasDefinition() || !m_foreign.insert(r->getDefinition()).second || !r->isExternallyVisible() ||
            !r->getIdentifier())
          return;
        r = r->getDefinition();
        Symbol s = class_symbol(r);
        s.profile = Profile::Trusted;
        add(name_of(m_unit.ctx.getCanonicalTagType(r)), std::move(s));
        for (const CXXBaseSpecifier &b : r->bases())
          foreign(b.getType()->getAsCXXRecordDecl());
        for (const FieldDecl *f : r->fields())
          foreign(m_unit.ctx.getBaseElementType(f->getType())->getAsCXXRecordDecl());
      }

  private:
      Unit &m_unit;
      std::unique_ptr<MangleContext> m_mangler;
      unsigned m_object;
      std::set<const CXXRecordDecl *> m_foreign;

      auto class_symbol(const CXXRecordDecl *r) -> Symbol
      {
        Symbol s = symbol(r, Symbol::Class, r->getQualifiedNameAsString());
        const ASTRecordLayout &layout = m_unit.ctx.getASTRecordLayout(r);
        s.type = std::to_string(layout.getSize().getQuantity()) + " bytes, aligned to " +
                 std::to_string(layout.getAlignment().getQuantity());
        s.type_id = s.type;
        for (const CXXBaseSpecifier &b : r->bases())
        {
          s.type +=
              std::string("; ") + (b.isVirtual() ? "virtual " : "") + "base " + type_text(b.getType(), m_unit.ctx);
          s.type_id += (b.isVirtual() ? ";virtual " : ";") + name_of(b.getType());
        }
        for (const FieldDecl *f : r->fields())
        {
          s.type += "; " + type_text(f->getType(), m_unit.ctx) + " " + f->getNameAsString();
          s.type_id += ";" + f->getNameAsString() + " " + name_of(f->getType()) + " " +
                       std::to_string(layout.getFieldOffset(f->getFieldIndex()));
        }
        s.defined = s.shared = true;
        return s;
      }

      auto symbol(const Decl *d, Symbol::Kind kind, std::string name) -> Symbol
      {
        const auto &sm = m_unit.ctx.getSourceManager();
        const PresumedLoc p = sm.getPresumedLoc(sm.getExpansionLoc(d->getLocation()));
        Symbol s;
        s.kind = kind;
        s.name = std::move(name);
        s.file = p.isValid() ? p.getFilename() : "";
        s.line = p.isValid() ? p.getLine() : 0;
        s.profile = m_unit.profile_of(d);
        return s;
      }

      auto name_of(QualType t) -> std::string
      {
        std::string name;
        llvm::raw_string_ostream out(name);
        m_mangler->mangleCanonicalTypeName(t.getCanonicalType(), out);
        return name;
      }

      auto use(const std::string &name, SourceLocation loc) -> void
      {
        m_unit.use_elsewhere(name, loc);
      }

      auto add(const std::string &name, Symbol s) -> void
      {
        if (!name.empty())
          m_unit.results.symbols[name][std::move(s)].insert(m_object);
      }
    };

    struct Program
    {
      std::string name;
      std::set<unsigned> objects;
      std::vector<std::string> unchecked; // C++ files that are linked too.
      bool whole = true;                  // Not just a library.
    };

    auto absolute(const std::string &dir, StringRef path) -> std::string
    {
      const fs::path p = path.str();
      return (p.is_absolute() ? p : fs::path(dir) / p).lexically_normal().string();
    }

    // What Ninja links together. It is only asked, so nothing is built and nothing in the directory changes.
    auto ask_ninja(const std::string &dir, const std::string &log) -> std::map<std::string, std::vector<std::string>>
    {
      std::map<std::string, std::vector<std::string>> links;
      const auto ninja = llvm::sys::findProgramByName("ninja");
      if (dir.empty() || !fs::exists(fs::path(dir) / "build.ninja") || !ninja)
        return links;
      const auto ask = [&](std::vector<std::string> args) -> std::string {
        args.insert(args.begin(), {"ninja", "-C", dir, "-t"});
        const std::vector<StringRef> refs(args.begin(), args.end());
        av::start_log(log);
        if (llvm::sys::ExecuteAndWait(*ninja, refs, std::nullopt, {StringRef(), StringRef(log), StringRef()}) != 0)
          return "";
        const auto text = llvm::MemoryBuffer::getFile(log);
        return text ? (*text)->getBuffer().str() : "";
      };
      const std::string targets = ask({"targets", "all"});
      std::vector<std::string> query = {"query"};
      SmallVector<StringRef> lines;
      StringRef(targets).split(lines, '\n');
      for (const StringRef l : lines)
        if (const auto [path, rule] = l.rsplit(": "); rule.contains("_LINKER__"))
          query.push_back(path.str());
      if (query.size() == 1)
        return links;
      const std::string answer = ask(query);
      lines.clear();
      StringRef(answer).split(lines, '\n');
      std::vector<std::string> *inputs = nullptr;
      for (StringRef l : lines)
        if (l.consume_back("\r"); !l.starts_with(" ") && l.ends_with(":"))
          inputs = &links[l.drop_back().str()];
        else if (l.starts_with("  outputs:"))
          inputs = nullptr;
        else if (l.starts_with("    ") && inputs)
        {
          l = l.trim();
          if (l.consume_front("|| ")) // Built before it, but not a part of it.
            continue;
          l.consume_front("| ");
          inputs->push_back(l.str());
        }
      return links;
    }

    auto programs_of(const Results &r, const std::string &dir, const std::map<std::string, std::string> &sources)
        -> std::vector<Program>
    {
      llvm::SmallString<128> log;
      std::map<std::string, std::vector<std::string>> links;
      if (!llvm::sys::fs::createTemporaryFile("auxid-link", "txt", log))
      {
        links = ask_ninja(dir, log.str().str());
        llvm::sys::fs::remove(log);
      }
      std::map<std::string, unsigned> ids;
      for (const auto &[name, o] : r.objects)
        ids[absolute(dir, name)] = o.id;

      std::vector<Program> programs;
      std::set<unsigned> placed;
      for (const auto &[target, _] : links)
      {
        Program p;
        p.name = target;
        p.whole = !StringRef(target).ends_with(".a") && !StringRef(target).ends_with(".lib");
        std::set<std::string> seen = {target};
        std::vector<std::string> open = {target};
        while (!open.empty())
        {
          const auto inputs = links.find(open.back());
          open.pop_back();
          for (const auto &i : inputs->second)
          {
            const std::string path = absolute(dir, i);
            if (const auto id = ids.find(path); id != ids.end())
              p.objects.insert(id->second);
            else if (const auto s = sources.find(path); s != sources.end() && !StringRef(s->second).ends_with(".c"))
              p.unchecked.push_back(s->second);
            else if (links.count(i) && seen.insert(i).second)
              open.push_back(i);
          }
        }
        if (p.objects.empty())
          continue;
        placed.insert(p.objects.begin(), p.objects.end());
        programs.push_back(std::move(p));
      }
      Program rest;
      rest.name = "the files given";
      for (const auto &[_, id] : ids)
        if (!placed.count(id))
          rest.objects.insert(id);
      if (!rest.objects.empty())
        programs.push_back(std::move(rest));
      return programs;
    }

    class Comparer
    {
  public:
      Comparer(Results &results, const Options &options, const Program &program)
          : m_results(results), m_options(options), m_program(program)
      {
      }

      auto run() -> void
      {
        for (const auto &[name, all] : m_results.symbols)
        {
          std::vector<const Symbol *> here;
          for (const auto &[s, objects] : all)
            if (any_here(objects))
              here.push_back(&s);
          if (here.size() > 1)
            compare(here, all);
          if (m_program.whole)
            find(name, here);
          threads(name, here);
        }
        for (const auto &[name, _] : m_results.elsewhere)
          if (m_program.whole && !m_results.symbols.count(name))
            find(name, {});
        for (const auto &[name, _] : m_results.untrusted)
          if (!m_results.symbols.count(name))
            threads(name, {});
        flags();
        border();
        for (Diagnostic &d : check_exits(m_results, m_program.objects))
          add(std::move(d));
        if (!m_missing.empty())
          for (const auto &[file, spots] : m_missing)
          {
            Diagnostic d =
                diagnostic(file, 1, "not-linked",
                           std::to_string(spots.size()) +
                               (spots.size() == 1 ? " thing that Strict code here uses is"
                                                  : " things that Strict code here uses are") +
                               " defined in none of the files that were checked, so what this file says about "
                               "them is only believed");
            d.error = m_options.compliance == Compliance::Error;
            for (const Spot &s : spots)
              d.notes.push_back({file, s.line, s.text});
            add(std::move(d));
          }
      }

  private:
      Results &m_results;
      const Options &m_options;
      const Program &m_program;
      std::map<std::string, std::set<Spot>> m_missing;

      auto any_here(const std::set<unsigned> &objects) const -> bool
      {
        return std::any_of(objects.begin(), objects.end(), [&](unsigned o) { return m_program.objects.count(o); });
      }

      static auto diagnostic(const std::string &file, unsigned line, std::string rule, std::string text) -> Diagnostic
      {
        return {file, line, 1, true, std::move(rule), std::move(text), {}};
      }

      auto add(Diagnostic d) -> void
      {
        if (m_results.seen.insert(d.file + ":" + std::to_string(d.line) + ":link:" + d.rule + d.text).second)
          m_results.diagnostics.push_back(std::move(d));
      }

      // The source file of an object, to name the side that saw something else in the same header.
      auto source_of(const std::set<unsigned> &objects) const -> std::string
      {
        for (const auto &[_, o] : m_results.objects)
          if (objects.count(o.id) && m_program.objects.count(o.id))
            return o.source;
        return "";
      }

      static auto checked(const Symbol &s) -> bool
      {
        return s.profile == Profile::Strict || s.profile == Profile::Trusted;
      }

      auto compare(const std::vector<const Symbol *> &here, const std::map<Symbol, std::set<unsigned>> &all) -> void
      {
        // What the others are held to: the definition, if it is known.
        const auto def = std::find_if(here.begin(), here.end(), [](const Symbol *s) { return s->defined; });
        const Symbol &main = def == here.end() ? *here.front() : **def;
        const std::string name = "'" + main.name + "'";
        for (const Symbol *s : here)
        {
          if (s == &main || (!checked(*s) && !checked(main)))
            continue;
          std::string what;
          if (s->type_id != main.type_id)
            what = s->kind == Symbol::Class
                       ? "its members differ: '" + s->type + "' and '" + main.type + "'"
                       : "its type is '" + s->type + "' in one and '" + main.type + "' in the other";
          else if (s->lifetimes != main.lifetimes && checked(*s) && checked(main))
            what = "its lifetimes, or what they say about threads, differ";
          else if (s->defined && main.defined && s->hash != main.hash)
            what = "its code differs";
          if (what.empty())
            continue;
          const bool same_place = s->file == main.file && s->line == main.line;
          Diagnostic d = diagnostic(s->file, s->line, "link-mismatch",
                                    name +
                                        (same_place ? " is not the same in every file that includes it: "
                                                    : " is declared in two ways in one program: ") +
                                        what);
          if (same_place)
          {
            d.notes.push_back({source_of(all.at(*s)), 1, "one of them is seen from here"});
            d.notes.push_back({source_of(all.at(main)), 1, "and the other from here"});
          }
          else
            d.notes.push_back({main.file, main.line, main.defined ? "it is defined here" : "it is also declared here"});
          add(std::move(d));
        }
        if (!main.defined || main.trusted || checked(main))
          return;
        // Already reported if the file with the definition includes the declaration.
        if (std::any_of(m_results.diagnostics.begin(), m_results.diagnostics.end(), [&](const Diagnostic &d) {
              return d.rule == "profile" && d.file == main.file && d.line == main.line;
            }))
          return;
        for (const Symbol *s : here)
          if (s->profile == Profile::Strict && !s->trusted && !s->defined)
          {
            Diagnostic d = diagnostic(main.file, main.line, "profile",
                                      name + " is declared in a Strict file, so it must be defined in a Strict or "
                                             "Trusted one");
            d.notes.push_back({s->file, s->line, "it is declared here"});
            return add(std::move(d));
          }
      }

      // Looks for the definition of something that Strict code uses and did not see.
      auto find(const std::string &name, const std::vector<const Symbol *> &here) -> void
      {
        const auto uses = m_results.elsewhere.find(name);
        if (uses == m_results.elsewhere.end())
          return;
        const auto def = std::find_if(here.begin(), here.end(), [](const Symbol *s) { return s->defined; });
        for (const auto &[place, objects] : uses->second)
        {
          if (!any_here(objects))
            continue;
          const auto &[file, spot] = place;
          if (def == here.end())
            m_missing[file].insert(spot);
          else if (const Symbol &s = **def; s.kind == Symbol::Global && !s.constant && !s.trusted)
          {
            Diagnostic d = diagnostic(file, spot.line, "init-order",
                                      "'" + s.name +
                                          "' gets its value when the program starts, and this may run before that. "
                                          "Give it a constant value");
            d.notes.push_back({s.file, s.line, "it is defined here"});
            add(std::move(d));
          }
        }
      }

      // A class that went to another thread, though one of its functions, seen only now, has trusted code.
      auto threads(const std::string &name, const std::vector<const Symbol *> &here) -> void
      {
        const auto uses = m_results.untrusted.find(name);
        if (uses == m_results.untrusted.end())
          return;
        const auto def = std::find_if(here.begin(), here.end(), [](const Symbol *s) { return s->defined; });
        for (const auto &[place, objects] : uses->second)
        {
          if (!any_here(objects))
            continue;
          const auto &[file, spot] = place;
          if (def == here.end())
          {
            if (m_program.whole)
              m_missing[file].insert({spot.line, spot.column, "'" + llvm::demangle(name) + "'"});
          }
          else if (const Symbol &s = **def; s.inside)
          {
            Diagnostic d = diagnostic(file, spot.line, "not-send",
                                      "this hands '" + spot.text + "' to another thread, but '" + s.name +
                                          "' has trusted code, and the class does not say AU_SEND or AU_SYNC");
            d.notes.push_back({s.file, s.line, "it is defined here"});
            add(std::move(d));
          }
        }
      }

      // The linker keeps one copy of an inline function, from any of the files. So all must have the same checks.
      auto flags() -> void
      {
        std::set<std::string> wanted;
        std::string from;
        for (const auto &[_, o] : m_results.objects)
          if (o.strict && m_program.objects.count(o.id))
            for (const auto &c : o.checks)
              if (wanted.insert(c).second && from.empty())
                from = o.source;
        for (const auto &[_, o] : m_results.objects)
        {
          if (!m_program.objects.count(o.id))
            continue;
          std::string lost;
          for (const auto &c : wanted)
            if (!o.checks.count(c))
              lost += (lost.empty() ? "" : ", ") + c;
          if (lost.empty())
            continue;
          Diagnostic d = diagnostic(o.source, 1, "build-mismatch",
                                    "this file is built without checks that Strict files of the same program are built "
                                    "with: " +
                                        lost + ". The linker may take its copy of an inline function, and drop theirs");
          d.notes.push_back({from, 1, "this Strict file has them"});
          add(std::move(d));
        }
      }

      // Strict code that is built without exceptions still lets one through, if a file with exceptions catches it.
      auto border() -> void
      {
        std::string catches;
        for (const auto &[_, o] : m_results.objects)
          if (o.exceptions && m_program.objects.count(o.id) && catches.empty())
            catches = o.source;
        if (catches.empty())
          return;
        for (const auto &[_, o] : m_results.objects)
        {
          if (o.unwinds.empty() || !m_program.objects.count(o.id))
            continue;
          Diagnostic d = diagnostic(o.source, 1, "exception-border",
                                    "an exception from the standard library could leave '" + o.unwinds +
                                        "' halfway, because another file of the program can catch it. Add "
                                        "-fno-asynchronous-unwind-tables, so that the program stops there. Or build "
                                        "this file with exceptions, and make its functions noexcept");
          d.notes.push_back({catches, 1, "this file is built with exceptions"});
          add(std::move(d));
        }
      }
    };
  } // namespace

  auto Unit::use_elsewhere(const std::string &name, SourceLocation loc) -> void
  {
    const auto &sm = ctx.getSourceManager();
    const PresumedLoc p = sm.getPresumedLoc(sm.getExpansionLoc(loc));
    results.elsewhere[name][{p.getFilename(), spot(loc, "'" + llvm::demangle(name) + "'")}].insert(
        results.objects.at(results.object).id);
  }

  auto Unit::use_untrusted(const CXXRecordDecl *r, const FunctionDecl *f, SourceLocation loc) -> void
  {
    if (f->isDependentContext())
      return error(loc, "not-send",
                   "this hands '" + r->getQualifiedNameAsString() + "' to another thread, but '" +
                       f->getNameAsString() + "' is a template that is not defined here, so it may have trusted code");
    const auto &sm = ctx.getSourceManager();
    const PresumedLoc p = sm.getPresumedLoc(sm.getExpansionLoc(loc));
    results.untrusted[symbol_name(f, *names_for(ctx))][{p.getFilename(), spot(loc, r->getQualifiedNameAsString())}]
        .insert(results.objects.at(results.object).id);
  }

  auto Unit::use_global(const VarDecl *v, SourceLocation loc) -> void
  {
    // A local one gets its value when it is first reached, in code that is checked like any other.
    if (v->isStaticLocal() || profile_of(v) == Profile::System || trusted_reason(v))
      return;
    const std::string name = "'" + v->getNameAsString() + "'";
    const VarDecl *with = nullptr;
    if (const Expr *init = v->getAnyInitializer(with))
    {
      if (!init->isValueDependent() && !with->hasConstantInitialization() && !trusted_reason(with))
        error(loc, "init-order",
              name + " gets its value when the program starts, and this may run before that. Give it a constant value");
      return;
    }
    if (const Profile p = profile_of(v); p != Profile::Strict && p != Profile::Trusted)
      return error(loc, "unchecked-global",
                   name + " is declared in a " + profile_name(p) +
                       " file, so nothing is known about its value. Read it in a trusted block",
                   {note(v->getLocation(), "it is declared here")});
    if (!v->isExternallyVisible() || v->isThisDeclarationADefinition() == VarDecl::Definition)
      return;
    if (origin_of(v->getLocation()) != Origin::Believed)
      use_elsewhere(symbol_name(v, *names_for(ctx)), loc);
  }

  auto record_unit(Unit &unit) -> void
  {
    Object &o = unit.results.objects[unit.results.object];
    const auto &sm = unit.ctx.getSourceManager();
    if (const auto name = sm.getFileEntryRefForID(sm.getMainFileID()))
      o.source = name->getName().str();
    const SourceLocation main = sm.getLocForStartOfFile(sm.getMainFileID());
    o.strict = unit.profile_of(main) == Profile::Strict;
    o.checks = unit.arithmetic_checks(main);
    Recorder recorder(unit);
    recorder.TraverseDecl(unit.ctx.getTranslationUnitDecl());
    for (const CXXRecordDecl *r : unit.foreign_types)
      recorder.foreign(r);
    record_exits(unit);
  }

  auto compare_files(Results &results, const Options &options, const std::string &build_dir,
                     const std::map<std::string, std::string> &sources) -> std::string
  {
    if (results.objects.empty())
      return "";
    const auto programs = programs_of(results, build_dir, sources);
    std::set<std::string> unchecked;
    size_t whole = 0;
    for (const Program &p : programs)
    {
      Comparer(results, options, p).run();
      whole += p.whole;
      if (p.whole)
        unchecked.insert(p.unchecked.begin(), p.unchecked.end());
    }
    if (results.objects.size() == 1 && unchecked.empty())
      return "";
    std::string text = std::to_string(results.objects.size()) + " files compared with each other, in " +
                       std::to_string(std::max<size_t>(whole, 1)) + (whole > 1 ? " programs" : " program");
    if (!unchecked.empty())
      text += ". " + std::to_string(unchecked.size()) + " more C++ " +
              (unchecked.size() == 1 ? "file is" : "files are") + " linked with them but not checked, such as " +
              *unchecked.begin();
    return text;
  }
} // namespace av
