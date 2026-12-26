// auxid-validator: lets Clang's own checks look for wrong logic.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// Code can be safe and still not do what was meant, as in `if (a == a)`. clang-tidy has checks for such mistakes. Those
// that are nearly always right are built in here and run on the code as it was parsed, so they take little time.

#include "common.hpp"

#include <clang-tidy/ClangTidyDiagnosticConsumer.h>
#include <clang-tidy/bugprone/AssertSideEffectCheck.h>
#include <clang-tidy/bugprone/CastingThroughVoidCheck.h>
#include <clang-tidy/bugprone/ChainedComparisonCheck.h>
#include <clang-tidy/bugprone/CopyConstructorInitCheck.h>
#include <clang-tidy/bugprone/CopyConstructorMutatesArgumentCheck.h>
#include <clang-tidy/bugprone/DynamicStaticInitializersCheck.h>
#include <clang-tidy/bugprone/FloatLoopCounterCheck.h>
#include <clang-tidy/bugprone/FoldInitTypeCheck.h>
#include <clang-tidy/bugprone/ForwardingReferenceOverloadCheck.h>
#include <clang-tidy/bugprone/InaccurateEraseCheck.h>
#include <clang-tidy/bugprone/IncorrectRoundingsCheck.h>
#include <clang-tidy/bugprone/InfiniteLoopCheck.h>
#include <clang-tidy/bugprone/IntegerDivisionCheck.h>
#include <clang-tidy/bugprone/InvalidEnumDefaultInitializationCheck.h>
#include <clang-tidy/bugprone/MisplacedPointerArithmeticInAllocCheck.h>
#include <clang-tidy/bugprone/MissingEndComparisonCheck.h>
#include <clang-tidy/bugprone/MoveForwardingReferenceCheck.h>
#include <clang-tidy/bugprone/MultiLevelImplicitPointerConversionCheck.h>
#include <clang-tidy/bugprone/NondeterministicPointerIterationOrderCheck.h>
#include <clang-tidy/bugprone/NonZeroEnumToBoolConversionCheck.h>
#include <clang-tidy/bugprone/OptionalValueConversionCheck.h>
#include <clang-tidy/bugprone/ParentVirtualCallCheck.h>
#include <clang-tidy/bugprone/RawMemoryCallOnNonTrivialTypeCheck.h>
#include <clang-tidy/bugprone/RedundantBranchConditionCheck.h>
#include <clang-tidy/bugprone/SharedPtrArrayMismatchCheck.h>
#include <clang-tidy/bugprone/SignedCharMisuseCheck.h>
#include <clang-tidy/bugprone/SizeofContainerCheck.h>
#include <clang-tidy/bugprone/SizeofExpressionCheck.h>
#include <clang-tidy/bugprone/SpuriouslyWakeUpFunctionsCheck.h>
#include <clang-tidy/bugprone/StandaloneEmptyCheck.h>
#include <clang-tidy/bugprone/StringConstructorCheck.h>
#include <clang-tidy/bugprone/StringIntegerAssignmentCheck.h>
#include <clang-tidy/bugprone/StringLiteralWithEmbeddedNulCheck.h>
#include <clang-tidy/bugprone/StringviewNullptrCheck.h>
#include <clang-tidy/bugprone/SuspiciousEnumUsageCheck.h>
#include <clang-tidy/bugprone/SuspiciousMemoryComparisonCheck.h>
#include <clang-tidy/bugprone/SuspiciousMemsetUsageCheck.h>
#include <clang-tidy/bugprone/SuspiciousMissingCommaCheck.h>
#include <clang-tidy/bugprone/SuspiciousReallocUsageCheck.h>
#include <clang-tidy/bugprone/SuspiciousSemicolonCheck.h>
#include <clang-tidy/bugprone/SuspiciousStringCompareCheck.h>
#include <clang-tidy/bugprone/SwappedArgumentsCheck.h>
#include <clang-tidy/bugprone/TaggedUnionMemberCountCheck.h>
#include <clang-tidy/bugprone/TerminatingContinueCheck.h>
#include <clang-tidy/bugprone/TooSmallLoopVariableCheck.h>
#include <clang-tidy/bugprone/UndelegatedConstructorCheck.h>
#include <clang-tidy/bugprone/UnhandledSelfAssignmentCheck.h>
#include <clang-tidy/bugprone/UniquePtrArrayMismatchCheck.h>
#include <clang-tidy/bugprone/VirtualNearMissCheck.h>
#include <clang-tidy/misc/RedundantExpressionCheck.h>
#include <clang-tidy/readability/SuspiciousCallArgumentCheck.h>
#include <clang/AST/ASTDiagnostic.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>

using namespace clang;
using namespace clang::tidy;

namespace av
{
  namespace
  {
    // Turns what a check says into a warning of the validator.
    class Messages : public DiagnosticConsumer
    {
  public:
      Messages(Unit &unit, ClangTidyContext &context) : m_unit(unit), m_context(context)
      {
      }

      void HandleDiagnostic(DiagnosticsEngine::Level level, const clang::Diagnostic &d) override
      {
        const std::string name = m_context.getCheckName(d.getID());
        if (level < DiagnosticsEngine::Warning || name.empty() || d.getLocation().isInvalid())
          return; // A note only says more.
        SmallVector<tooling::Diagnostic, 1> ignored;
        if (m_context.shouldSuppressDiagnostic(level, d, ignored, true, true))
          return;
        SmallString<128> text;
        d.FormatDiagnostic(text);
        StringRef said = text;
        said.consume_back(" [" + name + "]");
        m_unit.warning(m_unit.ctx.getSourceManager().getFileLoc(d.getLocation()), "likely-bug",
                       (said + " (Clang: " + name + ")").str());
      }

  private:
      Unit &m_unit;
      ClangTidyContext &m_context;
    };

    // Clang's check also reports `extern int x;`, which has no value here that could be worked out too late.
    class OwnInitializersCheck : public bugprone::DynamicStaticInitializersCheck
    {
  public:
      using DynamicStaticInitializersCheck::DynamicStaticInitializersCheck;

      void check(const ast_matchers::MatchFinder::MatchResult &result) override
      {
        if (const auto *v = result.Nodes.getNodeAs<VarDecl>("var");
            v && v->isThisDeclarationADefinition() != VarDecl::DeclarationOnly)
          DynamicStaticInitializersCheck::check(result);
      }
    };

    class Checks
    {
  public:
      explicit Checks(ClangTidyContext &context) : m_context(context)
      {
        add<bugprone::AssertSideEffectCheck>("bugprone-assert-side-effect");
        add<bugprone::CastingThroughVoidCheck>("bugprone-casting-through-void");
        add<bugprone::ChainedComparisonCheck>("bugprone-chained-comparison");
        add<bugprone::CopyConstructorInitCheck>("bugprone-copy-constructor-init");
        add<bugprone::CopyConstructorMutatesArgumentCheck>("bugprone-copy-constructor-mutates-argument");
        add<OwnInitializersCheck>("bugprone-dynamic-static-initializers");
        add<bugprone::FloatLoopCounterCheck>("bugprone-float-loop-counter");
        add<bugprone::FoldInitTypeCheck>("bugprone-fold-init-type");
        add<bugprone::ForwardingReferenceOverloadCheck>("bugprone-forwarding-reference-overload");
        add<bugprone::InaccurateEraseCheck>("bugprone-inaccurate-erase");
        add<bugprone::IncorrectRoundingsCheck>("bugprone-incorrect-roundings");
        add<bugprone::InfiniteLoopCheck>("bugprone-infinite-loop");
        add<bugprone::IntegerDivisionCheck>("bugprone-integer-division");
        add<bugprone::InvalidEnumDefaultInitializationCheck>("bugprone-invalid-enum-default-initialization");
        add<bugprone::MisplacedPointerArithmeticInAllocCheck>("bugprone-misplaced-pointer-arithmetic-in-alloc");
        add<bugprone::MissingEndComparisonCheck>("bugprone-missing-end-comparison");
        add<bugprone::MoveForwardingReferenceCheck>("bugprone-move-forwarding-reference");
        add<bugprone::MultiLevelImplicitPointerConversionCheck>("bugprone-multi-level-implicit-pointer-conversion");
        add<bugprone::NondeterministicPointerIterationOrderCheck>("bugprone-nondeterministic-pointer-iteration-order");
        add<bugprone::NonZeroEnumToBoolConversionCheck>("bugprone-non-zero-enum-to-bool-conversion");
        add<bugprone::OptionalValueConversionCheck>("bugprone-optional-value-conversion");
        add<bugprone::ParentVirtualCallCheck>("bugprone-parent-virtual-call");
        add<bugprone::RawMemoryCallOnNonTrivialTypeCheck>("bugprone-raw-memory-call-on-non-trivial-type");
        add<bugprone::RedundantBranchConditionCheck>("bugprone-redundant-branch-condition");
        add<bugprone::SharedPtrArrayMismatchCheck>("bugprone-shared-ptr-array-mismatch");
        add<bugprone::SignedCharMisuseCheck>("bugprone-signed-char-misuse");
        add<bugprone::SizeofContainerCheck>("bugprone-sizeof-container");
        add<bugprone::SizeofExpressionCheck>("bugprone-sizeof-expression");
        add<bugprone::SpuriouslyWakeUpFunctionsCheck>("bugprone-spuriously-wake-up-functions");
        add<bugprone::StandaloneEmptyCheck>("bugprone-standalone-empty");
        add<bugprone::StringConstructorCheck>("bugprone-string-constructor");
        add<bugprone::StringIntegerAssignmentCheck>("bugprone-string-integer-assignment");
        add<bugprone::StringLiteralWithEmbeddedNulCheck>("bugprone-string-literal-with-embedded-nul");
        add<bugprone::StringviewNullptrCheck>("bugprone-stringview-nullptr");
        add<bugprone::SuspiciousEnumUsageCheck>("bugprone-suspicious-enum-usage");
        add<bugprone::SuspiciousMemoryComparisonCheck>("bugprone-suspicious-memory-comparison");
        add<bugprone::SuspiciousMemsetUsageCheck>("bugprone-suspicious-memset-usage");
        add<bugprone::SuspiciousMissingCommaCheck>("bugprone-suspicious-missing-comma");
        add<bugprone::SuspiciousReallocUsageCheck>("bugprone-suspicious-realloc-usage");
        add<bugprone::SuspiciousSemicolonCheck>("bugprone-suspicious-semicolon");
        add<bugprone::SuspiciousStringCompareCheck>("bugprone-suspicious-string-compare");
        add<bugprone::SwappedArgumentsCheck>("bugprone-swapped-arguments");
        add<bugprone::TaggedUnionMemberCountCheck>("bugprone-tagged-union-member-count");
        add<bugprone::TerminatingContinueCheck>("bugprone-terminating-continue");
        add<bugprone::TooSmallLoopVariableCheck>("bugprone-too-small-loop-variable");
        add<bugprone::UndelegatedConstructorCheck>("bugprone-undelegated-constructor");
        add<bugprone::UnhandledSelfAssignmentCheck>("bugprone-unhandled-self-assignment");
        add<bugprone::UniquePtrArrayMismatchCheck>("bugprone-unique-ptr-array-mismatch");
        add<bugprone::VirtualNearMissCheck>("bugprone-virtual-near-miss");
        add<misc::RedundantExpressionCheck>("misc-redundant-expression");
        add<readability::SuspiciousCallArgumentCheck>("readability-suspicious-call-argument");
      }

      auto run(ASTContext &ctx) -> void
      {
        ast_matchers::MatchFinder finder;
        for (const auto &check : m_checks)
          if (check->isLanguageVersionSupported(ctx.getLangOpts()))
            check->registerMatchers(&finder);
        finder.matchAST(ctx);
      }

  private:
      ClangTidyContext &m_context;
      std::vector<std::unique_ptr<ClangTidyCheck>> m_checks;

      template<typename Check> auto add(const char *name) -> void
      {
        m_checks.push_back(std::make_unique<Check>(name, &m_context));
      }
    };
  } // namespace

  auto check_logic(Unit &unit) -> void
  {
    std::vector<Decl *> ours;
    for (Decl *d : unit.ctx.getTranslationUnitDecl()->decls())
      if (d->getLocation().isValid() && is_ours(unit, d))
        ours.push_back(d);
    if (ours.empty())
      return;

    ClangTidyContext context(
        std::make_unique<DefaultOptionsProvider>(ClangTidyGlobalOptions(), ClangTidyOptions::getDefaults()));
    auto options = std::make_unique<DiagnosticOptions>();
    Messages messages(unit, context);
    DiagnosticsEngine engine(DiagnosticIDs::create(), *options, &messages, false);
    engine.setSourceManager(&unit.ctx.getSourceManager());
    context.setDiagnosticsEngine(std::move(options), &engine);
    context.setSourceManager(&unit.ctx.getSourceManager());
    context.setCurrentFile("");
    context.setASTContext(&unit.ctx);

    // Without the headers of the system, which are most of the code.
    unit.ctx.setTraversalScope(ours);
    Checks(context).run(unit.ctx);
    unit.ctx.setTraversalScope({unit.ctx.getTranslationUnitDecl()});
  }
} // namespace av
