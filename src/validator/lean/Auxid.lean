/-
auxid-validator: what the generated Lean definitions are built from.

SPDX-License-Identifier: Apache-2.0 OR MIT

Integers are fixed-width bit vectors, so wrap-around is part of what is proven. Everything C++ leaves
undefined, and every failed check, becomes `Exec.panic`, and a proof has to show it is not reached. So does a
loop that never finishes.
-/
namespace Auxid

/-- The outcome of running a C++ function: a value, or a panic (which includes undefined behavior, and running
forever). -/
inductive Exec (α : Type) where
  | ok (value : α)
  | panic
  deriving Repr, DecidableEq

namespace Exec

@[reducible] def bind {α β : Type} (x : Exec α) (f : α → Exec β) : Exec β :=
  match x with
  | ok v => f v
  | panic => panic

instance : Monad Exec where
  pure := ok
  bind := bind

@[simp] theorem pure_eq {α : Type} (v : α) : (pure v : Exec α) = ok v := rfl
@[simp] theorem ok_bind {α β : Type} (v : α) (f : α → Exec β) : (ok v >>= f) = f v := rfl
@[simp] theorem panic_bind {α β : Type} (f : α → Exec β) : ((panic : Exec α) >>= f) = panic := rfl

end Exec

/-- Panics unless `h` holds. -/
@[simp] def guard {α : Type} (h : Bool) (v : α) : Exec α := if h then .ok v else .panic

variable {w n : Nat}

@[simp] def ofBool (w : Nat) (b : Bool) : BitVec w := if b then 1#w else 0#w

-- Signed arithmetic panics on overflow. Unsigned arithmetic wraps, and uses `+`, `-` and `*` directly.
@[simp] def addS (a b : BitVec w) : Exec (BitVec w) := guard (!BitVec.saddOverflow a b) (a + b)
@[simp] def subS (a b : BitVec w) : Exec (BitVec w) := guard (!BitVec.ssubOverflow a b) (a - b)
@[simp] def mulS (a b : BitVec w) : Exec (BitVec w) := guard (!BitVec.smulOverflow a b) (a * b)
@[simp] def negS (a : BitVec w) : Exec (BitVec w) := guard (a != BitVec.intMin w) (-a)

@[simp] def divU (a b : BitVec w) : Exec (BitVec w) := guard (b != 0#w) (a / b)
@[simp] def remU (a b : BitVec w) : Exec (BitVec w) := guard (b != 0#w) (a % b)
@[simp] def divS (a b : BitVec w) : Exec (BitVec w) :=
  guard (b != 0#w && !(a == BitVec.intMin w && b == BitVec.allOnes w)) (BitVec.sdiv a b)
@[simp] def remS (a b : BitVec w) : Exec (BitVec w) :=
  guard (b != 0#w && !(a == BitVec.intMin w && b == BitVec.allOnes w)) (BitVec.srem a b)

-- A negative shift amount has a huge unsigned value, so one check covers both cases. It comes first, so that
-- running the definition never builds a number with billions of bits.
@[simp] def shl (a : BitVec w) (s : BitVec n) : Exec (BitVec w) :=
  if s.toNat < w then .ok (a <<< s.toNat) else .panic
@[simp] def shrU (a : BitVec w) (s : BitVec n) : Exec (BitVec w) :=
  if s.toNat < w then .ok (a >>> s.toNat) else .panic
@[simp] def shrS (a : BitVec w) (s : BitVec n) : Exec (BitVec w) :=
  if s.toNat < w then .ok (BitVec.sshiftRight a s.toNat) else .panic

/-- `*x` on a `std::optional`. -/
@[simp] def unwrap {α : Type} (x : Option α) : Exec α :=
  match x with
  | some v => .ok v
  | none => .panic

-- Loops. `panic` is the least outcome, so a loop that never finishes is one that panics.
instance {α : Type} : Lean.Order.PartialOrder (Exec α) :=
  inferInstanceAs (Lean.Order.PartialOrder (Lean.Order.FlatOrder (Exec.panic : Exec α)))
noncomputable instance {α : Type} : Lean.Order.CCPO (Exec α) :=
  inferInstanceAs (Lean.Order.CCPO (Lean.Order.FlatOrder (Exec.panic : Exec α)))

/-- How one round of a loop ends: with another round, or with the loop's result. -/
inductive Step (σ ρ : Type) where
  | next (state : σ)
  | stop (result : ρ)
  deriving Repr, DecidableEq

/-- The result of a loop that contains a `return`. -/
inductive Exit (σ ρ : Type) where
  | left (state : σ)
  | returned (value : ρ)
  deriving Repr, DecidableEq

/-- Runs `round` from `state` until it stops. -/
def loop {σ ρ : Type} (round : σ → Exec (Step σ ρ)) (state : σ) : Exec ρ :=
  match round state with
  | .ok (.next s) => loop round s
  | .ok (.stop r) => .ok r
  | .panic => .panic
partial_fixpoint

/-- How to prove something about a loop. `Inv` holds before every round, `left` gets smaller with every round
(so the loop finishes), and `Post` holds for the result. -/
theorem loop_spec {σ ρ : Type} {round : σ → Exec (Step σ ρ)} {state : σ}
    (Inv : σ → Prop) (left : σ → Nat) (Post : ρ → Prop) (start : Inv state)
    (step : ∀ s, Inv s → (∃ s', round s = .ok (.next s') ∧ Inv s' ∧ left s' < left s) ∨
      (∃ r, round s = .ok (.stop r) ∧ Post r)) :
    ∃ r, loop round state = .ok r ∧ Post r := by
  generalize h : left state = n
  induction n using Nat.strongRecOn generalizing state with
  | ind n ih =>
    rw [loop]
    rcases step state start with ⟨s', e, inv, less⟩ | ⟨r, e, post⟩
    · simp only [e]; exact ih _ (h ▸ less) inv rfl
    · simp only [e]; exact ⟨r, rfl, post⟩

end Auxid
