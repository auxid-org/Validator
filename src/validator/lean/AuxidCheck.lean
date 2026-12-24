/-
auxid-validator: checks finished proofs, from outside the files that contain them.

SPDX-License-Identifier: Apache-2.0 OR MIT

Usage: lean --run AuxidCheck.lean GEN_MODULE PROOF_MODULE ALLOW_BV_DECIDE NAME...

For each NAME, there must be a theorem `NAME.proof` whose type is exactly the constant `NAME.Spec` that the
validator generated, and which depends only on allowed axioms. If the validator generated `NAME.Possible`, which
says that the requirements can be true, the same goes for the theorem `NAME.possible`. The modules are
loaded as data, so nothing in a proof file can change how it is checked.
-/
import Lean
open Lean

def standardAxioms : List Name := [``propext, ``Classical.choice, ``Quot.sound]

/-- `bv_decide` trusts compiled code, and records that as an axiom. -/
def isBvDecide (n : Name) : Bool :=
  n == `Lean.ofReduceBool || n == `Lean.trustCompiler || n.components.any (· == `bv_decide)

/-- Every axiom `n` depends on. Computed from the proof itself, never from a summary stored in its module. -/
partial def visit (env : Environment) (n : Name) : StateM (NameSet × Array Name) Unit := do
  if (← get).1.contains n then return
  modify fun (seen, found) => (seen.insert n, found)
  let some info := env.find? n | return
  if info matches .axiomInfo _ then
    modify fun (seen, found) => (seen, found.push n)
  let mut used := info.type.getUsedConstants
  if let some v := info.value? (allowOpaque := true) then
    used := used ++ v.getUsedConstants
  if let .inductInfo v := info then
    used := used ++ v.ctors.toArray
  for u in used do visit env u

def main (args : List String) : IO UInt32 := do
  let gen :: proof :: allow :: names := args | IO.eprintln "bad arguments"; return 2
  initSearchPath (← findSysroot)
  let genName := Name.mkSimple gen
  let env ← importModules #[{ module := genName }, { module := Name.mkSimple proof }] {} 0
  let mut failed := false
  for s in names do
    let name := s.splitOn "." |>.foldl (fun n p => Name.str n p) Name.anonymous
    let mut wanted := [(name ++ `Spec, name ++ `proof)]
    if env.contains (name ++ `Possible) then
      wanted := wanted ++ [(name ++ `Possible, name ++ `possible)]
    let mut good := true
    let mut trusts := false
    for (spec, thm) in wanted do
      let owner := (env.getModuleIdxFor? spec).map fun i => env.header.moduleNames[i.toNat]!
      if owner != some genName then
        IO.println s!"error: {name}: the statement does not come from the generated file"
        good := false
        continue
      match env.find? thm with
      | some (.thmInfo info) =>
        if info.type != .const spec [] then
          IO.println s!"error: {name}: `{thm}` does not have the type `{spec}`"
          good := false
          continue
        let axioms := ((visit env thm).run ({}, #[])).2.2
        let bad := axioms.toList.filter fun a => !standardAxioms.contains a
        let (bv, other) := bad.partition isBvDecide
        if !other.isEmpty then
          IO.println s!"error: {name}: the proof depends on {other}"
          good := false
        else if !bv.isEmpty && allow != "true" then
          IO.println s!"error: {name}: the proof uses bv_decide, which trusts compiled code ({bv})"
          good := false
        else if !bv.isEmpty then
          trusts := true
      | _ =>
        if thm == name ++ `possible then
          IO.println s!"error: {name}: its AU_REQUIRES may never be true, and then a proof says nothing. Prove \
            `{thm} : {spec}`, or change the AU_REQUIRES"
        else
          IO.println s!"error: {name}: no theorem named `{thm}`"
        good := false
    if good then
      IO.println s!"proven: {name}{if trusts then " (trusts bv_decide)" else ""}"
    else
      failed := true
  return if failed then 1 else 0
