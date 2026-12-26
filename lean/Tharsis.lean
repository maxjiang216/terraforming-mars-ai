/-
The tile limits of the DP hold on the real Tharsis map: however and in whatever
order tiles are placed, n of them never pay more than the limit for n.
-/
import Mars
import Board
namespace Mars
open Board

/-! ### Sums over a set of spaces -/

/-- Sum of the entries of `l` whose index is in `G`. -/
def tot : List Nat → (Nat → Bool) → Nat
  | [], _ => 0
  | a :: l, G => (if G 0 then a else 0) + tot l (fun i => G (i + 1))

def add (G : Nat → Bool) (x : Nat) : Nat → Bool := fun i => G i || (i == x)

theorem tot_add : ∀ (l : List Nat) (G : Nat → Bool) (x : Nat), G x = false →
    tot l (add G x) = tot l G + l.getD x 0 := by
  intro l
  induction l with
  | nil => intro G x _; simp [tot]
  | cons a l ih =>
    intro G x hx
    cases x with
    | zero =>
      have e : (fun i => add G 0 (i + 1)) = fun i => G (i + 1) := by funext i; simp [add]
      simp only [tot, e]
      simp [add, hx]; omega
    | succ x =>
      have e : (fun i => add G (x + 1) (i + 1)) = add (fun i => G (i + 1)) x := by
        funext i; simp [add]
      simp only [tot, e, ih (fun i => G (i + 1)) x hx]
      simp [add]; omega

def ones (n : Nat) : List Nat := List.replicate n 1

theorem tot_ones_le : ∀ (n : Nat) (G : Nat → Bool), tot (ones n) G ≤ n := by
  intro n
  induction n with
  | zero => intro G; simp [ones, tot]
  | succ n ih =>
    intro G
    have := ih (fun i => G (i + 1))
    simp only [ones, List.replicate_succ, tot] at *
    split <;> omega

/-- What is left of the entries above `t`. -/
def excess (t : Nat) : List Nat → Nat
  | [] => 0
  | a :: l => (a - t) + excess t l

/-- `n` chosen entries sum to at most `n * t` plus everything above `t`, for every `t`. -/
theorem tot_le_excess (t : Nat) : ∀ (l : List Nat) (G : Nat → Bool),
    tot l G ≤ tot (ones l.length) G * t + excess t l := by
  intro l
  induction l with
  | nil => intro G; simp [tot]
  | cons a l ih =>
    intro G
    have := ih (fun i => G (i + 1))
    simp only [ones, List.length_cons, List.replicate_succ, tot, excess] at *
    rw [Nat.add_mul]
    split <;> omega

/-- For every number of entries some `t` proves the limit. -/
def fits (l limit : List Nat) : Bool :=
  (List.range (l.length + 1)).all fun n => (List.range 12).any fun t => n * t + excess t l ≤ limit.getD n 0

theorem fits_sound {l limit : List Nat} (h : fits l limit = true) (G : Nat → Bool) :
    tot l G ≤ limit.getD (tot (ones l.length) G) 0 := by
  have hn := tot_ones_le l.length G
  have h1 := List.all_eq_true.mp h _ (List.mem_range.mpr (Nat.lt_succ_of_le hn))
  obtain ⟨t, _, ht⟩ := List.any_eq_true.mp h1
  have := tot_le_excess t l G
  have ht := of_decide_eq_true ht
  omega

/-! ### Land money, for every set of at most nine oceans -/

def plus (l r : List Nat) : List Nat := List.zipWith (fun a b => a + 2 * b) l r

/-- Payouts of the land spaces once the oceans in `S` are down. -/
def pays (l : List Nat) : List (List Nat) → (Nat → Bool) → List Nat
  | [], _ => l
  | r :: rs, S => pays (if S 0 then plus l r else l) rs (fun i => S (i + 1))

def full (l : List Nat) : List (List Nat) → List Nat
  | [] => l
  | r :: rs => full (plus l r) rs

/-- Checks every choice of at most `left` rows; when all remaining rows fit, only taking them all. -/
def check (limit : List Nat) : List (List Nat) → Nat → List Nat → Bool
  | [], _, l => fits l limit
  | r :: rs, left, l =>
    if rs.length + 1 ≤ left then fits (full l (r :: rs)) limit
    else check limit rs left l && (left == 0 || check limit rs (left - 1) (plus l r))

/-- Entry by entry at most, with equal lengths. -/
inductive Below : List Nat → List Nat → Prop
  | nil : Below [] []
  | cons {a b l r} : a ≤ b → Below l r → Below (a :: l) (b :: r)

theorem Below.refl : ∀ l, Below l l
  | [] => .nil
  | _ :: l => .cons (Nat.le_refl _) (Below.refl l)
theorem Below.length {l r} (h : Below l r) : l.length = r.length := by
  induction h with
  | nil => rfl
  | cons _ _ ih => simp [ih]
theorem Below.tot {l r} (h : Below l r) : ∀ G, tot l G ≤ tot r G := by
  induction h with
  | nil => intro G; exact Nat.le_refl _
  | cons h _ ih => intro G; have := ih (fun i => G (i + 1)); simp only [Mars.tot]; split <;> omega
theorem Below.getD {l r} (h : Below l r) : ∀ x, l.getD x 0 ≤ r.getD x 0 := by
  induction h with
  | nil => intro x; exact Nat.le_refl _
  | cons h _ ih => intro x; cases x with
    | zero => simpa using h
    | succ x => simpa using ih x
theorem Below.plus {l l'} (h : Below l l') : ∀ r, r.length = l.length → Below (plus l r) (plus l' r) := by
  induction h with
  | nil => intro r _; cases r <;> exact .nil
  | cons h _ ih => intro r hr; cases r with
    | nil => simp at hr
    | cons c r => exact .cons (by simp only; omega) (ih r (by simpa using hr))
theorem below_plus : ∀ (l r : List Nat), r.length = l.length → Below l (Mars.plus l r)
  | [], r, _ => by cases r <;> exact .nil
  | a :: l, [], h => by simp at h
  | a :: l, c :: r, h => .cons (by simp only; omega) (below_plus l r (by simpa using h))
theorem Below.trans {l r} (h : Below l r) : ∀ {s}, Below r s → Below l s := by
  induction h with
  | nil => intro s h; exact h
  | cons h _ ih => intro s hs; cases hs with | cons h' hs' => exact .cons (Nat.le_trans h h') (ih hs')
theorem plus_length (l r : List Nat) (h : r.length = l.length) : (plus l r).length = l.length := by
  simp [plus, h]

theorem pays_le_full : ∀ (rs : List (List Nat)) (l l' : List Nat) (S : Nat → Bool),
    (∀ r ∈ rs, r.length = l.length) → Below l l' → Below (pays l rs S) (full l' rs) := by
  intro rs
  induction rs with
  | nil => intro l l' S _ h; exact h
  | cons r rs ih =>
    intro l l' S hr h
    have h1 := hr r (by simp)
    have h2 : ∀ q ∈ rs, q.length = l.length := fun q hq => hr q (by simp [hq])
    simp only [pays, full]
    split
    · exact ih _ _ _ (fun q hq => by rw [plus_length _ _ h1]; exact h2 q hq) (h.plus r h1)
    · exact ih _ _ _ h2 (h.trans (below_plus l' r (by rw [← h.length]; exact h1)))

theorem pays_length : ∀ (rs : List (List Nat)) (l : List Nat) (S : Nat → Bool),
    (∀ r ∈ rs, r.length = l.length) → (pays l rs S).length = l.length := by
  intro rs
  induction rs with
  | nil => intro l S _; rfl
  | cons r rs ih =>
    intro l S hr
    have h1 := hr r (by simp)
    simp only [pays]
    split
    · rw [ih _ _ (fun q hq => by rw [plus_length _ _ h1]; exact hr q (by simp [hq])), plus_length _ _ h1]
    · exact ih _ _ (fun q hq => hr q (by simp [hq]))

theorem check_sound (limit : List Nat) : ∀ (rs : List (List Nat)) (left : Nat) (l : List Nat) (S G : Nat → Bool),
    (∀ r ∈ rs, r.length = l.length) → tot (ones rs.length) S ≤ left → check limit rs left l = true →
    tot (pays l rs S) G ≤ limit.getD (tot (ones l.length) G) 0 := by
  intro rs
  induction rs with
  | nil => intro left l S G _ _ h; exact fits_sound h G
  | cons r rs ih =>
    intro left l S G hr hc h
    have h1 := hr r (by simp)
    have h2 : ∀ q ∈ rs, q.length = l.length := fun q hq => hr q (by simp [hq])
    unfold check at h
    by_cases f : rs.length + 1 ≤ left
    · rw [ite_eq_left f] at h
      have b := pays_le_full (r :: rs) l l S hr (Below.refl l)
      have := b.tot G
      have e := b.length
      rw [pays_length _ _ _ hr] at e
      have := fits_sound h G
      rw [← e] at this
      omega
    · rw [ite_eq_right f, Bool.and_eq_true, Bool.or_eq_true] at h
      simp only [ones, List.length_cons, List.replicate_succ, tot] at hc
      simp only [pays]
      by_cases s : S 0 = true
      · simp only [s, ite_true] at hc ⊢
        have z : ¬ left = 0 := by omega
        have h3 := h.2.resolve_left (by simpa using z)
        have := ih (left - 1) (plus l r) (fun i => S (i + 1)) G
          (fun q hq => by rw [plus_length _ _ h1]; exact h2 q hq) (by simp only [ones]; omega) h3
        rwa [plus_length _ _ h1] at this
      · simp only [s] at hc ⊢
        exact ih left l (fun i => S (i + 1)) G h2 (by simp only [ones]; simpa using hc) h.1

/-- More oceans never lower a payout. -/
theorem pays_mono : ∀ (rs : List (List Nat)) (l l' : List Nat) (S S' : Nat → Bool),
    (∀ r ∈ rs, r.length = l.length) → Below l l' → (∀ i, S i = true → S' i = true) →
    Below (pays l rs S) (pays l' rs S') := by
  intro rs
  induction rs with
  | nil => intro l l' S S' _ h _; exact h
  | cons r rs ih =>
    intro l l' S S' hr h hs
    have h1 := hr r (by simp)
    have h2 : ∀ q ∈ rs, q.length = l.length := fun q hq => hr q (by simp [hq])
    have h3 : ∀ q ∈ rs, q.length = (plus l r).length := fun q hq => by rw [plus_length _ _ h1]; exact h2 q hq
    have t : ∀ i, S (i + 1) = true → S' (i + 1) = true := fun i => hs (i + 1)
    simp only [pays]
    by_cases s : S 0 = true
    · simp only [s, hs 0 s, ite_true]; exact ih _ _ _ _ h3 (h.plus r h1) t
    · by_cases s' : S' 0 = true
      · simp only [s, s', ite_true]
        exact ih _ _ _ _ h2 (h.trans (below_plus l' r (by rw [← h.length]; exact h1))) t
      · simp only [s, s']; exact ih _ _ _ _ h2 h t

/-! ### Ocean money: every adjacent pair pays 2 once -/

/-- Twice the number of adjacent pairs in `S`. -/
def pairs (S : Nat → Bool) : Nat := tot (seaSea.map fun r => tot r S) S

theorem tot_map_add (f g : List Nat → Nat) : ∀ (rs : List (List Nat)) (S : Nat → Bool),
    tot (rs.map fun r => f r + g r) S = tot (rs.map f) S + tot (rs.map g) S := by
  intro rs
  induction rs with
  | nil => intro S; rfl
  | cons r rs ih => intro S; simp only [List.map_cons, tot, ih]; split <;> omega

theorem symmetric : ∀ x < 12, seaSea.map (fun r => r.getD x 0) = seaSea.getD x [] ∧ (seaSea.getD x []).getD x 0 = 0 := by
  decide +kernel

theorem pairs_add (S : Nat → Bool) (x : Nat) (hx : x < 12) (h : S x = false) :
    pairs (add S x) = pairs S + 2 * tot (seaSea.getD x []) S := by
  obtain ⟨s1, s2⟩ := symmetric x hx
  have e : (seaSea.map fun r => tot r (add S x)) = seaSea.map fun r => tot r S + r.getD x 0 :=
    List.map_congr_left fun r _ => tot_add r S x h
  have len : x < seaSea.length := by have : seaSea.length = 12 := by decide
                                     omega
  have g : (seaSea.map fun r => tot r S + r.getD x 0).getD x 0 = tot (seaSea.getD x []) S + (seaSea.getD x []).getD x 0 := by
    simp [List.getD, List.getElem?_map, List.getElem?_eq_getElem len]
  unfold pairs
  rw [e, tot_add _ _ _ h, g, s2, tot_map_add, s1]
  omega

/-- Sets of ocean areas as lists of 12 yes/no choices. -/
def choices : Nat → List (List Bool)
  | 0 => [[]]
  | n + 1 => (choices n).flatMap fun l => [false :: l, true :: l]
def bits (n : Nat) (S : Nat → Bool) : List Bool := (List.range n).map S
def set (l : List Bool) : Nat → Bool := fun i => l.getD i false

theorem mem_choices : ∀ (n : Nat) (l : List Bool), l.length = n → l ∈ choices n := by
  intro n
  induction n with
  | zero => intro l h; simp [choices, List.eq_nil_of_length_eq_zero h]
  | succ n ih =>
    intro l h
    cases l with
    | nil => simp at h
    | cons b l =>
      simp only [choices, List.mem_flatMap]
      exact ⟨l, ih l (by simpa using h), by cases b <;> simp⟩

theorem tot_congr : ∀ (l : List Nat) (S T : Nat → Bool), (∀ i < l.length, S i = T i) → tot l S = tot l T := by
  intro l
  induction l with
  | nil => intro S T _; rfl
  | cons a l ih =>
    intro S T h
    simp only [tot, h 0 (by simp), ih (fun i => S (i + 1)) (fun i => T (i + 1)) (fun i hi => h (i + 1) (by simpa using hi))]

theorem set_bits (S : Nat → Bool) (i : Nat) (h : i < 12) : S i = set (bits 12 S) i := by
  simp [set, bits, List.getD, h]

def seaOk (l : List Bool) : Bool :=
  let n := tot (ones 12) (set l)
  9 < n || tot seaCards (set l) + pairs (set l) ≤ seaMoneyMax.getD n 0

theorem sea_check : (choices 12).all seaOk = true := by decide +kernel
theorem row_lengths : (∀ r ∈ seaSea, r.length = 12) ∧ (∀ r ∈ seaLand, r.length = landCards.length) ∧
    seaLand.length = 12 ∧ seaSea.length = 12 ∧ seaCards.length = 12 ∧ seaPlants.length = 12 ∧
    landCards.length = 48 ∧ landPlants.length = 48 := by decide +kernel

theorem sea_money (S : Nat → Bool) (h : tot (ones 12) S ≤ 9) :
    tot seaCards S + pairs S ≤ seaMoneyMax.getD (tot (ones 12) S) 0 := by
  have R := row_lengths
  have c := List.all_eq_true.mp sea_check (bits 12 S) (mem_choices 12 _ (by simp [bits]))
  have same (l : List Nat) (hl : l.length = 12) : tot l (set (bits 12 S)) = tot l S :=
    (tot_congr l _ _ fun i hi => set_bits S i (by omega)).symm
  have e : pairs (set (bits 12 S)) = pairs S := by
    unfold pairs
    rw [show (seaSea.map fun r => tot r (set (bits 12 S))) = seaSea.map fun r => tot r S from
      List.map_congr_left fun r hr => same r (R.1 r hr)]
    exact same _ (by simp [R.2.2.2.1])
  simp only [seaOk, same _ R.2.2.2.2.1, same (ones 12) (by simp [ones]), e, Bool.or_eq_true, decide_eq_true_eq] at c
  omega

/-! ### The map -/

structure Tiles where
  sea : Nat → Bool
  land : Nat → Bool  -- greeneries and cities
  city : Nat → Bool

/-- Tharsis. `rule` is any further restriction on placing: greenery beside own
tiles, cities apart, spaces taken by neutral tiles, and so on. -/
def tharsis (rule : Tiles → Tile → Nat → Prop) : Map where
  β := Tiles
  σ := Nat
  some := 0
  legal b t x := rule b t x ∧ match t with
    | .ocean => x < 12 ∧ b.sea x = false ∧ tot (ones 12) b.sea < 9
    | _ => x < 48 ∧ b.land x = false
  put b t x := match t with
    | .ocean => { b with sea := add b.sea x }
    | .greenery => { b with land := add b.land x }
    | .city => { b with land := add b.land x, city := add b.city x }
  plants _ t x := match t with
    | .ocean => seaPlants.getD x 0
    | _ => landPlants.getD x 0
  money b t x := match t with
    | .ocean => 2 * tot (seaSea.getD x []) b.sea
    | _ => (pays landCards seaLand b.sea).getD x 0 - landCards.getD x 0
  cards _ t x := match t with
    | .ocean => seaCards.getD x 0
    | _ => landCards.getD x 0

def limits : Limits where
  landMoney k := landMoneyMax.getD (min k 48) 0
  landPlants k := landPlantsMax.getD (min k 48) 0
  oceanMoney k := seaMoneyMax.getD (min k 9) 0
  oceanPlants k := seaPlantsMax.getD (min k 9) 0

def nowhere : Tiles := ⟨fun _ => false, fun _ => false, fun _ => false⟩

theorem land_check : check landMoneyMax seaLand 9 landCards = true := by decide +kernel
theorem land_plants_check : fits landPlants landPlantsMax = true := by decide +kernel
theorem sea_plants_check : (List.range 10).all (fun n => (List.range 12).any fun t =>
    n * t + excess t seaPlants ≤ seaPlantsMax.getD n 0) = true := by decide +kernel

theorem getD_ones (n x : Nat) (h : x < n) : (ones n).getD x 0 = 1 := by
  simp [ones, List.getD, h]
theorem tot_empty : ∀ l, tot l (fun _ => false) = 0 := by
  intro l; induction l with
  | nil => rfl
  | cons a l ih => simp [tot, ih]

/-- What the tiles on the board can have paid, whatever the order. -/
theorem collected {rule b k o lm lp om op} (h : Placed (tharsis rule) nowhere b k o lm lp om op) :
    tot (ones 48) b.land = k ∧ tot (ones 12) b.sea = o ∧ o ≤ 9 ∧
    lm ≤ tot (pays landCards seaLand b.sea) b.land ∧ lp = tot landPlants b.land ∧
    om = tot seaCards b.sea + pairs b.sea ∧ op = tot seaPlants b.sea := by
  have R := row_lengths
  induction h with
  | start =>
    refine ⟨tot_empty _, tot_empty _, by omega, by omega, (tot_empty _).symm, ?_, (tot_empty _).symm⟩
    show 0 = tot seaCards (fun _ => false) + pairs (fun _ => false)
    simp only [pairs, tot_empty]
  | @ocean b k o lm lp om op x _ hl ih =>
    obtain ⟨i1, i2, i3, i4, i5, i6, i7⟩ := ih
    obtain ⟨_, h1, h2, h3⟩ := hl
    have a1 : tot (ones 12) (add b.sea x) = tot (ones 12) b.sea + 1 := by
      rw [tot_add _ _ _ h2, getD_ones 12 x h1]
    have a2 := (pays_mono seaLand landCards landCards b.sea (add b.sea x) R.2.1 (Below.refl _)
      (fun i hi => by simp [add, hi])).tot b.land
    have a3 := pairs_add b.sea x h1 h2
    have a4 := tot_add seaCards _ _ h2
    have a5 := tot_add seaPlants _ _ h2
    refine ⟨i1, by show tot (ones 12) (add b.sea x) = _; omega, by omega, Nat.le_trans i4 a2, i5, ?_, ?_⟩
    · show om + (2 * tot (seaSea.getD x []) b.sea + seaCards.getD x 0) = tot seaCards (add b.sea x) + pairs (add b.sea x)
      omega
    · show op + seaPlants.getD x 0 = tot seaPlants (add b.sea x)
      omega
  | @land b k o lm lp om op t x ht _ hl ih =>
    obtain ⟨i1, i2, i3, i4, i5, i6, i7⟩ := ih
    cases t with
    | ocean => exact absurd rfl ht
    | greenery | city =>
      obtain ⟨_, h1, h2⟩ := hl
      have a1 : tot (ones 48) (add b.land x) = tot (ones 48) b.land + 1 := by
        rw [tot_add _ _ _ h2, getD_ones 48 x h1]
      have a2 := tot_add (pays landCards seaLand b.sea) _ _ h2
      have a3 := tot_add landPlants _ _ h2
      have a4 : landCards.getD x 0 ≤ (pays landCards seaLand b.sea).getD x 0 := by
        have q := (pays_mono seaLand landCards landCards (fun _ => false) b.sea R.2.1 (Below.refl _) (by simp)).getD x
        have z : ∀ (rs : List (List Nat)) l, pays l rs (fun _ => false) = l := by
          intro rs; induction rs with
          | nil => intro l; rfl
          | cons r rs ih => intro l; simp [pays, ih]
        rwa [z] at q
      refine ⟨by show tot (ones 48) (add b.land x) = _; omega, i2, i3, ?_, ?_, i6, i7⟩
      · show lm + ((pays landCards seaLand b.sea).getD x 0 - landCards.getD x 0 + landCards.getD x 0) ≤
          tot (pays landCards seaLand b.sea) (add b.land x)
        omega
      · show lp + landPlants.getD x 0 = tot landPlants (add b.land x)
        omega

/-- **The DP's tile limits hold on the real map**, in any order and under any further placing rules. -/
theorem limits_valid (rule : Tiles → Tile → Nat → Prop) : limits.valid (tharsis rule) nowhere := by
  intro b k o lm lp om op h
  have R := row_lengths
  obtain ⟨i1, i2, i3, i4, i5, i6, i7⟩ := collected h
  have k48 : k ≤ 48 := i1 ▸ tot_ones_le 48 b.land
  have c1 := check_sound landMoneyMax seaLand 9 landCards b.sea b.land R.2.1 (by rw [R.2.2.1]; omega) land_check
  have c2 := fits_sound land_plants_check b.land
  have c3 := sea_money b.sea (by omega)
  rw [R.2.2.2.2.2.2.1, i1] at c1
  rw [R.2.2.2.2.2.2.2, i1] at c2
  rw [i2] at c3
  have c4 : tot seaPlants b.sea ≤ seaPlantsMax.getD o 0 := by
    obtain ⟨t, _, ht⟩ := List.any_eq_true.mp (List.all_eq_true.mp sea_plants_check o (List.mem_range.mpr (by omega)))
    have := tot_le_excess t seaPlants b.sea
    rw [R.2.2.2.2.2.1, i2] at this
    have ht := of_decide_eq_true ht
    omega
  simp only [limits, Nat.min_eq_left k48, Nat.min_eq_left i3]
  omega

theorem limits_mono : limits.mono := by
  have a : ∀ k < 48, landMoneyMax.getD k 0 ≤ landMoneyMax.getD (k + 1) 0 ∧
      landPlantsMax.getD k 0 ≤ landPlantsMax.getD (k + 1) 0 := by decide +kernel
  have b : ∀ k < 9, seaMoneyMax.getD k 0 ≤ seaMoneyMax.getD (k + 1) 0 ∧
      seaPlantsMax.getD k 0 ≤ seaPlantsMax.getD (k + 1) 0 := by decide +kernel
  have cap (f : Nat → Nat) (n : Nat) (h : ∀ k < n, f k ≤ f (k + 1)) (k : Nat) : f (min k n) ≤ f (min (k + 1) n) := by
    by_cases q : k < n
    · rw [Nat.min_eq_left (by omega), Nat.min_eq_left (by omega)]; exact h k q
    · rw [Nat.min_eq_right (by omega), Nat.min_eq_right (by omega)]; exact Nat.le_refl _
  exact ⟨cap _ 48 fun k h => (a k h).1, cap _ 48 fun k h => (a k h).2,
    cap _ 9 fun k h => (b k h).1, cap _ 9 fun k h => (b k h).2⟩

end Mars

#print axioms Mars.limits_valid
#print axioms Mars.limits_mono
