// auxid-validator: the model of the standard library, as data.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// Reads the validator's model of the standard library. It refuses what it does not know, because a row that is left out
// in silence could let something through.

#include "tables.hpp"

#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/StringMap.h>
#include <llvm/ADT/StringSet.h>
#include <llvm/ADT/Twine.h>
#include <llvm/Support/raw_ostream.h>

#include <array>
#include <cstdlib>

using llvm::StringRef;

namespace av
{
  namespace
  {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char TEXT[] = {
#embed "rules/library.txt"
    };
#pragma clang diagnostic pop

    struct KindName
    {
      StringRef name;
      Names kind;
    };

    constexpr std::array KINDS = {
        KindName{"modelled", Names::Modelled},
        KindName{"table", Names::Table},
        KindName{"view", Names::View},
        KindName{"ownsStream", Names::OwnsStream},
        KindName{"stream", Names::Stream},
        KindName{"defaultPolicy", Names::DefaultPolicy},
        KindName{"hiddenRules", Names::HiddenRules},
        KindName{"selfContained", Names::SelfContained},
        KindName{"onlyElements", Names::OnlyElements},
        KindName{"elementsInside", Names::ElementsInside},
        KindName{"keepsPromise", Names::KeepsPromise},
        KindName{"emptyAfterMove", Names::EmptyAfterMove},
        KindName{"checksElements", Names::ChecksElements},
        KindName{"walkedByFor", Names::WalkedByFor},
        KindName{"walkedByViews", Names::WalkedByViews},
        KindName{"walkingPointer", Names::WalkingPointer},
        KindName{"indexPosition", Names::IndexPosition},
        KindName{"nodePosition", Names::NodePosition},
        KindName{"forThreads", Names::ForThreads},
        KindName{"sendsElements", Names::SendsElements},
        KindName{"standardOutput", Names::StandardOutput},
        KindName{"maths", Names::Maths},
        KindName{"harmlessBuiltin", Names::HarmlessBuiltin},
        KindName{"comparison", Names::Comparison},
        KindName{"printing", Names::Printing},
        KindName{"needsElement", Names::NeedsElement},
        KindName{"needsValue", Names::NeedsValue},
        KindName{"hiddenRule", Names::HiddenRule},
        KindName{"uncheckedElement", Names::UncheckedElement},
        KindName{"looksUp", Names::LooksUp},
        KindName{"convertsNothing", Names::ConvertsNothing},
        KindName{"writesStream", Names::WritesStream},
        KindName{"readsStream", Names::ReadsStream},
        KindName{"streamState", Names::StreamState},
        KindName{"ownStreamOnly", Names::OwnStreamOnly},
        KindName{"manipulator", Names::Manipulator},
        KindName{"overView", Names::OverView},
    };

    struct Tables
    {
      std::array<llvm::StringSet<>, KINDS.size()> names;
      llvm::StringMap<MemberRow> members; // vector::size
      llvm::StringMap<AlgorithmRow> algorithms;
    };

    [[noreturn]] auto broken(unsigned line, StringRef why) -> void
    {
      llvm::errs() << "auxid-validator: its own library.txt is broken in line " << line << ": " << why << "\n";
      std::exit(2);
    }

    auto read_tables() -> Tables
    {
      Tables t;
      std::array<bool, KINDS.size()> seen{};
      llvm::SmallVector<StringRef> lines;
      StringRef(TEXT, sizeof(TEXT)).split(lines, '\n', -1, false);
      if (lines.empty() || lines[0] != "auxid-rules 1")
        broken(1, "this is not version 1");
      for (unsigned i = 1; i < lines.size(); ++i)
      {
        const unsigned at = i + 1;
        llvm::SmallVector<StringRef> fields;
        lines[i].split(fields, '\t');
        const StringRef what = fields[0];
        if (what == "names" && fields.size() > 2)
        {
          const auto *kind = llvm::find_if(KINDS, [&](const KindName &k) { return k.name == fields[1]; });
          if (kind == KINDS.end())
            broken(at, "there is no list with this name");
          const auto index = static_cast<size_t>(kind->kind);
          seen[index] = true;
          for (const StringRef name : llvm::drop_begin(fields, 2))
            t.names[index].insert(name);
        }
        else if (what == "members" && fields.size() > 3)
        {
          MemberRow row;
          llvm::SmallVector<StringRef> words;
          fields[2].split(words, ' ');
          if (words[0] == "self")
            row.gives = Gives::Self;
          else if (words[0] == "contents")
            row.gives = Gives::Contents;
          else if (words[0] != "nothing")
            broken(at, "nobody knows what it gives");
          for (const StringRef word : llvm::drop_begin(words))
            if (word == "looks")
              row.looks = true;
            else if (word == "stores")
              row.stores = true;
            else
              broken(at, "nobody knows what it does");
          for (const StringRef name : llvm::drop_begin(fields, 3))
            if (!t.members.try_emplace((llvm::Twine(fields[1]) + "::" + name).str(), row).second)
              broken(at, "another line says what this does");
        }
        else if (what == "algorithms" && fields.size() > 2)
        {
          AlgorithmRow row;
          llvm::SmallVector<StringRef> words;
          fields[1].split(words, ' ');
          if (words[0] == "value")
            row.takes = Takes::Value;
          else if (words[0] == "callable")
            row.takes = Takes::Callable;
          else if (words[0] != "nothing")
            broken(at, "nobody knows what it takes");
          for (const StringRef word : llvm::drop_begin(words))
            if (word == "writes")
              row.writes = true;
            else if (word == "sorts")
              row.sorts = true;
            else if (word == "empties")
              row.empties = true;
            else
              broken(at, "nobody knows what it does");
          for (const StringRef name : llvm::drop_begin(fields, 2))
            if (!t.algorithms.try_emplace(name, row).second)
              broken(at, "another line says what this does");
        }
        else
          broken(at, "nobody knows what this line is");
      }
      if (!llvm::all_of(seen, [](bool b) { return b; }))
        broken(static_cast<unsigned>(lines.size()), "a list is missing");
      return t;
    }

    auto tables() -> const Tables &
    {
      static const Tables read = read_tables();
      return read;
    }
  } // namespace

  auto listed(Names kind, StringRef name) -> bool
  {
    return tables().names[static_cast<size_t>(kind)].contains(name);
  }

  auto member_row(StringRef cls, StringRef name) -> const MemberRow *
  {
    const auto &all = tables().members;
    const auto it = all.find((llvm::Twine(listed(Names::Table, cls) ? "table" : cls) + "::" + name).str());
    return it == all.end() ? nullptr : &it->second;
  }

  auto algorithm_row(StringRef name) -> const AlgorithmRow *
  {
    const auto &all = tables().algorithms;
    const auto it = all.find(name);
    return it == all.end() ? nullptr : &it->second;
  }
} // namespace av
