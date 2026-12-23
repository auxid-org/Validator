// auvld: the command line.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#include "link.hpp"

#include <clang/Frontend/CompilerInstance.h>
#include <clang/Frontend/FrontendActions.h>
#include <clang/Sema/SemaConsumer.h>
#include <clang/Serialization/ASTReader.h>
#include <clang/Serialization/ModuleFile.h>
#include <clang/Serialization/ModuleManager.h>
#include <clang/Tooling/ArgumentsAdjusters.h>
#include <clang/Tooling/CommonOptionsParser.h>
#include <clang/Tooling/Tooling.h>

#include <llvm/Support/FileSystem.h>
#include <llvm/Support/JSON.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>

using namespace clang;
using namespace clang::tooling;
namespace fs = std::filesystem;

static llvm::cl::OptionCategory g_category("auvld options");
static llvm::cl::opt<std::string> g_profile("profile",
                                            llvm::cl::desc("Profile of files that do not state one (default: legacy)"),
                                            llvm::cl::init("legacy"), llvm::cl::cat(g_category));
static llvm::cl::opt<std::string>
    g_compliance("compliance",
                 llvm::cl::desc("Code that is not Rigid C++ compliant, or was not checked: warn, error, or off "
                                "(default: warn)"),
                 llvm::cl::init("warn"), llvm::cl::cat(g_category));
static llvm::cl::opt<bool> g_json("json", llvm::cl::desc("Print the results as JSON"), llvm::cl::cat(g_category));

namespace
{
  struct Consumer : SemaConsumer
  {
    Consumer(CompilerInstance &ci, av::Results &results, const av::Options &options, const av::Written &written)
        : ci(ci), results(results), options(options), written(written)
    {
    }

    CompilerInstance &ci;
    av::Results &results;
    const av::Options &options;
    const av::Written &written;
    Sema *sema = nullptr;

    void InitializeSema(Sema &s) override
    {
      sema = &s;
    }

    void ForgetSema() override
    {
      sema = nullptr;
    }

    // A module compiled without __auxid_validator__ has lost its annotations, and nothing else would show it.
    auto check_modules(av::Unit &unit) -> void
    {
      struct Macros : ASTReaderListener
      {
        bool defined = false;

        auto ReadPreprocessorOptions(const PreprocessorOptions &o, StringRef, bool, bool, std::string &)
            -> bool override
        {
          for (const auto &[macro, undefined] : o.Macros)
            defined = defined || (!undefined && StringRef(macro).starts_with("__auxid_validator__"));
          return false;
        }
      };

      const auto reader = ci.getASTReader();
      if (!reader)
        return;
      for (const serialization::ModuleFile &m : reader->getModuleManager())
      {
        Macros macros;
        ASTReader::readASTFileControlBlock(m.FileName.str(), ci.getFileManager(), ci.getModuleCache(),
                                           ci.getPCHContainerReader(), false, macros, false);
        if (!macros.defined)
          unit.error(ci.getSourceManager().getLocForStartOfFile(ci.getSourceManager().getMainFileID()), "module",
                     "the module '" + (m.ModuleName.empty() ? m.FileName.str().str() : m.ModuleName) +
                         "' was compiled without -D__auxid_validator__, so its lifetimes are "
                         "missing. Use a separate build directory that defines it");
      }
    }

    void HandleTranslationUnit(ASTContext &ctx) override
    {
      if (ci.getDiagnostics().hasErrorOccurred() || !sema)
        return; // Clang has already said why, and the tool fails.
      av::Unit unit(ctx, *sema, ci.getCodeGenOpts(), results, options);
      check_modules(unit);
      av::check_unit(unit);
      av::check_written(unit, written);
      av::find_unmarked(unit);
      av::record_unit(unit);
      if (options.compliance != av::Compliance::Off)
        av::check_compliance(unit);
      else
        unit.source(ci.getSourceManager().getLocForStartOfFile(ci.getSourceManager().getMainFileID()));
    }
  };

  struct Pragmas : PPCallbacks
  {
    explicit Pragmas(av::Written &written) : written(written)
    {
    }

    av::Written &written;

    void PragmaDirective(SourceLocation loc, PragmaIntroducerKind) override
    {
      written.pragmas.push_back(loc);
    }
  };

  // What Clang says about an attribute that it leaves out of the syntax tree.
  constexpr unsigned IGNORED[] = {diag::warn_unknown_attribute_ignored,
                                  diag::warn_unknown_attribute_ignored_suggestion,
                                  diag::warn_attribute_ignored,
                                  diag::warn_attribute_form_ignored,
                                  diag::warn_unhandled_ms_attribute_ignored,
                                  diag::warn_declspec_attribute_ignored};

  // Clang drops attributes that it does not know, and only a warning is left of them.
  struct UnknownAttributes : DiagnosticConsumer
  {
    UnknownAttributes(std::unique_ptr<DiagnosticConsumer> next, bool quiet, av::Written &written)
        : next(std::move(next)), quiet(quiet), written(written)
    {
    }

    std::unique_ptr<DiagnosticConsumer> next;
    bool quiet;
    av::Written &written;

    void BeginSourceFile(const LangOptions &lang, const Preprocessor *pp) override
    {
      next->BeginSourceFile(lang, pp);
    }

    void EndSourceFile() override
    {
      next->EndSourceFile();
    }

    void HandleDiagnostic(DiagnosticsEngine::Level level, const Diagnostic &d) override
    {
      if (llvm::is_contained(IGNORED, d.getID()))
      {
        llvm::SmallString<64> text;
        d.FormatDiagnostic(text);
        const StringRef name = StringRef(text).split("'").second.split("'").first;
        written.unknown.emplace_back(d.getLocation(), "'" + name.str() + "'");
        return;
      }
      if (quiet && level <= DiagnosticsEngine::Warning)
        return;
      DiagnosticConsumer::HandleDiagnostic(level, d);
      next->HandleDiagnostic(level, d);
    }
  };

  struct Action : ASTFrontendAction
  {
    Action(av::Results &results, const av::Options &options) : results(results), options(options)
    {
    }

    av::Results &results;
    const av::Options &options;
    av::Written written;

    auto CreateASTConsumer(CompilerInstance &ci, StringRef) -> std::unique_ptr<ASTConsumer> override
    {
      ci.getPreprocessor().addPPCallbacks(std::make_unique<Pragmas>(written));
      DiagnosticsEngine &diags = ci.getDiagnostics();
      for (const unsigned id : IGNORED)
        diags.setSeverity(id, diag::Severity::Warning, SourceLocation());
      diags.setDiagnosticGroupWarningAsError("unknown-attributes", false);
      diags.setDiagnosticGroupWarningAsError("ignored-attributes", false);
      const bool quiet = diags.getIgnoreAllWarnings();
      diags.setIgnoreAllWarnings(false);
      if (diags.ownsClient())
        diags.setClient(new UnknownAttributes(diags.takeClient(), quiet, written));
      return std::make_unique<Consumer>(ci, results, options, written);
    }
  };

  struct Factory : FrontendActionFactory
  {
    Factory(av::Results &results, const av::Options &options) : results(results), options(options)
    {
    }

    av::Results &results;
    const av::Options &options;

    auto create() -> std::unique_ptr<FrontendAction> override
    {
      return std::make_unique<Action>(results, options);
    }
  };

  auto print(const av::Results &r) -> void
  {
    if (g_json)
    {
      llvm::json::Array diagnostics;
      for (const auto &d : r.diagnostics)
      {
        llvm::json::Array notes;
        for (const auto &n : d.notes)
          notes.push_back(llvm::json::Object{{"file", n.file}, {"line", n.line}, {"text", n.text}});
        diagnostics.push_back(llvm::json::Object{{"file", d.file},
                                                 {"line", d.line},
                                                 {"column", d.column},
                                                 {"severity", d.error ? "error" : "warning"},
                                                 {"rule", d.rule},
                                                 {"text", d.text},
                                                 {"notes", std::move(notes)}});
      }
      llvm::json::Object refused;
      for (const auto &[name, reasons] : r.refused)
        refused[name] = llvm::json::Array(reasons);
      llvm::json::Array trusted;
      for (const auto &t : r.trusted)
        trusted.push_back(llvm::json::Object{{"where", t.where}, {"what", t.what}, {"reason", t.reason}});
      llvm::json::Object library;
      for (const auto &[name, worst] : r.library)
        library[name] = worst ? "assumed the worst" : "values only";
      llvm::outs() << llvm::formatv("{0:2}\n", llvm::json::Value(llvm::json::Object{
                                                   {"diagnostics", std::move(diagnostics)},
                                                   {"strict_functions_checked", static_cast<int64_t>(r.checked.size())},
                                                   {"strict_functions", llvm::json::Array(r.checked)},
                                                   {"strict_functions_refused", std::move(refused)},
                                                   {"trusted", std::move(trusted)},
                                                   {"trusted_library", std::move(library)},
                                                   {"proven", llvm::json::Array(r.proven)}}));
      return;
    }
    for (const auto &d : r.diagnostics)
    {
      llvm::outs() << d.file << ":" << d.line << ":" << d.column << ": " << (d.error ? "error" : "warning") << ": "
                   << d.text << " [" << d.rule << "]\n";
      constexpr size_t MOST = 10; // --json has them all.
      for (size_t i = 0; i < d.notes.size() && i < MOST; ++i)
        llvm::outs() << d.notes[i].file << ":" << d.notes[i].line << ": note: " << d.notes[i].text << "\n";
      if (d.notes.size() > MOST)
        llvm::outs() << d.file << ": note: and " << d.notes.size() - MOST << " more\n";
    }
  }

  auto report(const av::Results &r) -> void
  {
    if (g_json) // Already part of what print() wrote.
      return;
    llvm::outs() << "\nTrusted code (" << r.trusted.size() << "):\n";
    for (const auto &t : r.trusted)
      llvm::outs() << "  " << t.where << ": " << t.what << ": " << t.reason << "\n";
    llvm::outs() << "\nLibrary functions trusted without a rule of their own (" << r.library.size() << "):\n";
    for (const auto &[name, worst] : r.library)
      llvm::outs() << "  " << name << ": " << (worst ? "assumed the worst about borrows" : "values only") << "\n";
    llvm::outs() << "\nFunctions that need a proof (" << r.proven.size() << "):\n";
    for (const auto &n : r.proven)
      llvm::outs() << "  " << n << "\n";
  }

  constexpr const char *USAGE = "usage: auvld <command> [options] <files> [-- compiler flags]\n"
                                "\n"
                                "  check      check every file against its profile\n"
                                "  report     also list trusted code and what needs a proof\n"
                                "\n"
                                "  --compliance=error fails for code that is not Rigid C++ compliant or not checked\n";
} // namespace

auto main(int argc, const char **argv) -> int
{
  const std::string command = argc > 1 ? argv[1] : "";
  if (command != "check" && command != "report")
  {
    llvm::errs() << USAGE;
    return 2;
  }
  std::vector<const char *> args = {argv[0]};
  args.insert(args.end(), argv + 2, argv + argc);
  const bool fixed_flags = std::any_of(argv, argv + argc, [](const char *a) { return StringRef(a) == "--"; });
  int count = static_cast<int>(args.size());
  auto parsed = CommonOptionsParser::create(count, args.data(), g_category);
  if (!parsed)
  {
    llvm::errs() << llvm::toString(parsed.takeError());
    return 2;
  }

  av::Options options;
  if (g_profile == "strict")
    options.default_profile = av::Profile::Strict;
  else if (g_profile == "standard")
    options.default_profile = av::Profile::Standard;
  else if (g_profile != "legacy")
  {
    llvm::errs() << "--profile must be strict, standard or legacy. A trusted file says so itself, with a reason\n";
    return 2;
  }

  if (g_compliance == "off")
    options.compliance = av::Compliance::Off;
  else if (g_compliance == "error")
    options.compliance = av::Compliance::Error;
  else if (g_compliance != "warn")
  {
    llvm::errs() << "--compliance must be warn, error or off\n";
    return 2;
  }

  av::Results results;
  ClangTool tool(parsed->getCompilations(), parsed->getSourcePathList());
  std::vector<std::string> extra = {"-D__auxid_validator__", "-Wno-everything", "-resource-dir", AUXID_RESOURCE_DIR};
#if defined(__APPLE__)
  extra.push_back("-isysroot");
  const char *sdk = std::getenv("SDKROOT");
  extra.push_back(sdk ? sdk : "/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk");
#endif
  // One source file can be compiled into several programs, so files are told apart by what they are compiled into.
  tool.clearArgumentsAdjusters();
  tool.appendArgumentsAdjuster([&results](const CommandLineArguments &args, StringRef file) {
    results.object = file.str();
    for (size_t i = 0; i + 1 < args.size(); ++i)
      if (args[i] == "-o")
        results.object = args[i + 1];
    results.objects.try_emplace(results.object, av::Object{static_cast<unsigned>(results.objects.size()), "", false, {}});
    return args;
  });
  tool.appendArgumentsAdjuster(getClangStripOutputAdjuster());
  tool.appendArgumentsAdjuster(getClangSyntaxOnlyAdjuster());
  tool.appendArgumentsAdjuster(getClangStripDependencyFileAdjuster());
  tool.appendArgumentsAdjuster(getInsertArgumentAdjuster(extra, ArgumentInsertPosition::BEGIN));

  Factory factory(results, options);
  const int status = tool.run(&factory);
  std::string compared;
  if (status == 0)
  {
    std::map<std::string, std::string> sources;
    std::string dir;
    if (!fixed_flags)
      for (const CompileCommand &c : parsed->getCompilations().getAllCompileCommands())
        if (!c.Output.empty())
        {
          dir = c.Directory;
          sources[(fs::path(c.Output).is_absolute() ? fs::path(c.Output) : fs::path(c.Directory) / c.Output)
                      .lexically_normal()
                      .string()] = c.Filename;
        }
    compared = av::compare_files(results, options, dir, sources);
  }
  av::summarize(results, options);
  std::stable_sort(results.diagnostics.begin(), results.diagnostics.end(), [](const auto &a, const auto &b) {
    return std::tie(a.file, a.line, a.column) < std::tie(b.file, b.line, b.column);
  });
  print(results);
  if (status != 0)
  {
    llvm::errs() << "some files could not be parsed, so nothing is known about them\n";
    return 2;
  }

  const bool ok = results.errors() == 0;
  if (command == "report")
    report(results);
  if (!g_json)
  {
    llvm::outs() << results.checked.size() << " Strict functions checked, " << results.errors() << " errors\n";
    if (!compared.empty())
      llvm::outs() << compared << "\n";
    const auto skipped = std::count_if(results.sources.begin(), results.sources.end(), [](const auto &s) {
      return s.second.profile == av::Profile::Standard || s.second.profile == av::Profile::Legacy;
    });
    if (skipped != 0)
      llvm::outs() << skipped << (skipped == 1 ? " file was" : " files were") << " not borrow checked\n";
  }
  return ok ? 0 : 1;
}
