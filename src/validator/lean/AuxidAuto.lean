/-
auxid-validator: finds proofs of simple statements by itself.

SPDX-License-Identifier: Apache-2.0 OR MIT

`auxid_prove NAME` adds the theorem `NAME.proof`, if there is none yet and one of the ways below finds it. Nothing here
has to be right: like any other proof, what it finds goes through AuxidCheck and two kernels.
-/
import Auxid
import Lean
import Std.Tactic.BVDecide
open Lean Elab Command Tactic Meta

namespace Auxid

theorem finish {α : Type} {x : Exec α} {goal : α → Exec Bool} (h : (x >>= goal) = .ok true) :
    ∃ r, x = .ok r ∧ goal r = .ok true := by
  cases x with
  | ok v => exact ⟨v, rfl, h⟩
  | panic => simp at h

/-- The definitions behind `n` that the validator generated. -/
partial def generated (env : Environment) (n : Name) (seen : NameSet := {}) : NameSet := Id.run do
  if seen.contains n then return seen
  let some (.defnInfo d) := env.find? n | return seen
  if !(`Cpp).isPrefixOf n then return seen
  let mut all := seen.insert n
  for u in d.value.getUsedConstants do all := generated env u all
  return all

elab "auxid_unfold " n:ident : tactic => do
  let env ← getEnv
  let mut lemmas : Array (TSyntax `Lean.Parser.Tactic.simpLemma) := #[]
  for u in (generated env n.getId).toList do
    let id := mkIdent u
    lemmas := lemmas.push (← `(Lean.Parser.Tactic.simpLemma| $id:ident))
  evalTactic (← `(tactic| simp only [$lemmas,*] at *))

theorem bind_ite {α β : Type} (c : Prop) [Decidable c] (x y : Exec α) (f : α → Exec β) :
    ((if c then x else y) >>= f) = if c then x >>= f else y >>= f := by split <;> rfl

theorem ok_ite {α : Type} (c : Prop) [Decidable c] (x y : α) :
    (Exec.ok (if c then x else y)) = if c then .ok x else .ok y := by split <;> rfl

theorem ite_ok {α : Type} (c : Prop) [Decidable c] (x y : Exec α) (v : α) :
    ((if c then x else y) = .ok v) = ((c → x = .ok v) ∧ (¬c → y = .ok v)) := by
  split <;> simp_all

theorem ite_bool (c : Prop) [Decidable c] (x y : Bool) :
    ((if c then x else y) = true) = ((c → x = true) ∧ (¬c → y = true)) := by
  split <;> simp_all

theorem bool_eq (x y : Bool) : (x = y) = (x = true ↔ y = true) := by
  cases x <;> cases y <;> simp

theorem unwrap_some {α : Type} (v : α) : unwrap (some v) = .ok v := rfl
theorem unwrap_none {α : Type} : unwrap (none : Option α) = .panic := rfl

/-- After this, there are only comparisons and arithmetic, with everything that can go wrong as a condition. -/
macro "auxid_start " n:ident : tactic => `(tactic| (
  auxid_unfold $n
  intros
  apply Auxid.finish
  try simp only [Exec.pure_eq, Exec.ok_bind, bind_ite, ite_ok, Exec.panic_bind, guard, addS, subS, mulS, negS, divU, remU, divS, remS, shl, shrU, shrS, unwrap_some, unwrap_none, Option.isSome_some, Option.isSome_none, ofBool] at *))

/-- The same, with a case of its own for each value that a function may return. -/
macro "auxid_start_all " n:ident : tactic => `(tactic| (
  auxid_unfold $n
  intros
  apply Auxid.finish
  try simp only [ok_ite, Exec.pure_eq, Exec.ok_bind, bind_ite, ite_ok, Exec.panic_bind, guard, addS, subS, mulS, negS, divU, remU, divS, remS, shl, shrU, shrS, unwrap_some, unwrap_none, Option.isSome_some, Option.isSome_none, ofBool] at *))

theorem tdiv_pos {a b : Int} (_ : 0 < b) : a.tdiv b = if 0 ≤ a then a / b else -(-a / b) := by
  split
  · exact Int.tdiv_eq_ediv_of_nonneg ‹_›
  · rw [← Int.tdiv_eq_ediv_of_nonneg (by omega), Int.neg_tdiv, Int.neg_neg]

theorem tmod_pos {a b : Int} (_ : 0 < b) : a.tmod b = if 0 ≤ a then a % b else -(-a % b) := by
  split
  · exact Int.tmod_eq_emod_of_nonneg ‹_›
  · rw [← Int.tmod_eq_emod_of_nonneg (by omega), Int.neg_tmod, Int.neg_neg]

theorem eq_toInt {w : Nat} (x y : BitVec w) : (x = y) = (x.toInt = y.toInt) := by
  simp [BitVec.toInt_inj]

theorem eq_toNat {w : Nat} (x y : BitVec w) : (x = y) = (x.toNat = y.toNat) := by
  simp [BitVec.toNat_inj]

theorem toInt_range {w : Nat} (x : BitVec w) :
    x.toInt < 2 ^ (w - 1) ∧ -2 ^ (w - 1) ≤ x.toInt :=
  ⟨BitVec.toInt_lt, BitVec.le_toInt x⟩

theorem toInt_and_toNat {w : Nat} (x : BitVec w) :
    x.toInt = if 2 * x.toNat < 2 ^ w then (x.toNat : Int) else (x.toNat : Int) - (2 ^ w : Nat) :=
  BitVec.toInt_eq_toNat_cond x

/-- Adds what is always true of each signed number. -/
elab "auxid_ranges" : tactic => withMainContext do
  let mut all : Array Expr := #[]
  let mut from_ := #[← instantiateMVars (← getMainTarget)]
  for d in ← getLCtx do
    if !d.isImplementationDetail then from_ := from_.push (← instantiateMVars d.type)
  for e in from_ do
    let found ← IO.mkRef all
    e.forEach fun s => do
      if s.isAppOfArity ``BitVec.toInt 2 && !s.hasLooseBVars then
        if !(← found.get).contains s then found.modify (·.push s)
    all ← found.get
  for e in from_ do
    let found ← IO.mkRef #[]
    e.forEach fun s => do
      if s.isAppOfArity ``HAnd.hAnd 6 && s.getAppArgs[0]!.isConstOf ``Nat && !s.hasLooseBVars then
        if !(← found.get).contains s then found.modify (·.push s)
    for s in ← found.get do
      let args := s.getAppArgs
      for lemma_ in [``Nat.and_le_left, ``Nat.and_le_right] do
        let fact ← mkAppOptM lemma_ #[some args[4]!, some args[5]!]
        let type ← inferType fact
        liftMetaTactic fun g => do return [(← (← g.assert `range type fact).intro1P).2]
  for s in all do
    let plain ← mkAppM ``BitVec.toNat #[s.appArg!]
    let mut lemmas := [``toInt_range]
    if from_.any fun e => (e.find? (· == plain)).isSome then lemmas := ``toInt_and_toNat :: lemmas
    for lemma_ in lemmas do
      let fact ← mkAppM lemma_ #[s.appArg!]
      let type ← inferType fact
      liftMetaTactic fun g => do return [(← (← g.assert `range type fact).intro1P).2]

macro "auxid_numbers " eq:ident : tactic => `(tactic| (
  (try simp only [BitVec.slt, BitVec.sle, BitVec.ult, BitVec.ule, BitVec.saddOverflow, BitVec.ssubOverflow, BitVec.smulOverflow,
    bne, Bool.not_eq_true', Bool.and_eq_true, Bool.or_eq_true, Bool.not_true, Bool.not_false, Bool.not_not, decide_eq_true_eq, decide_eq_false_iff_not,
    beq_iff_eq, beq_eq_false_iff_ne, ne_eq, Bool.or_eq_false_iff, Bool.and_eq_false_iff, Bool.not_eq_false', ge_iff_le, gt_iff_lt,
    Bool.not_eq_true, ite_bool,
    Exec.ok.injEq, reduceCtorEq, Bool.false_eq_true, imp_false, Classical.not_not, not_true_eq_false, not_false_eq_true, implies_true, true_and, and_true, or_false, false_or, and_false, false_and, or_true, true_or, forall_const] at *) <;>
  (try simp only [$eq:ident, apply_ite BitVec.toInt, apply_ite BitVec.toNat, BitVec.toInt_add, BitVec.toInt_sub, BitVec.toInt_neg, BitVec.toInt_mul, BitVec.toInt_signExtend_of_le, BitVec.toInt_setWidth, BitVec.toInt_srem, BitVec.toInt_sdiv, tdiv_pos, tmod_pos, Int.reduceLT, BitVec.toNat_intMin, BitVec.toInt_intMin, BitVec.toNat_allOnes, BitVec.toInt_allOnes, BitVec.toNat_add, BitVec.toNat_sub, BitVec.toNat_mul, BitVec.toNat_udiv, BitVec.toNat_umod, BitVec.toNat_setWidth, BitVec.toNat_and, BitVec.toNat_ushiftRight, BitVec.toNat_shiftLeft, Nat.shiftRight_eq_div_pow, Nat.shiftLeft_eq, BitVec.reduceToInt, BitVec.reduceToNat, BitVec.reduceOfNat, BitVec.toNat_ofNat, BitVec.toInt_ofNat, Nat.reduceLeDiff, Int.bmod_def] at *) <;>
  auxid_ranges <;>
  (try simp only [Nat.reducePow, Int.reducePow, Nat.reduceSub, Int.reduceNeg, Nat.reduceMod, Int.reduceMod, Int.reduceDiv, Nat.reduceDiv, Int.reduceAdd, Int.cast_ofNat_Int, BitVec.reduceToInt, BitVec.reduceToNat] at *)))

theorem exact_add {w : Nat} {a b : BitVec w} (h : (!a.saddOverflow b) = true) : (a + b).toInt = a.toInt + b.toInt :=
  BitVec.toInt_add_of_not_saddOverflow (by simpa using h)

theorem exact_sub {w : Nat} {a b : BitVec w} (h : (!a.ssubOverflow b) = true) : (a - b).toInt = a.toInt - b.toInt :=
  BitVec.toInt_sub_of_not_ssubOverflow (by simpa using h)

theorem exact_mul {w : Nat} {a b : BitVec w} (h : (!a.smulOverflow b) = true) : (a * b).toInt = a.toInt * b.toInt :=
  BitVec.toInt_mul_of_not_smulOverflow (by simpa using h)

/-- Where an operation is known not to overflow, its result becomes a number of its own, with a fact that says what it
is. That leaves fewer cases than wrapping around. -/
elab "auxid_exact" : tactic => liftMetaTactic fun start => do
  let mut g := start
  for _ in [0:40] do
    let next ← g.withContext do
      for d in (← getLCtx) do
        if d.isImplementationDetail then continue
        let some (_, said, _) := (← instantiateMVars d.type).eq? | continue
        unless said.isAppOfArity ``Bool.not 1 do continue
        for (overflows, lemma_) in [(``BitVec.saddOverflow, ``exact_add), (``BitVec.ssubOverflow, ``exact_sub),
            (``BitVec.smulOverflow, ``exact_mul)] do
          unless said.appArg!.isAppOfArity overflows 3 do continue
          let fact ← mkAppM lemma_ #[d.toExpr]
          let type ← instantiateMVars (← inferType fact)
          let some (_, left, _) := type.eq? | continue
          let result := left.appArg!
          if result.isFVar then continue
          let used ← (← getLCtx).foldlM (init := #[]) fun all d => do
            if d.isImplementationDetail then return all
            return if (← kabstract (← instantiateMVars d.type) result).hasLooseBVars then all.push d.fvarId else all
          if used.isEmpty && !(← kabstract (← instantiateMVars (← g.getType)) result).hasLooseBVars then continue
          let (f, g') ← (← g.assert `fact type fact).intro1P
          let (moved, g') ← g'.revert (used.push f)
          let (_, g') ← g'.withContext do g'.generalize #[{ expr := result, xName? := some `x }]
          return some (← g'.introNP moved.size).2
      return none
    match next with
    | some n => g := n
    | none => break
  return [g]

/-- Takes the goal apart, so that each part only has to be right where the program gets there. -/
macro "auxid_steps" : tactic => `(tactic| (
  repeat' first | (intro _) | (refine And.intro ?_ ?_)))

macro "auxid_cases" : tactic => `(tactic| first | omega | ((repeat' split) <;> (try dsimp only at *) <;> first | omega | (split at * <;> omega)))

elab "auxid_revert" : tactic => liftMetaTactic fun g => g.withContext do
  let all := (← getLCtx).foldl (init := #[]) fun all d => if d.isImplementationDetail then all else all.push d.fvarId
  return [(← g.revert all).2]

/-- How many bits all parameters of a statement have, or nothing if one of them is no number. -/
def bitsOf : Expr → Option Nat
  | .forallE _ (.app (.const ``BitVec _) w) b _ => do return (← w.nat?) + (← bitsOf b)
  | .forallE _ (.const ``Bool _) b _ => do return 1 + (← bitsOf b)
  | .forallE _ d _ _ => if d.isAppOf ``Eq then some 0 else none
  | _ => some 0

/-- `a✝ = 7#32` as `a = 7`. A number that would be negative as a signed one is shown in both ways. -/
def shownValue (line : String) : Option String := do
  let [name, value] := line.splitOn " = " | none
  let name := (name.takeWhile (· != '✝')).toString
  if name.isEmpty || name.contains ' ' || name.contains '(' then none
  match value.splitOn "#" with
  | [number, width] =>
    let n ← number.trimAscii.toString.toInt?
    let w ← width.trimAscii.toString.toNat?
    return s!"{name} = {n}" ++ if n ≥ 2 ^ (w - 1) then s!" ({n - 2 ^ w} if it is signed)" else ""
  | [word] => if word == "true" || word == "false" then return s!"{name} = {word}" else none
  | _ => none

/-- Adds `NAME.proof` if it can. It prints `wrong for a = 1` if the statement is false, and `true for bv_decide` if only
that is known. With `bv_decide`, a proof of that kind, which trusts compiled code, is good enough. -/
elab "auxid_prove " n:ident bv:(&" bv_decide")? : command => do
  let env ← getEnv
  if env.contains (n.getId ++ `proof) then return
  let some (.defnInfo d) := env.find? (n.getId ++ `Spec) | throwError "no statement for {n.getId}"
  let few : Bool := match bitsOf d.value with | some bits => decide (bits ≤ 10) | none => false
  let spec := mkIdent (n.getId ++ `Spec)
  let proof := mkIdent (n.getId ++ `proof)
  let toI := mkIdent ``eq_toInt
  let toN := mkIdent ``eq_toNat
  let before ← get
  let run (tac : TSyntax ``Lean.Parser.Tactic.tacticSeq) : CommandElabM (Option (List String)) := do
    set { before with messages := {} }
    withScope (fun s => { s with opts := Elab.async.set (maxHeartbeats.set s.opts 200000) false }) <|
      elabCommand (← `(theorem $proof : $spec := by $tac))
    let all := (← get).messages
    if !all.hasErrors then
      modify fun s => { s with messages := before.messages }
      return none
    set before
    return some (← all.toList.mapM fun m => m.data.toString)
  let ways := #[
    ← `(Lean.Parser.Tactic.tacticSeq| (auxid_start $spec; grind)),
    ← `(Lean.Parser.Tactic.tacticSeq| (auxid_start $spec; first | (auxid_numbers $toI <;> omega) | (auxid_numbers $toN <;> omega))),
    ← `(Lean.Parser.Tactic.tacticSeq| (auxid_start $spec; first
      | (auxid_numbers $toI <;> auxid_steps <;> auxid_cases)
      | (auxid_numbers $toN <;> auxid_steps <;> auxid_cases))),
    ← `(Lean.Parser.Tactic.tacticSeq| (auxid_start $spec; auxid_steps
                                       all_goals auxid_exact
                                       all_goals first | (auxid_numbers $toI <;> omega) | (auxid_numbers $toN <;> omega))),
    ← `(Lean.Parser.Tactic.tacticSeq| (auxid_start_all $spec; first
      | (auxid_numbers $toI <;> auxid_steps <;> auxid_cases)
      | (auxid_numbers $toN <;> auxid_steps <;> auxid_cases))),
    ← `(Lean.Parser.Tactic.tacticSeq| (auxid_start_all $spec; auxid_steps
                                       all_goals ((repeat' split at *) <;> (try dsimp only at *) <;> auxid_exact <;>
                                         first | grind | (auxid_numbers $toI <;> omega) | (auxid_numbers $toN <;> omega))))]
  if few == true then -- All values, one by one.
    if (← run (← `(Lean.Parser.Tactic.tacticSeq|
        (auxid_unfold $spec; intros; apply Auxid.finish; auxid_revert; decide +kernel)))).isNone then return
  -- This one also finds out why a statement is false. Then there is no need to look further.
  let bits ← run (← `(Lean.Parser.Tactic.tacticSeq| (
    auxid_start_all $spec
    simp only [Exec.ok.injEq, reduceCtorEq] at *
    bv_decide (config := { timeout := 8 }))))
  if bits.isNone && bv.isSome then return
  if bits.isNone then
    set before
    IO.println "true for bv_decide" -- Printed now, because what comes next may take too long and be stopped.
    (← IO.getStdout).flush
  for text in bits.getD [] do
    if let [_, values] := text.splitOn "consider the following assignment:\n" then
      let shown := (values.splitOn "\n").filterMap shownValue
      IO.println s!"wrong for {", ".intercalate shown}"
      return
  for way in ways do
    if (← run way).isNone then return

end Auxid
