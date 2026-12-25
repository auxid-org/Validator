// auxid-validator: the model of the standard library, as data.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

#pragma once

#include <llvm/ADT/StringRef.h>

namespace av
{
  // The rows of rules/Library.lean, which Lean writes to rules/library.txt. That file is built into the validator. It
  // says what a class or a function does, and the code that reads it says what follows from that.

  // Lists of names. rules/Kinds.lean says what each means.
  enum class Names
  {
    Modelled,
    Table,
    View,
    OwnsStream,
    Stream,
    DefaultPolicy,
    HiddenRules,
    SelfContained,
    OnlyElements,
    ElementsInside,
    KeepsPromise,
    EmptyAfterMove,
    ChecksElements,
    WalkedByFor,
    WalkedByViews,
    WalkingPointer,
    IndexPosition,
    NodePosition,
    ForThreads,
    SendsElements,
    StandardOutput,
    Maths,
    HarmlessBuiltin,
    Comparison,
    Printing,
    NeedsElement,
    NeedsValue,
    HiddenRule,
    UncheckedElement,
    LooksUp,
    ConvertsNothing,
    WritesStream,
    ReadsStream,
    StreamState,
    OwnStreamOnly,
    Manipulator,
    OverView,
  };

  auto listed(Names kind, llvm::StringRef name) -> bool;

  enum class Gives
  {
    Nothing,  // A plain value.
    Self,     // A borrow of the object, holding what the object holds.
    Contents, // What the object holds. For a view, that is a borrow of what it views.
  };

  struct MemberRow
  {
    Gives gives = Gives::Nothing;
    bool looks = false;  // Changes nothing, even when it is not const.
    bool stores = false; // Keeps what the arguments hold.
  };

  // A member function of a modelled class. Nothing if the model does not know it.
  auto member_row(llvm::StringRef cls, llvm::StringRef name) -> const MemberRow *;

  enum class Takes
  {
    Nothing,
    Value,    // Compares every element with this, or sets it.
    Callable, // Calls this with every element.
  };

  // An algorithm that goes from an iterator of a container to its end, or through a whole container.
  struct AlgorithmRow
  {
    Takes takes = Takes::Nothing;
    bool writes = false;
    bool sorts = false;
    bool empties = false; // Leaves elements behind that were moved from.
  };

  auto algorithm_row(llvm::StringRef name) -> const AlgorithmRow *;
} // namespace av
