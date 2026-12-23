/-
Proofs about isqrt.cpp. The statements are generated; see isqrt.gen.lean.
-/
import «isqrt.gen»

namespace Cpp.roots

/-- Before every round, the root is at least `low` and less than `high`. -/
def Inv (x : BitVec 32) (s : isqrt.loop1.State) : Prop :=
  s.low.toNat < s.high.toNat ∧ s.high.toNat ≤ 65536 ∧
    s.low.toNat * s.low.toNat ≤ x.toNat ∧ x.toNat < s.high.toNat * s.high.toNat

/-- Squares of numbers this small do not wrap around. -/
theorem square (m : BitVec 64) (h : m.toNat ≤ 65536) : (m * m).toNat = m.toNat * m.toNat := by
  rw [BitVec.toNat_mul]
  exact Nat.mod_eq_of_lt (Nat.lt_of_le_of_lt (Nat.mul_le_mul h h) (by decide))

theorem isqrt.proof : isqrt.Spec := by
  intro x _
  obtain ⟨s, run, inv, last⟩ := Auxid.loop_spec (round := isqrt.loop1 x)
    (state := { high := 65536#64, low := 0#64 }) (Inv x) (fun s => s.high.toNat - s.low.toNat)
    (fun s => Inv x s ∧ s.high.toNat = s.low.toNat + 1)
    ⟨by decide, by decide, by simp, by simpa using Nat.lt_of_lt_of_le x.isLt (by decide)⟩
    (by
      rintro ⟨high, low⟩ ⟨less, small, below, above⟩
      simp only at less small below above
      simp only [isqrt.loop1]
      split
      · rename_i more
        left
        have more : 1 < high.toNat - low.toNat := by
          simp only [BitVec.ult_eq_decide, decide_eq_true_eq] at more; bv_omega
        have mid : (low + (high - low) / 2#64).toNat = low.toNat + (high.toNat - low.toNat) / 2 := by
          have half : ((high - low) / 2#64).toNat = (high.toNat - low.toNat) / 2 := by
            rw [BitVec.toNat_udiv, BitVec.toNat_sub_of_le (by rw [BitVec.le_def]; omega)]; rfl
          rw [BitVec.toNat_add, half, Nat.mod_eq_of_lt (by omega)]
        simp only [Auxid.divU, Auxid.guard, show ((2#64 != 0#64) = true) from by decide, ite_true, Auxid.Exec.ok_bind]
        generalize low + (high - low) / 2#64 = middle at mid ⊢
        have sq := square middle (by omega)
        split <;> rename_i side <;> refine ⟨_, rfl, ⟨?_, ?_, ?_, ?_⟩, ?_⟩ <;>
          simp [BitVec.ule_eq_decide, sq] at side ⊢ <;> omega
      · rename_i done
        right
        refine ⟨_, rfl, ⟨less, small, below, above⟩, ?_⟩
        simp only [BitVec.ult_eq_decide, decide_eq_true_eq] at done
        simp only; bv_omega)
  obtain ⟨less, small, below, above⟩ := inv
  refine ⟨BitVec.setWidth 32 s.low, by simp [isqrt, run], ?_⟩
  have same : BitVec.setWidth 64 (BitVec.setWidth 32 s.low) = s.low := by
    apply BitVec.eq_of_toNat_eq
    simp only [BitVec.toNat_setWidth]; omega
  have after : (s.low + 1#64).toNat = s.high.toNat := by bv_omega
  have sq := square s.low (by omega)
  have sq' := square (s.low + 1#64) (by omega)
  rw [after] at sq'
  have wide : (BitVec.setWidth 64 x).toNat = x.toNat := by
    simp only [BitVec.toNat_setWidth]; omega
  have a : BitVec.ule (s.low * s.low) (BitVec.setWidth 64 x) = true := by
    simp only [BitVec.ule_eq_decide, decide_eq_true_eq, sq, wide]; exact below
  have b : BitVec.ult (BitVec.setWidth 64 x) ((s.low + 1#64) * (s.low + 1#64)) = true := by
    simp only [BitVec.ult_eq_decide, decide_eq_true_eq, sq', wide]; exact above
  simp only [isqrt.Ensures, same, a, b]; rfl

end Cpp.roots
