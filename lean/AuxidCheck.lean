/-
auvld: checks finished proofs, from outside the files that contain them.

SPDX-License-Identifier: Apache-2.0 OR MIT

Usage: lean --run AuxidCheck.lean GEN_MODULE PROOF_MODULE ALLOW_BV_DECIDE NAME...

For each NAME, the proof module must have a theorem `NAME.proof` whose type is exactly the constant
`NAME.Spec` that the validator generated, and which depends only on allowed axioms. The modules are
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
    let spec := name ++ `Spec
    let thm := name ++ `proof
    let owner := (env.getModuleIdxFor? spec).map fun i => env.header.moduleNames[i.toNat]!
    if owner != some genName then
      IO.println s!"error: {name}: the statement does not come from the generated file"
      failed := true
      continue
    match env.find? thm with
    | some (.thmInfo info) =>
      if info.type != .const spec [] then
        IO.println s!"error: {name}: `{thm}` does not have the type `{spec}`"
        failed := true
        continue
      let axioms := ((visit env thm).run ({}, #[])).2.2
      let bad := axioms.toList.filter fun a => !standardAxioms.contains a
      let (bv, other) := bad.partition isBvDecide
      if !other.isEmpty then
        IO.println s!"error: {name}: the proof depends on {other}"
        failed := true
      else if !bv.isEmpty && allow != "true" then
        IO.println s!"error: {name}: the proof uses bv_decide, which trusts compiled code ({bv})"
        failed := true
      else if !bv.isEmpty then
        IO.println s!"proven: {name} (trusts bv_decide)"
      else
        IO.println s!"proven: {name}"
    | _ =>
      IO.println s!"error: {name}: no theorem named `{thm}`"
      failed := true
  return if failed then 1 else 0
