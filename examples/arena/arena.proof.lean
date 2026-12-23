/-
Proofs about arena.cpp. The statements are generated; see arena.gen.lean.
-/
import «arena.gen»

namespace Cpp.arena

/-- Rounding up to a power of two gives a multiple of it, even when the address wraps around. -/
theorem round_up (a : BitVec 64) (k : Nat) (hk : k < 64) :
    ((a + ((BitVec.twoPow 64 k - (a &&& (BitVec.twoPow 64 k - 1#64))) &&& (BitVec.twoPow 64 k - 1#64))) &&&
      (BitVec.twoPow 64 k - 1#64)) = 0#64 := by
  have hp : 2 ^ k < 2 ^ 64 := Nat.pow_lt_pow_right (by decide) hk
  have pos : 0 < 2 ^ k := Nat.two_pow_pos k
  have ht : (BitVec.twoPow 64 k).toNat = 2 ^ k := by
    rw [BitVec.toNat_twoPow, Nat.mod_eq_of_lt hp]
  have hm : (BitVec.twoPow 64 k - 1#64).toNat = 2 ^ k - 1 := by
    rw [BitVec.toNat_sub_of_le (by rw [BitVec.le_def, ht]; exact pos), ht]; rfl
  have mask : ∀ x : BitVec 64, (x &&& (BitVec.twoPow 64 k - 1#64)).toNat = x.toNat % 2 ^ k := by
    intro x
    rw [BitVec.toNat_and, hm, Nat.and_two_pow_sub_one_eq_mod]
  have dvd : 2 ^ k ∣ 2 ^ 64 := Nat.pow_dvd_pow 2 (Nat.le_of_lt hk)
  apply BitVec.eq_of_toNat_eq
  rw [mask, BitVec.toNat_add, Nat.mod_mod_of_dvd _ dvd, mask,
    BitVec.toNat_sub_of_le (by rw [BitVec.le_def, mask, ht]; exact Nat.le_of_lt (Nat.mod_lt _ pos)), mask, ht,
    Nat.add_mod_mod]
  have split := Nat.div_add_mod a.toNat (2 ^ k)
  have less := Nat.mod_lt a.toNat pos
  have : a.toNat + (2 ^ k - a.toNat % 2 ^ k) = 2 ^ k * (a.toNat / 2 ^ k + 1) := by
    rw [Nat.mul_add, Nat.mul_one]; omega
  rw [this, Nat.mul_mod_right]; rfl

theorem place.proof : place.Spec := by
  intro base length used size align h
  -- The requirements.
  simp [place.Requires, is_power_of_two] at h
  split at h <;> try (simp at h; done)
  rename_i power
  split at h <;> try (simp at h; done)
  rename_i fits
  simp only [Classical.not_imp, Decidable.not_not] at power
  obtain ⟨nonzero, bits⟩ := power
  replace fits : used ≤ length := by simpa [BitVec.ule, BitVec.le_def] using fits

  -- The alignment is a power of two, so the start is aligned.
  have hn : align.toNat ≠ 0 := fun e => nonzero (BitVec.eq_of_toNat_eq (by simpa using e))
  have hone : (align - 1#64).toNat = align.toNat - 1 :=
    BitVec.toNat_sub_of_le (by rw [BitVec.le_def]; exact Nat.one_le_iff_ne_zero.mpr hn)
  have hand : align.toNat &&& (align.toNat - 1) = 0 := by
    have := congrArg BitVec.toNat bits
    rwa [BitVec.toNat_and, hone] at this
  obtain ⟨k, hk⟩ := (Nat.and_sub_one_eq_zero_iff_isPowerOfTwo hn).mp hand
  have small : k < 64 := (Nat.pow_lt_pow_iff_right (by decide)).mp (hk ▸ align.isLt)
  have shape : align = BitVec.twoPow 64 k := by
    apply BitVec.eq_of_toNat_eq
    rw [BitVec.toNat_twoPow, hk, Nat.mod_eq_of_lt (hk ▸ align.isLt)]
  have aligned := round_up (base + used) k small
  rw [← shape, BitVec.add_assoc] at aligned

  -- The block fits.
  simp only [place]
  generalize (align - ((base + used) &&& (align - 1#64))) &&& (align - 1#64) = padding at aligned ⊢
  split
  · exact ⟨none, rfl, by simp [place.Ensures]⟩
  · rename_i room
    refine ⟨_, rfl, ?_⟩
    simp only [Bool.or_eq_true, BitVec.ult_eq_decide, decide_eq_true_eq, not_or, Nat.not_lt] at room
    have a1 : used ≤ used + padding := by bv_omega
    have a2 : used + padding ≤ used + padding + size := by bv_omega
    have a3 : used + padding + size ≤ length := by bv_omega
    have a4 : used + padding + size - (used + padding) = size := by bv_omega
    simp [place.Ensures, BitVec.ule_eq_decide_le, BitVec.not_lt.mpr a1, a2, BitVec.not_lt.mpr a3, a4, aligned]

end Cpp.arena
