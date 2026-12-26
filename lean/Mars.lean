/-
Cardless solo Terraforming Mars, and proofs that the pruning rules of the
solver never lose a win. The map (with its placement rules and payouts) and the
corporation are parameters, so every theorem holds for all of them.
-/
namespace Mars

inductive Tile | ocean | greenery | city

/-- A map: positions `β` of the tiles, spaces `σ`, what may go where, and what
placing a tile pays at that moment (ocean money is part of `money`). -/
structure Map where
  β : Type
  σ : Type
  some : σ
  legal : β → Tile → σ → Prop
  put : β → Tile → σ → β
  plants : β → Tile → σ → Nat
  money : β → Tile → σ → Nat
  cards : β → Tile → σ → Nat

structure Corp where
  greeneryPlants : Nat
  powerCost : Nat
  refund : Nat         -- CrediCor, on projects of 20 or more
  cityIncome : Nat
  cityCash : Nat       -- Tharsis
  heatMoney : Bool     -- Helion
  trAction : Bool      -- UNMI

structure State (M : Map) where
  money : Nat
  hand : Nat
  heat : Nat
  plants : Nat
  energy : Nat
  income : Nat
  plantProd : Nat
  energyProd : Nat
  heatProd : Nat
  temp : Nat
  ox : Nat
  oceans : Nat
  tr : Nat
  raised : Bool
  used : Bool
  board : M.β

variable {M N : Map}

def done (s : State M) : Prop := s.temp = 19 ∧ s.ox = 14 ∧ s.oceans = 9

def gainTr (s : State M) : State M := { s with tr := s.tr + 1, raised := true }

def placeTile (t : Tile) (x : M.σ) (s : State M) : State M :=
  { s with
    plants := s.plants + M.plants s.board t x
    money := s.money + M.money s.board t x
    hand := s.hand + M.cards s.board t x
    board := M.put s.board t x }

def okOcean (x : M.σ) (s : State M) : Prop := s.oceans < 9 → M.legal s.board .ocean x
def placeOcean (x : M.σ) (s : State M) : State M :=
  if s.oceans < 9 then gainTr { placeTile .ocean x s with oceans := s.oceans + 1 } else s

/-- `x` is the space for the ocean at 0 C, used only when that step is taken. -/
def okTemp (x : M.σ) (s : State M) : Prop := s.temp = 14 → okOcean x s
def raiseTemp (x : M.σ) (s : State M) : State M :=
  if s.temp < 19 then
    let s1 := gainTr { s with
      temp := s.temp + 1
      heatProd := s.heatProd + (if s.temp = 2 ∨ s.temp = 4 then 1 else 0) }
    if s.temp = 14 then placeOcean x s1 else s1
  else s

def okOx (x : M.σ) (s : State M) : Prop := s.ox = 7 → okTemp x s
def raiseOx (x : M.σ) (s : State M) : State M :=
  if s.ox < 14 then
    let s1 := gainTr { s with ox := s.ox + 1 }
    if s.ox = 7 then raiseTemp x s1 else s1
  else s

/-- Paying `cost`, of which `h` in heat (Helion only), and getting `back`. -/
def canPay (c : Corp) (cost h : Nat) (s : State M) : Prop :=
  h ≤ s.heat ∧ h ≤ cost ∧ cost ≤ s.money + h ∧ (c.heatMoney = false → h = 0)
def pay (cost back h : Nat) (s : State M) : State M :=
  { s with money := s.money + h - cost + back, heat := s.heat - h }

inductive Move (σ : Type)
  | power (h : Nat)
  | asteroid (h : Nat) (x : σ)
  | aquifer (h : Nat) (x : σ)
  | greenery (h : Nat) (y x : σ)
  | city (h : Nat) (y : σ)
  | plants (y x : σ)
  | heat (x : σ)
  | tr (h : Nat)
  | sell

def can (c : Corp) : Move M.σ → State M → Prop
  | .power h, s => canPay c c.powerCost h s
  | .asteroid h x, s => canPay c 14 h s ∧ s.temp < 19 ∧ okTemp x s
  | .aquifer h x, s => canPay c 18 h s ∧ s.oceans < 9 ∧ okOcean x s
  | .greenery h y x, s => canPay c 23 h s ∧ M.legal s.board .greenery y ∧ okOx x (placeTile .greenery y s)
  | .city h y, s => canPay c 25 h s ∧ M.legal s.board .city y
  | .plants y x, s => c.greeneryPlants ≤ s.plants ∧ M.legal s.board .greenery y ∧ okOx x (placeTile .greenery y s)
  | .heat x, s => 8 ≤ s.heat ∧ s.temp < 19 ∧ okTemp x s
  | .tr h, s => canPay c 3 h s ∧ c.trAction = true ∧ s.used = false ∧ s.raised = true
  | .sell, s => 0 < s.hand

def act (c : Corp) : Move M.σ → State M → State M
  | .power h, s => { pay c.powerCost 0 h s with energyProd := s.energyProd + 1 }
  | .asteroid h x, s => raiseTemp x (pay 14 0 h s)
  | .aquifer h x, s => placeOcean x (pay 18 0 h s)
  | .greenery h y x, s => raiseOx x (placeTile .greenery y (pay 23 c.refund h s))
  | .city h y, s =>
      let s1 := placeTile .city y (pay 25 (c.refund + c.cityCash) h s)
      { s1 with income := s1.income + c.cityIncome }
  | .plants y x, s => raiseOx x (placeTile .greenery y { s with plants := s.plants - c.greeneryPlants })
  | .heat x, s => raiseTemp x { s with heat := s.heat - 8 }
  | .tr h, s => gainTr { pay 3 0 h s with used := true }
  | .sell, s => { s with hand := s.hand - 1, money := s.money + 1 }

def produce (s : State M) : State M :=
  { s with
    heat := s.heat + s.energy + s.heatProd
    energy := s.energyProd
    money := s.money + s.tr + s.income
    plants := s.plants + s.plantProd
    raised := false
    used := false }

/-- Mars can be terraformed with at most `n` more production phases. -/
inductive CanWin (c : Corp) : Nat → State M → Prop
  | done {n s} : done s → CanWin c n s
  | move {n s} (m : Move M.σ) : can c m s → CanWin c n (act c m s) → CanWin c n s
  | pass {n s} : CanWin c n (produce s) → CanWin c (n + 1) s

/-! ### 1. A bound is proved by checking single moves

Any claim `P` ("may still win") that survives going backwards over every single
move holds for every position that can win. The DP table is such a `P`:
`need ≤ money`. How the table was computed does not matter. -/
theorem local_check (c : Corp) (P : Nat → State M → Prop)
    (h0 : ∀ n s, done s → P n s)
    (h1 : ∀ n s m, can c m s → P n (act c m s) → P n s)
    (h2 : ∀ n s, P n (produce s) → P (n + 1) s) :
    ∀ n s, CanWin c n s → P n s := by
  intro n s h
  induction h with
  | done h => exact h0 _ _ h
  | move m hc _ ih => exact h1 _ _ m hc ih
  | pass _ ih => exact h2 _ _ ih

/-! ### 2. Simulation: a more generous board, or more resources, never hurts -/

/-- `N` is at least as generous as `M`. `K b b' cm cp`: tiles `b` on `M` match
`b'` on `N`, where `N` has paid at least `cm` money and `cp` plants more. -/
structure Relax (M N : Map) where
  K : M.β → N.β → Nat → Nat → Prop
  step : ∀ {b b' cm cp} (t : Tile) (x : M.σ), K b b' cm cp → M.legal b t x →
    ∃ y cm' cp', N.legal b' t y ∧ K (M.put b t x) (N.put b' t y) cm' cp' ∧
      cm' + (M.money b t x + M.cards b t x) ≤ cm + (N.money b' t y + N.cards b' t y) ∧
      cp' + M.plants b t x ≤ cp + N.plants b' t y

def asMoney (c : Corp) (heat : Nat) : Nat := if c.heatMoney then heat else 0

/-- `a` (on `N`) is at least as good as `b` (on `M`). Cards count as money. -/
structure Better (c : Corp) (R : Relax M N) (b : State M) (a : State N) : Prop where
  goods : ∃ cm cp, R.K b.board a.board cm cp ∧
    b.money + b.hand + cm + asMoney c b.heat ≤ a.money + a.hand + asMoney c a.heat ∧
    b.plants + cp ≤ a.plants
  heat : b.heat ≤ a.heat
  energy : b.energy ≤ a.energy
  income : b.income ≤ a.income
  plantProd : b.plantProd ≤ a.plantProd
  energyProd : b.energyProd ≤ a.energyProd
  heatProd : b.heatProd ≤ a.heatProd
  temp : b.temp = a.temp
  ox : b.ox = a.ox
  oceans : b.oceans = a.oceans
  tr : b.tr ≤ a.tr
  raised : b.raised = true → a.raised = true
  used : a.used = true → b.used = true

variable {c : Corp} {R : Relax M N} {b : State M} {a : State N}

theorem Better.gainTr (h : Better c R b a) : Better c R (gainTr b) (gainTr a) :=
  { h with tr := Nat.succ_le_succ h.tr, raised := fun _ => rfl }

theorem Better.placeTile (h : Better c R b a) (t : Tile) (x : M.σ) (hl : M.legal b.board t x) :
    ∃ y, N.legal a.board t y ∧ Better c R (placeTile t x b) (placeTile t y a) := by
  obtain ⟨cm, cp, hK, hm, hp⟩ := h.goods
  obtain ⟨y, cm', cp', hy, hK', hm', hp'⟩ := R.step t x hK hl
  refine ⟨y, hy, { h with goods := ⟨cm', cp', hK', ?_, ?_⟩ }⟩
  · simp only [Mars.placeTile]; omega
  · simp only [Mars.placeTile]; omega

theorem Better.placeOcean (h : Better c R b a) (x : M.σ) (ok : okOcean x b) :
    ∃ y, okOcean y a ∧ Better c R (placeOcean x b) (placeOcean y a) := by
  have e := h.oceans
  by_cases ho : b.oceans < 9
  · obtain ⟨y, hy, hb⟩ := h.placeTile .ocean x (ok ho)
    refine ⟨y, fun _ => hy, ?_⟩
    have ha : a.oceans < 9 := by omega
    simp only [Mars.placeOcean, ho, ha, ite_true]
    exact Better.gainTr { hb with oceans := by simp [e] }
  · refine ⟨N.some, fun ha => absurd ha (by omega), ?_⟩
    have ha : ¬ a.oceans < 9 := by omega
    simp only [Mars.placeOcean, ho, ha, ite_false]
    exact h

theorem Better.raiseTemp (h : Better c R b a) (x : M.σ) (ok : okTemp x b) :
    ∃ y, okTemp y a ∧ Better c R (raiseTemp x b) (raiseTemp y a) := by
  have e := h.temp
  by_cases ht : b.temp < 19
  · have ha : a.temp < 19 := by omega
    have base : Better c R
        (Mars.gainTr { b with temp := b.temp + 1, heatProd := b.heatProd + (if b.temp = 2 ∨ b.temp = 4 then 1 else 0) })
        (Mars.gainTr { a with temp := a.temp + 1, heatProd := a.heatProd + (if a.temp = 2 ∨ a.temp = 4 then 1 else 0) }) := by
      refine Better.gainTr { h with temp := by simp [e], heatProd := ?_ }
      have := h.heatProd
      simp only [e]; omega
    by_cases h14 : b.temp = 14
    · have a14 : a.temp = 14 := by omega
      obtain ⟨y, hy, hb⟩ := base.placeOcean x (ok h14)
      refine ⟨y, fun _ => hy, ?_⟩
      simp only [Mars.raiseTemp, ht, ha, ite_true]
      rw [ite_eq_left h14, ite_eq_left a14]
      exact hb
    · have a14 : ¬ a.temp = 14 := by omega
      refine ⟨N.some, fun q => absurd q a14, ?_⟩
      simp only [Mars.raiseTemp, ht, ha, ite_true]
      rw [ite_eq_right h14, ite_eq_right a14]
      exact base
  · have ha : ¬ a.temp < 19 := by omega
    refine ⟨N.some, fun q => absurd q (by omega), ?_⟩
    simp only [Mars.raiseTemp, ht, ha, ite_false]
    exact h

theorem Better.raiseOx (h : Better c R b a) (x : M.σ) (ok : okOx x b) :
    ∃ y, okOx y a ∧ Better c R (raiseOx x b) (raiseOx y a) := by
  have e := h.ox
  by_cases ht : b.ox < 14
  · have ha : a.ox < 14 := by omega
    have base : Better c R (Mars.gainTr { b with ox := b.ox + 1 }) (Mars.gainTr { a with ox := a.ox + 1 }) :=
      Better.gainTr { h with ox := by simp [e] }
    by_cases h7 : b.ox = 7
    · have a7 : a.ox = 7 := by omega
      obtain ⟨y, hy, hb⟩ := base.raiseTemp x (ok h7)
      refine ⟨y, fun _ => hy, ?_⟩
      simp only [Mars.raiseOx, ht, ha, ite_true]
      rw [ite_eq_left h7, ite_eq_left a7]
      exact hb
    · have a7 : ¬ a.ox = 7 := by omega
      refine ⟨N.some, fun q => absurd q a7, ?_⟩
      simp only [Mars.raiseOx, ht, ha, ite_true]
      rw [ite_eq_right h7, ite_eq_right a7]
      exact base
  · have ha : ¬ a.ox < 14 := by omega
    refine ⟨N.some, fun q => absurd q (by omega), ?_⟩
    simp only [Mars.raiseOx, ht, ha, ite_false]
    exact h

/-- With its cards sold, the better position can pay whatever the other pays. -/
theorem Better.pay (h : Better c R b a) (ha : a.hand = 0) {cost u : Nat} (back : Nat)
    (hc : canPay c cost u b) :
    ∃ v, canPay c cost v a ∧ Better c R (pay cost back u b) (pay cost back v a) := by
  obtain ⟨cm, cp, hK, hm, hp⟩ := h.goods
  obtain ⟨h1, h2, h3, h4⟩ := hc
  have hh := h.heat
  cases q : c.heatMoney with
  | false =>
    have u0 := h4 q
    subst u0
    simp only [asMoney, q] at hm
    refine ⟨0, ⟨by omega, by omega, ?_, fun _ => rfl⟩,
      { h with goods := ⟨cm, cp, hK, ?_, hp⟩, heat := ?_ }⟩
    · simp at hm; omega
    · simp only [Mars.pay, asMoney, q]; simp at hm ⊢; omega
    · simp only [Mars.pay]; omega
  | true =>
    simp only [asMoney, q, ite_true] at hm
    refine ⟨cost - a.money, ⟨by omega, by omega, by omega, fun z => by simp [q] at z⟩,
      { h with goods := ⟨cm, cp, hK, ?_, hp⟩, heat := ?_ }⟩
    · simp only [Mars.pay, asMoney, q, ite_true]; omega
    · simp only [Mars.pay]; omega

theorem Better.produce (h : Better c R b a) : Better c R (produce b) (produce a) := by
  obtain ⟨cm, cp, hK, hm, hp⟩ := h.goods
  have h1 := h.heat; have h2 := h.energy; have h3 := h.income; have h4 := h.plantProd
  have h5 := h.heatProd; have h6 := h.tr
  refine { h with goods := ⟨cm, cp, hK, ?_, ?_⟩, heat := ?_, energy := h.energyProd,
                  raised := fun q => ?_, used := fun q => ?_ }
  · simp only [Mars.produce, asMoney] at hm ⊢
    split at hm <;> simp_all <;> omega
  · simp only [Mars.produce]; omega
  · simp only [Mars.produce]; omega
  · simp [Mars.produce] at q
  · simp [Mars.produce] at q

def sold (s : State M) : State M := { s with money := s.money + s.hand, hand := 0 }

/-- Selling every card at once is always possible ... -/
theorem win_of_sold {n : Nat} : ∀ (k : Nat) (s : State M), s.hand = k → CanWin c n (sold s) → CanWin c n s := by
  intro k
  induction k with
  | zero =>
    intro s hs h
    have : sold s = s := by cases s; simp_all [sold]
    rwa [this] at h
  | succ k ih =>
    intro s hs h
    refine .move .sell (by simp [can]; omega) (ih _ (by simp [act]; omega) ?_)
    have : sold (act c .sell s) = sold s := by
      simp only [sold, act]
      congr 1
      omega
    rwa [this]

theorem Better.sold (h : Better c R b a) : Better c R b (sold a) := by
  obtain ⟨cm, cp, hK, hm, hp⟩ := h.goods
  exact { h with goods := ⟨cm, cp, hK, by simp only [Mars.sold]; omega, hp⟩ }

/-- **Master theorem.** If `a` is at least as good as `b`, every win from `b`
gives a win from `a` in no more generations. -/
theorem better_wins {n : Nat} (hw : CanWin c n b) : ∀ a : State N, Better c R b a → CanWin c n a := by
  induction hw with
  | done h =>
    intro a hb
    obtain ⟨h1, h2, h3⟩ := h
    exact .done ⟨hb.temp ▸ h1, hb.ox ▸ h2, hb.oceans ▸ h3⟩
  | pass _ ih => intro a hb; exact .pass (ih _ hb.produce)
  | @move n s m hc _ ih =>
    intro a0 hb0
    refine win_of_sold _ a0 rfl ?_
    have hb := hb0.sold
    generalize hs : Mars.sold a0 = a at hb
    have h0 : a.hand = 0 := by rw [← hs]; rfl
    clear hs hb0
    have eT := hb.temp
    have eO := hb.oceans
    cases m with
    | power u =>
      obtain ⟨v, hv, hb1⟩ := hb.pay h0 0 hc
      exact .move (.power v) hv (ih _ { hb1 with energyProd := Nat.succ_le_succ hb.energyProd })
    | asteroid u x =>
      obtain ⟨v, hv, hb1⟩ := hb.pay h0 0 hc.1
      obtain ⟨y, hy, hb2⟩ := hb1.raiseTemp x hc.2.2
      exact .move (.asteroid v y) ⟨hv, eT ▸ hc.2.1, hy⟩ (ih _ hb2)
    | aquifer u x =>
      obtain ⟨v, hv, hb1⟩ := hb.pay h0 0 hc.1
      obtain ⟨y, hy, hb2⟩ := hb1.placeOcean x hc.2.2
      exact .move (.aquifer v y) ⟨hv, eO ▸ hc.2.1, hy⟩ (ih _ hb2)
    | greenery u z x =>
      obtain ⟨v, hv, hb1⟩ := hb.pay h0 c.refund hc.1
      obtain ⟨w, hw, hb2⟩ := hb1.placeTile .greenery z hc.2.1
      obtain ⟨y, hy, hb3⟩ := hb2.raiseOx x hc.2.2
      exact .move (.greenery v w y) ⟨hv, hw, hy⟩ (ih _ hb3)
    | city u z =>
      obtain ⟨v, hv, hb1⟩ := hb.pay h0 (c.refund + c.cityCash) hc.1
      obtain ⟨w, hw, hb2⟩ := hb1.placeTile .city z hc.2
      exact .move (.city v w) ⟨hv, hw⟩ (ih _ { hb2 with income := Nat.add_le_add_right hb2.income _ })
    | plants z x =>
      obtain ⟨cm, cp, hK, hm, hp⟩ := hb.goods
      have hc1 := hc.1
      have hb1 : Better c R { s with plants := s.plants - c.greeneryPlants }
          { a with plants := a.plants - c.greeneryPlants } :=
        { hb with goods := ⟨cm, cp, hK, hm, by simp only; omega⟩ }
      obtain ⟨w, hw, hb2⟩ := hb1.placeTile .greenery z hc.2.1
      obtain ⟨y, hy, hb3⟩ := hb2.raiseOx x hc.2.2
      exact .move (.plants w y) ⟨by omega, hw, hy⟩ (ih _ hb3)
    | heat x =>
      obtain ⟨cm, cp, hK, hm, hp⟩ := hb.goods
      have hc1 := hc.1
      have hh := hb.heat
      have hb1 : Better c R { s with heat := s.heat - 8 } { a with heat := a.heat - 8 } :=
        { hb with
          goods := ⟨cm, cp, hK, by
            simp only [asMoney] at hm ⊢
            split at hm <;> simp_all <;> omega, hp⟩
          heat := by simp only; omega }
      obtain ⟨y, hy, hb2⟩ := hb1.raiseTemp x hc.2.2
      exact .move (.heat y) ⟨by omega, eT ▸ hc.2.1, hy⟩ (ih _ hb2)
    | tr u =>
      obtain ⟨h1, h2, h3, h4⟩ := hc
      obtain ⟨v, hv, hb1⟩ := hb.pay h0 0 h1
      refine .move (.tr v) ⟨hv, h2, ?_, hb.raised h4⟩ (ih _ (Better.gainTr { hb1 with used := fun _ => rfl }))
      cases q : a.used with
      | false => rfl
      | true => exact absurd (hb.used q) (by simp [h3])
    | sell =>
      obtain ⟨cm, cp, hK, hm, hp⟩ := hb.goods
      have hc1 : 0 < s.hand := hc
      refine ih a { hb with goods := ⟨cm, cp, hK, ?_, hp⟩ }
      simp only [act]; omega

/-- The same map, tiles equal, nothing owed. -/
def Relax.same (M : Map) : Relax M M where
  K b b' cm cp := b = b' ∧ cm = 0 ∧ cp = 0
  step := by
    rintro b b' cm cp t x ⟨rfl, rfl, rfl⟩ hl
    exact ⟨x, 0, 0, hl, ⟨rfl, rfl, rfl⟩, by omega, by omega⟩

/-- **Dominance pruning is sound**, for every corporation and map: same tiles
and parameters, and at least as much of everything (cards count as money). -/
theorem dominance {n : Nat} {b a : State M} (h : Better c (Relax.same M) b a) (hw : CanWin c n b) :
    CanWin c n a := better_wins hw a h

/-- **Selling all cards at once loses nothing.** -/
theorem sell_at_once {n : Nat} (s : State M) : CanWin c n s ↔ CanWin c n (sold s) := by
  refine ⟨fun h => dominance ?_ h, win_of_sold _ s rfl⟩
  exact ⟨⟨0, 0, ⟨rfl, rfl, rfl⟩, by simp only [sold]; omega, Nat.le_refl _⟩, Nat.le_refl _, Nat.le_refl _,
    Nat.le_refl _, Nat.le_refl _, Nat.le_refl _, Nat.le_refl _, rfl, rfl, rfl, Nat.le_refl _, id, id⟩

/-! ### 3. The DP's board without geometry is a relaxation -/

/-- Tiles reachable from `b0`: `k` on land and `o` oceans, which paid `lm`/`lp`
and `om`/`op` money (with cards) and plants. -/
inductive Placed (M : Map) (b0 : M.β) : M.β → Nat → Nat → Nat → Nat → Nat → Nat → Prop
  | start : Placed M b0 b0 0 0 0 0 0 0
  | ocean {b k o lm lp om op} (x : M.σ) : Placed M b0 b k o lm lp om op → M.legal b .ocean x →
      Placed M b0 (M.put b .ocean x) k (o + 1) lm lp (om + (M.money b .ocean x + M.cards b .ocean x)) (op + M.plants b .ocean x)
  | land {b k o lm lp om op} (t : Tile) (x : M.σ) : t ≠ .ocean → Placed M b0 b k o lm lp om op → M.legal b t x →
      Placed M b0 (M.put b t x) (k + 1) o (lm + (M.money b t x + M.cards b t x)) (lp + M.plants b t x) om op

/-- Most that `k` land tiles or `o` oceans can have paid together. -/
structure Limits where
  landMoney : Nat → Nat
  landPlants : Nat → Nat
  oceanMoney : Nat → Nat
  oceanPlants : Nat → Nat

def Limits.valid (L : Limits) (M : Map) (b0 : M.β) : Prop :=
  ∀ b k o lm lp om op, Placed M b0 b k o lm lp om op →
    lm ≤ L.landMoney k ∧ lp ≤ L.landPlants k ∧ om ≤ L.oceanMoney o ∧ op ≤ L.oceanPlants o

/-- The DP's board: only the numbers of tiles; each tile pays the next step of the limits. -/
def Limits.map (L : Limits) : Map where
  β := Nat × Nat
  σ := Unit
  some := ()
  legal _ _ _ := True
  put b t _ := match t with | .ocean => (b.1, b.2 + 1) | _ => (b.1 + 1, b.2)
  plants b t _ := match t with
    | .ocean => L.oceanPlants (b.2 + 1) - L.oceanPlants b.2
    | _ => L.landPlants (b.1 + 1) - L.landPlants b.1
  money b t _ := match t with
    | .ocean => L.oceanMoney (b.2 + 1) - L.oceanMoney b.2
    | _ => L.landMoney (b.1 + 1) - L.landMoney b.1
  cards _ _ _ := 0

/-- The credit: what the limits allow, minus what was collected. -/
def Limits.relax (L : Limits) (M : Map) (b0 : M.β) (hL : L.valid M b0) : Relax M L.map where
  K b n cm cp := ∃ lm lp om op, Placed M b0 b n.1 n.2 lm lp om op ∧
    cm + lm + om = L.landMoney n.1 + L.oceanMoney n.2 ∧ cp + lp + op = L.landPlants n.1 + L.oceanPlants n.2
  step := by
    rintro b ⟨k, o⟩ cm cp t x ⟨lm, lp, om, op, hP, hm, hp⟩ hl
    have old := hL _ _ _ _ _ _ _ hP
    cases t with
    | ocean =>
      have P' := Placed.ocean x hP hl
      have new := hL _ _ _ _ _ _ _ P'
      refine ⟨(), L.landMoney k + L.oceanMoney (o + 1) - (lm + (om + (M.money b .ocean x + M.cards b .ocean x))), L.landPlants k + L.oceanPlants (o + 1) - (lp + (op + M.plants b .ocean x)), trivial,
        ⟨_, _, _, _, P', ?_, ?_⟩, ?_, ?_⟩ <;> simp only [Limits.map] at * <;> omega
    | greenery =>
      have P' := Placed.land .greenery x (by simp) hP hl
      have new := hL _ _ _ _ _ _ _ P'
      refine ⟨(), L.landMoney (k + 1) + L.oceanMoney o - (lm + (M.money b .greenery x + M.cards b .greenery x) + om), L.landPlants (k + 1) + L.oceanPlants o - (lp + M.plants b .greenery x + op), trivial,
        ⟨_, _, _, _, P', ?_, ?_⟩, ?_, ?_⟩ <;> simp only [Limits.map] at * <;> omega
    | city =>
      have P' := Placed.land .city x (by simp) hP hl
      have new := hL _ _ _ _ _ _ _ P'
      refine ⟨(), L.landMoney (k + 1) + L.oceanMoney o - (lm + (M.money b .city x + M.cards b .city x) + om), L.landPlants (k + 1) + L.oceanPlants o - (lp + M.plants b .city x + op), trivial,
        ⟨_, _, _, _, P', ?_, ?_⟩, ?_, ?_⟩ <;> simp only [Limits.map] at * <;> omega

/-- **The relaxation is sound**: if the game without geometry cannot be won from
the matching position (tile credit added), the real one cannot either. -/
theorem relaxation (L : Limits) (b0 : M.β) (hL : L.valid M b0) {n : Nat} {s : State M} {a : State L.map}
    (h : Better c (L.relax M b0 hL) s a) (no : ¬ CanWin c n a) : ¬ CanWin c n s :=
  fun hw => no (better_wins hw a h)

/-! ### 4. Power plants can be bought last in every generation -/

inductive PowerLast (c : Corp) : Nat → Bool → State M → Prop
  | done {n p s} : done s → PowerLast c n p s
  | power {n p s} (h : Nat) : can c (.power h) s → PowerLast c n true (act c (.power h) s) → PowerLast c n p s
  | move {n s} (m : Move M.σ) : (∀ h, m ≠ .power h) → can c m s → PowerLast c n false (act c m s) → PowerLast c n false s
  | pass {n p s} : PowerLast c n false (produce s) → PowerLast c (n + 1) p s

/-- `s` can still pay for the power plant. -/
def spare (c : Corp) (h : Nat) (s : State M) : Prop := c.powerCost ≤ s.money + h

theorem power_gainTr (h : Nat) (s : State M) :
    gainTr (act c (.power h) s) = act c (.power h) (gainTr s) := rfl

theorem power_placeTile {h : Nat} (t : Tile) (x : M.σ) {s : State M} (q : spare c h s) :
    placeTile t x (act c (.power h) s) = act c (.power h) (placeTile t x s) ∧ spare c h (placeTile t x s) := by
  simp only [spare, placeTile, act, pay, State.mk.injEq, and_true] at *
  omega

theorem power_placeOcean {h : Nat} (x : M.σ) {s : State M} (q : spare c h s) :
    placeOcean x (act c (.power h) s) = act c (.power h) (placeOcean x s) ∧ spare c h (placeOcean x s) := by
  by_cases o : s.oceans < 9
  · have o' : (act c (.power h) s).oceans < 9 := o
    obtain ⟨e, q'⟩ := power_placeTile .ocean x q
    simp only [placeOcean, o, o', ite_true]
    refine ⟨?_, q'⟩
    rw [e]; rfl
  · have o' : ¬ (act c (.power h) s).oceans < 9 := o
    simp only [placeOcean, o, o', ite_false]
    exact ⟨trivial, q⟩

theorem power_raiseTemp {h : Nat} (x : M.σ) {s : State M} (q : spare c h s) :
    raiseTemp x (act c (.power h) s) = act c (.power h) (raiseTemp x s) ∧ spare c h (raiseTemp x s) := by
  by_cases o : s.temp < 19
  · have o' : (act c (.power h) s).temp < 19 := o
    simp only [raiseTemp, o, o', ite_true]
    by_cases p : s.temp = 14
    · have p' : (act c (.power h) s).temp = 14 := p
      rw [ite_eq_left p, ite_eq_left p']
      exact power_placeOcean x (s := gainTr { s with
        temp := s.temp + 1, heatProd := s.heatProd + (if s.temp = 2 ∨ s.temp = 4 then 1 else 0) }) q
    · have p' : ¬ (act c (.power h) s).temp = 14 := p
      rw [ite_eq_right p, ite_eq_right p']
      exact ⟨rfl, q⟩
  · have o' : ¬ (act c (.power h) s).temp < 19 := o
    simp only [raiseTemp, o, o', ite_false]
    exact ⟨trivial, q⟩

theorem power_raiseOx {h : Nat} (x : M.σ) {s : State M} (q : spare c h s) :
    raiseOx x (act c (.power h) s) = act c (.power h) (raiseOx x s) ∧ spare c h (raiseOx x s) := by
  by_cases o : s.ox < 14
  · have o' : (act c (.power h) s).ox < 14 := o
    simp only [raiseOx, o, o', ite_true]
    by_cases p : s.ox = 7
    · have p' : (act c (.power h) s).ox = 7 := p
      rw [ite_eq_left p, ite_eq_left p']
      exact power_raiseTemp x (s := gainTr { s with ox := s.ox + 1 }) q
    · have p' : ¬ (act c (.power h) s).ox = 7 := p
      rw [ite_eq_right p, ite_eq_right p']
      exact ⟨rfl, q⟩
  · have o' : ¬ (act c (.power h) s).ox < 14 := o
    simp only [raiseOx, o, o', ite_false]
    exact ⟨trivial, q⟩

theorem power_pay {h cost u : Nat} (back : Nat) {s : State M} (hp : canPay c c.powerCost h s)
    (hm : canPay c cost u (act c (.power h) s)) :
    canPay c cost u s ∧ pay cost back u (act c (.power h) s) = act c (.power h) (pay cost back u s) ∧
      spare c h (pay cost back u s) ∧ h ≤ (pay cost back u s).heat := by
  obtain ⟨a1, a2, a3, a4⟩ := hp
  obtain ⟨b1, b2, b3, b4⟩ := hm
  simp only [act, pay, spare, canPay, State.mk.injEq, and_true, true_and] at *
  refine ⟨⟨by omega, by omega, by omega, b4⟩, by omega, by omega, by omega⟩

theorem heat_placeOcean (x : M.σ) (s : State M) : (placeOcean x s).heat = s.heat := by
  unfold placeOcean; split <;> rfl
theorem heat_raiseTemp (x : M.σ) (s : State M) : (raiseTemp x s).heat = s.heat := by
  simp only [raiseTemp]
  by_cases o : s.temp < 19
  · by_cases p : s.temp = 14
    · rw [ite_eq_left o, ite_eq_left p, heat_placeOcean]; rfl
    · rw [ite_eq_left o, ite_eq_right p]; rfl
  · rw [ite_eq_right o]
theorem heat_raiseOx (x : M.σ) (s : State M) : (raiseOx x s).heat = s.heat := by
  simp only [raiseOx]
  by_cases o : s.ox < 14
  · by_cases p : s.ox = 7
    · rw [ite_eq_left o, ite_eq_left p, heat_raiseTemp]; rfl
    · rw [ite_eq_left o, ite_eq_right p]; rfl
  · rw [ite_eq_right o]

/-- A move made after a power plant can be made before it, with the same result. -/
theorem power_swap {h : Nat} {s : State M} (m : Move M.σ) (hm : ∀ h, m ≠ .power h)
    (hp : can c (.power h) s) (hc : can c m (act c (.power h) s)) :
    can c m s ∧ can c (.power h) (act c m s) ∧ act c m (act c (.power h) s) = act c (.power h) (act c m s) := by
  have hp0 : canPay c c.powerCost h s := hp
  obtain ⟨a1, a2, a3, a4⟩ := hp
  cases m with
  | power u => exact absurd rfl (hm u)
  | asteroid u x =>
    obtain ⟨p1, p2, p3, p4⟩ := power_pay 0 hp0 hc.1
    obtain ⟨q1, q2⟩ := power_raiseTemp x p3
    refine ⟨⟨p1, hc.2⟩, ⟨?_, a2, q2, a4⟩, ?_⟩
    · simp only [act]; rw [heat_raiseTemp]; exact p4
    · show raiseTemp x _ = _; rw [p2, q1]; rfl
  | aquifer u x =>
    obtain ⟨p1, p2, p3, p4⟩ := power_pay 0 hp0 hc.1
    obtain ⟨q1, q2⟩ := power_placeOcean x p3
    refine ⟨⟨p1, hc.2⟩, ⟨?_, a2, q2, a4⟩, ?_⟩
    · simp only [act]; rw [heat_placeOcean]; exact p4
    · show placeOcean x _ = _; rw [p2, q1]; rfl
  | greenery u y x =>
    obtain ⟨p1, p2, p3, p4⟩ := power_pay c.refund hp0 hc.1
    obtain ⟨q1, q2⟩ := power_placeTile .greenery y p3
    obtain ⟨r1, r2⟩ := power_raiseOx x q2
    refine ⟨⟨p1, hc.2⟩, ⟨?_, a2, r2, a4⟩, ?_⟩
    · simp only [act]; rw [heat_raiseOx]; exact p4
    · show raiseOx x (placeTile .greenery y _) = _; rw [p2, q1, r1]; rfl
  | city u y =>
    obtain ⟨p1, p2, p3, p4⟩ := power_pay (c.refund + c.cityCash) hp0 hc.1
    obtain ⟨q1, q2⟩ := power_placeTile .city y p3
    refine ⟨⟨p1, hc.2⟩, ⟨p4, a2, q2, a4⟩, ?_⟩
    show { placeTile .city y (pay 25 (c.refund + c.cityCash) u (act c (.power h) s)) with
      income := (placeTile .city y (pay 25 (c.refund + c.cityCash) u (act c (.power h) s))).income + c.cityIncome } = _
    rw [p2, q1]; rfl
  | plants y x =>
    have p3 : spare c h { s with plants := s.plants - c.greeneryPlants } := a3
    obtain ⟨q1, q2⟩ := power_placeTile .greenery y p3
    obtain ⟨r1, r2⟩ := power_raiseOx x q2
    refine ⟨hc, ⟨?_, a2, r2, a4⟩, ?_⟩
    · simp only [act]; rw [heat_raiseOx]; exact a1
    · show raiseOx x (placeTile .greenery y (act c (.power h) { s with plants := s.plants - c.greeneryPlants })) = _
      rw [q1, r1]; rfl
  | heat x =>
    have h8 : 8 ≤ s.heat - h := hc.1
    have p3 : spare c h { s with heat := s.heat - 8 } := a3
    obtain ⟨q1, q2⟩ := power_raiseTemp x p3
    refine ⟨⟨by omega, hc.2⟩, ⟨?_, a2, q2, a4⟩, ?_⟩
    · simp only [act]; rw [heat_raiseTemp]; show h ≤ s.heat - 8; omega
    · have e : ({ act c (.power h) s with heat := (act c (.power h) s).heat - 8 } : State M)
          = act c (.power h) { s with heat := s.heat - 8 } := by
        simp only [act, pay, State.mk.injEq, and_true, true_and]
        omega
      show raiseTemp x { act c (.power h) s with heat := (act c (.power h) s).heat - 8 } = _
      rw [e, q1]; rfl
  | tr u =>
    obtain ⟨p1, p2, p3, p4⟩ := power_pay 0 hp0 hc.1
    refine ⟨⟨p1, hc.2⟩, ⟨p4, a2, p3, a4⟩, ?_⟩
    show gainTr { pay 3 0 u (act c (.power h) s) with used := true } = _
    rw [p2]; rfl
  | sell =>
    refine ⟨hc, ⟨a1, a2, ?_, a4⟩, ?_⟩
    · simp only [act]; omega
    · simp only [act, pay, State.mk.injEq, and_true]
      omega

theorem power_first_to_last {n : Nat} {p : Bool} {t : State M} (hw : PowerLast c n p t) :
    ∀ (h : Nat) (s : State M), can c (.power h) s → t = act c (.power h) s → PowerLast c n false s := by
  induction hw with
  | done d => intro h s _ e; subst e; exact .done d
  | power u hu w _ => intro h s hs e; subst e; exact .power h hs (.power u hu w)
  | pass w _ => intro h s hs e; subst e; exact .power h hs (.pass w)
  | move m hm hc _ ih =>
    intro h s hs e
    subst e
    obtain ⟨h1, h2, h3⟩ := power_swap m hm hs hc
    exact .move m hm h1 (ih h _ h2 h3)

/-- **Buying power plants last loses nothing.** -/
theorem power_last {n : Nat} {s : State M} (hw : CanWin c n s) : PowerLast c n false s := by
  induction hw with
  | done d => exact .done d
  | pass _ ih => exact .pass ih
  | @move n s m hc _ ih =>
    by_cases hm : ∃ h, m = .power h
    · obtain ⟨h, rfl⟩ := hm
      exact power_first_to_last ih h s hc rfl
    · exact .move m (fun h e => hm ⟨h, e⟩) hc ih

/-! ### 5. On the DP's board, heat and plants can be converted at once

Not for Helion or UNMI, whose heat has other uses. `a` has made `i` heat and
`j` plant conversions that `b` still has to make; whenever `b` makes one, `a`
does nothing, and otherwise `a` copies `b`. -/

structure Limits.mono (L : Limits) : Prop where
  lm : ∀ k, L.landMoney k ≤ L.landMoney (k + 1)
  lp : ∀ k, L.landPlants k ≤ L.landPlants (k + 1)
  om : ∀ k, L.oceanMoney k ≤ L.oceanMoney (k + 1)
  op : ∀ k, L.oceanPlants k ≤ L.oceanPlants (k + 1)

def warm (t : Nat) : Nat := (if 3 ≤ t then 1 else 0) + (if 5 ≤ t then 1 else 0)

/-- `a` leads by `j` greeneries, `d` temperature steps and `z` oceans, up to the maxima. -/
structure Lead (g : Nat) (L : Limits) (i j d z : Nat) (b a : State L.map) : Prop where
  bo : b.board.2 = b.oceans
  ao : a.board.2 = a.oceans
  land : a.board.1 = b.board.1 + j
  ox : a.ox = min 14 (b.ox + j)
  temp : a.temp = min 19 (b.temp + d)
  oceans : a.oceans = min 9 (b.oceans + z)
  bmax : b.ox ≤ 14 ∧ b.temp ≤ 19 ∧ b.oceans ≤ 9
  heat : b.heat ≤ a.heat + 8 * i
  money : b.money + b.hand + L.landMoney a.board.1 + L.oceanMoney a.board.2 ≤
    a.money + L.landMoney b.board.1 + L.oceanMoney b.board.2
  plants : b.plants + L.landPlants a.board.1 + L.oceanPlants a.board.2 ≤
    a.plants + g * j + L.landPlants b.board.1 + L.oceanPlants b.board.2
  heatProd : b.heatProd + warm a.temp ≤ a.heatProd + warm b.temp
  tr : b.tr + (a.temp + a.ox + a.oceans) ≤ a.tr + (b.temp + b.ox + b.oceans)
  energy : b.energy ≤ a.energy
  energyProd : b.energyProd ≤ a.energyProd
  income : b.income ≤ a.income
  plantProd : b.plantProd ≤ a.plantProd

variable {L : Limits} {g i j d z : Nat} {u v : State L.map}

theorem oceanL (s : State L.map) : placeOcean L.map.some s = if s.oceans < 9 then
    { s with
      money := s.money + (L.oceanMoney (s.board.2 + 1) - L.oceanMoney s.board.2)
      plants := s.plants + (L.oceanPlants (s.board.2 + 1) - L.oceanPlants s.board.2)
      board := (s.board.1, s.board.2 + 1)
      oceans := s.oceans + 1
      tr := s.tr + 1
      raised := true } else s := rfl

theorem warm_succ (t : Nat) : warm (t + 1) = warm t + (if t = 2 ∨ t = 4 then 1 else 0) := by
  unfold warm; repeat' split
  all_goals omega

theorem Lead.oceanBoth (m : L.mono) (h : Lead g L i j d z u v) :
    Lead g L i j d z (placeOcean L.map.some u) (placeOcean L.map.some v) := by
  obtain ⟨h1, h2, h3, h4, h5, h6, h7, h8, h9, h10, h11, h12, h13, h14, h15, h16⟩ := h
  have m1 := m.om u.board.2; have m2 := m.om v.board.2
  have m3 := m.op u.board.2; have m4 := m.op v.board.2
  by_cases p : u.oceans < 9 <;> by_cases q : v.oceans < 9 <;>
    simp only [oceanL, p, q, ite_true, ite_false] <;>
    constructor <;> (try simp only) <;> first | assumption | omega

theorem Lead.oceanFirst (m : L.mono) (h : Lead g L i j d (z + 1) u v) :
    Lead g L i j d z (placeOcean L.map.some u) v := by
  obtain ⟨h1, h2, h3, h4, h5, h6, h7, h8, h9, h10, h11, h12, h13, h14, h15, h16⟩ := h
  have m1 := m.om u.board.2; have m3 := m.op u.board.2
  by_cases p : u.oceans < 9 <;>
    simp only [oceanL, p, ite_true, ite_false] <;>
    constructor <;> (try simp only) <;> first | assumption | omega

theorem Lead.oceanSecond (m : L.mono) (h : Lead g L i j d z u v) :
    Lead g L i j d (z + 1) u (placeOcean L.map.some v) := by
  obtain ⟨h1, h2, h3, h4, h5, h6, h7, h8, h9, h10, h11, h12, h13, h14, h15, h16⟩ := h
  have m1 := m.om v.board.2; have m3 := m.op v.board.2
  by_cases p : v.oceans < 9 <;>
    simp only [oceanL, p, ite_true, ite_false] <;>
    constructor <;> (try simp only) <;> first | assumption | omega

/-- The ocean at 0 C that only the leader has had. -/
def iced (b a : Nat) : Nat := if 15 ≤ a ∧ b < 15 then 1 else 0
/-- The temperature step at 8% oxygen that only the leader has had. -/
def aired (b a : Nat) : Nat := if 8 ≤ a ∧ b < 8 then 1 else 0

def step1 (s : State M) : State M :=
  gainTr { s with
    temp := s.temp + 1
    heatProd := s.heatProd + (if s.temp = 2 ∨ s.temp = 4 then 1 else 0) }

theorem raiseTemp_eq (x : M.σ) (s : State M) : raiseTemp x s =
    if s.temp < 19 then (if s.temp = 14 then placeOcean x (step1 s) else step1 s) else s := rfl

theorem Lead.warmBoth (h : Lead g L i j d z u v) (p : u.temp < 19) (q : v.temp < 19) :
    Lead g L i j d z (step1 u) (step1 v) := by
  obtain ⟨h1, h2, h3, h4, h5, h6, h7, h8, h9, h10, h11, h12, h13, h14, h15, h16⟩ := h
  simp only [step1, gainTr]
  constructor <;> (try simp only) <;> first | assumption | omega | (simp only [warm_succ]; omega)

theorem Lead.warmFirst (h : Lead g L i j (d + 1) z u v) (p : u.temp < 19) :
    Lead g L i j d z (step1 u) v := by
  obtain ⟨h1, h2, h3, h4, h5, h6, h7, h8, h9, h10, h11, h12, h13, h14, h15, h16⟩ := h
  simp only [step1, gainTr]
  constructor <;> (try simp only) <;> first | assumption | omega | (simp only [warm_succ]; omega)

theorem Lead.warmSecond (h : Lead g L i j d z u v) (q : v.temp < 19) :
    Lead g L i j (d + 1) z u (step1 v) := by
  obtain ⟨h1, h2, h3, h4, h5, h6, h7, h8, h9, h10, h11, h12, h13, h14, h15, h16⟩ := h
  simp only [step1, gainTr]
  constructor <;> (try simp only) <;> first | assumption | omega | (simp only [warm_succ]; omega)

/-- A lead whose oceans fit its temperatures. -/
def LeadT (g : Nat) (L : Limits) (i j d : Nat) (b a : State L.map) : Prop :=
  Lead g L i j d (iced b.temp a.temp) b a

theorem Lead.cast {z' : Nat} (h : Lead g L i j d z u v) (e : z = z') : Lead g L i j d z' u v := e ▸ h
theorem Lead.castD {d' : Nat} (h : Lead g L i j d z u v) (e : min 19 (u.temp + d) = min 19 (u.temp + d')) :
    Lead g L i j d' z u v := { h with temp := h.temp.trans e }

theorem temp_placeOcean (x : M.σ) (s : State M) : (placeOcean x s).temp = s.temp := by
  unfold placeOcean; split <;> rfl
theorem temp_step1 (s : State M) : (step1 s).temp = s.temp + 1 := rfl

theorem LeadT.tempFirst (m : L.mono) (h : LeadT g L i j (d + 1) u v) : LeadT g L i j d (raiseTemp L.map.some u) v := by
  have ht := h.temp; have hx := h.bmax
  unfold LeadT at *
  rw [raiseTemp_eq]
  by_cases p : u.temp < 19
  · rw [ite_eq_left p]
    have w := h.warmFirst p
    by_cases r : u.temp = 14
    · rw [ite_eq_left r]
      have w' : Lead g L i j d (0 + 1) (step1 u) v := w.cast (by simp only [iced]; split <;> omega)
      exact (w'.oceanFirst m).cast (by rw [temp_placeOcean, temp_step1]; simp only [iced]; split <;> omega)
    · rw [ite_eq_right r]
      exact w.cast (by rw [temp_step1]; simp only [iced]; split <;> split <;> omega)
  · rw [ite_eq_right p]
    exact h.castD (by omega)

theorem LeadT.tempSecond (m : L.mono) (h : LeadT g L i j d u v) : LeadT g L i j (d + 1) u (raiseTemp L.map.some v) := by
  have ht := h.temp; have hx := h.bmax
  unfold LeadT at *
  rw [raiseTemp_eq]
  by_cases p : v.temp < 19
  · rw [ite_eq_left p]
    have w := h.warmSecond p
    by_cases r : v.temp = 14
    · rw [ite_eq_left r]
      exact (w.oceanSecond m).cast (by rw [temp_placeOcean, temp_step1]; simp only [iced]; split <;> split <;> omega)
    · rw [ite_eq_right r]
      exact w.cast (by rw [temp_step1]; simp only [iced]; split <;> split <;> omega)
  · rw [ite_eq_right p]
    exact h.castD (by omega)

theorem LeadT.tempBoth (m : L.mono) (h : LeadT g L i j d u v) :
    LeadT g L i j d (raiseTemp L.map.some u) (raiseTemp L.map.some v) := (h.tempSecond m).tempFirst m

theorem LeadT.castD {d' : Nat} (h : LeadT g L i j d u v) (e : min 19 (u.temp + d) = min 19 (u.temp + d')) :
    LeadT g L i j d' u v := Lead.castD h e

theorem le_of_step (f : Nat → Nat) (h : ∀ k, f k ≤ f (k + 1)) (k m : Nat) : f k ≤ f (k + m) := by
  induction m with
  | zero => exact Nat.le_refl _
  | succ m ih => exact Nat.le_trans ih (h _)

/-- A greenery without the temperature step it may bring. -/
def leaf (s : State L.map) : State L.map :=
  { s with
    money := s.money + (L.landMoney (s.board.1 + 1) - L.landMoney s.board.1)
    plants := s.plants + (L.landPlants (s.board.1 + 1) - L.landPlants s.board.1)
    board := (s.board.1 + 1, s.board.2)
    ox := min 14 (s.ox + 1)
    tr := s.tr + (min 14 (s.ox + 1) - s.ox)
    raised := if s.ox < 14 then true else s.raised }

def green (s : State L.map) : State L.map :=
  if s.ox = 7 then raiseTemp L.map.some (leaf s) else leaf s

theorem green_eq (s : State L.map) (h : s.ox ≤ 14) :
    raiseOx L.map.some (placeTile .greenery L.map.some s) = green s := by
  have e0 : (placeTile .greenery L.map.some s).ox = s.ox := rfl
  have low (p : s.ox < 14) :
      gainTr { placeTile .greenery L.map.some s with ox := s.ox + 1 } = leaf s := by
    have q : min 14 (s.ox + 1) = s.ox + 1 := by omega
    simp only [leaf, q, p, ite_true, Nat.add_sub_cancel_left]; rfl
  unfold raiseOx green
  rw [e0]
  by_cases p : s.ox < 14
  · rw [ite_eq_left p]
    simp only [low p]
  · have q : s.ox = 14 := by omega
    have r : ¬ s.ox = 7 := by omega
    rw [ite_eq_right p, ite_eq_right r]
    simp only [leaf, q]; cases s; simp_all; rfl

theorem Lead.leafBoth (m : L.mono) (h : Lead g L i j d z u v) : Lead g L i j d z (leaf u) (leaf v) := by
  obtain ⟨h1, h2, h3, h4, h5, h6, h7, h8, h9, h10, h11, h12, h13, h14, h15, h16⟩ := h
  have m1 := m.lm u.board.1; have m2 := m.lm v.board.1
  have m3 := m.lp u.board.1; have m4 := m.lp v.board.1
  constructor <;> (try simp only [leaf]) <;> first | assumption | omega

theorem Lead.leafFirst (m : L.mono) (h : Lead g L i (j + 1) d z u v) (p : g ≤ u.plants) :
    Lead g L i j d z (leaf { u with plants := u.plants - g }) v := by
  obtain ⟨h1, h2, h3, h4, h5, h6, h7, h8, h9, h10, h11, h12, h13, h14, h15, h16⟩ := h
  have m1 := m.lm u.board.1; have m3 := m.lp u.board.1
  rw [Nat.mul_succ] at h10
  constructor <;> (try simp only [leaf]) <;> first | assumption | omega

theorem Lead.leafSecond (m : L.mono) (h : Lead g L i j d z u v) (p : g ≤ v.plants) :
    Lead g L i (j + 1) d z u (leaf { v with plants := v.plants - g }) := by
  obtain ⟨h1, h2, h3, h4, h5, h6, h7, h8, h9, h10, h11, h12, h13, h14, h15, h16⟩ := h
  have m1 := m.lm v.board.1; have m3 := m.lp v.board.1
  constructor <;> (try simp only [leaf]) <;> first | assumption | (try rw [Nat.mul_succ]); omega

/-- The full relation: the temperature lead is the heat lead and the step at 8% oxygen. -/
def Ahead (g : Nat) (L : Limits) (i j : Nat) (b a : State L.map) : Prop :=
  LeadT g L i j (i + aired b.ox a.ox) b a

theorem ox_placeOcean (x : M.σ) (s : State M) : (placeOcean x s).ox = s.ox := by
  unfold placeOcean; split <;> rfl
theorem ox_raiseTemp (x : M.σ) (s : State M) : (raiseTemp x s).ox = s.ox := by
  rw [raiseTemp_eq]
  by_cases o : s.temp < 19
  · by_cases p : s.temp = 14
    · rw [ite_eq_left o, ite_eq_left p, ox_placeOcean]; rfl
    · rw [ite_eq_left o, ite_eq_right p]; rfl
  · rw [ite_eq_right o]
theorem ox_heat (x : M.σ) (s : State M) : (act c (.heat x) s).ox = s.ox := ox_raiseTemp _ _
theorem ox_green (s : State L.map) : (green s).ox = min 14 (s.ox + 1) := by
  unfold green
  by_cases p : s.ox = 7
  · rw [ite_eq_left p, ox_raiseTemp]; rfl
  · rw [ite_eq_right p]; rfl

theorem LeadT.cast {d' : Nat} (h : LeadT g L i j d u v) (e : d = d') : LeadT g L i j d' u v := e ▸ h

theorem Ahead.greenBoth (m : L.mono) (h : Ahead g L i j u v) : Ahead g L i j (green u) (green v) := by
  have hx := h.ox; have hb := h.bmax
  have w : LeadT g L i j (i + aired u.ox v.ox) (leaf u) (leaf v) := Lead.leafBoth m h
  unfold Ahead
  rw [ox_green, ox_green]
  unfold green
  by_cases p : u.ox = 7 <;> by_cases q : v.ox = 7
  · rw [ite_eq_left p, ite_eq_left q]
    exact (w.tempBoth m).cast (by simp only [aired]; split <;> split <;> omega)
  · rw [ite_eq_left p, ite_eq_right q]
    exact LeadT.tempFirst m (w.cast (by simp only [aired]; split <;> split <;> omega))
  · rw [ite_eq_right p, ite_eq_left q]
    exact (w.tempSecond m).cast (by simp only [aired]; split <;> split <;> omega)
  · rw [ite_eq_right p, ite_eq_right q]
    exact w.cast (by simp only [aired]; split <;> split <;> omega)

theorem Ahead.greenFirst (m : L.mono) (h : Ahead g L i (j + 1) u v) (p : g ≤ u.plants) :
    Ahead g L i j (green { u with plants := u.plants - g }) v := by
  have hx := h.ox; have hb := h.bmax
  have w : LeadT g L i j (i + aired u.ox v.ox) (leaf { u with plants := u.plants - g }) v := Lead.leafFirst m h p
  unfold Ahead
  rw [ox_green]
  unfold green
  by_cases p : u.ox = 7
  · rw [ite_eq_left (show ({ u with plants := u.plants - g } : State L.map).ox = 7 from p)]
    exact LeadT.tempFirst m (w.cast (by simp only [aired]; split <;> split <;> omega))
  · rw [ite_eq_right (show ¬ ({ u with plants := u.plants - g } : State L.map).ox = 7 from p)]
    exact w.cast (by simp only [aired]; split <;> split <;> omega)

theorem Ahead.greenSecond (m : L.mono) (h : Ahead g L i j u v) (p : g ≤ v.plants) :
    Ahead g L i (j + 1) u (green { v with plants := v.plants - g }) := by
  have hx := h.ox; have hb := h.bmax
  have w : LeadT g L i (j + 1) (i + aired u.ox v.ox) u (leaf { v with plants := v.plants - g }) := Lead.leafSecond m h p
  unfold Ahead
  rw [ox_green]
  unfold green
  by_cases p : v.ox = 7
  · rw [ite_eq_left (show ({ v with plants := v.plants - g } : State L.map).ox = 7 from p)]
    exact (w.tempSecond m).cast (by simp only [aired]; split <;> split <;> omega)
  · rw [ite_eq_right (show ¬ ({ v with plants := v.plants - g } : State L.map).ox = 7 from p)]
    exact w.cast (by simp only [aired]; split <;> split <;> omega)

theorem warm_mono (t d : Nat) : warm t ≤ warm (min 19 (t + d)) ∨ 19 < t := by
  by_cases h : 19 < t
  · exact .inr h
  · left; unfold warm; repeat' split
    all_goals omega

theorem Ahead.produce (m : L.mono) (h : Ahead g L i j u v) : Ahead g L i j (produce u) (produce v) := by
  obtain ⟨h1, h2, h3, h4, h5, h6, h7, h8, h9, h10, h11, h12, h13, h14, h15, h16⟩ := h
  have w := warm_mono u.temp (i + aired u.ox v.ox)
  rw [← h5] at w
  constructor <;> simp only [Mars.produce] <;> first | assumption | omega

/-- With as many tiles or more, the leader is no poorer. -/
theorem Lead.richer (m : L.mono) (h : Lead g L i j d z u v) :
    u.money + u.hand ≤ v.money ∧ u.plants ≤ v.plants + g * j := by
  obtain ⟨h1, h2, h3, h4, h5, h6, h7, h8, h9, h10, h11, h12, h13, h14, h15, h16⟩ := h
  have e : v.board.2 = u.board.2 + (v.board.2 - u.board.2) := by omega
  have a1 := le_of_step _ m.lm u.board.1 j
  have a2 := le_of_step _ m.lp u.board.1 j
  have a3 := le_of_step _ m.om u.board.2 (v.board.2 - u.board.2)
  have a4 := le_of_step _ m.op u.board.2 (v.board.2 - u.board.2)
  rw [← e] at a3 a4
  rw [← h3] at a1 a2
  omega

/-- Paying the same in money keeps the lead. -/
theorem Ahead.pay (h : Ahead g L i j u v) {cost back : Nat} (p : cost ≤ u.money) (q : cost ≤ v.money) :
    Ahead g L i j (pay cost back 0 u) (pay cost back 0 v) := by
  obtain ⟨h1, h2, h3, h4, h5, h6, h7, h8, h9, h10, h11, h12, h13, h14, h15, h16⟩ := h
  constructor <;> (try simp only [Mars.pay]) <;> first | assumption | omega
theorem Ahead.payFirst (h : Ahead g L i j u v) {cost : Nat} (p : cost ≤ u.money) :
    Ahead g L i j (Mars.pay cost 0 0 u) v := by
  obtain ⟨h1, h2, h3, h4, h5, h6, h7, h8, h9, h10, h11, h12, h13, h14, h15, h16⟩ := h
  constructor <;> (try simp only [Mars.pay]) <;> first | assumption | omega

theorem Ahead.of (h : LeadT g L i j d u v) (e : d = i + aired u.ox v.ox) : Ahead g L i j u v := h.cast e

theorem Ahead.tempBoth (m : L.mono) (h : Ahead g L i j u v) :
    Ahead g L i j (raiseTemp L.map.some u) (raiseTemp L.map.some v) :=
  .of (LeadT.tempBoth m h) (by rw [ox_raiseTemp, ox_raiseTemp])
theorem Ahead.tempSkip (m : L.mono) (h : Ahead g L i j u v) (p : v.temp = 19) :
    Ahead g L i j (raiseTemp L.map.some u) v :=
  .of (LeadT.tempFirst m (LeadT.castD (d' := i + aired u.ox v.ox + 1) h (by have := h.temp; omega))) (by rw [ox_raiseTemp])

theorem temp_oceanEq (s : State L.map) : (placeOcean L.map.some s).temp = s.temp := temp_placeOcean _ _

theorem Ahead.oceanBoth (m : L.mono) (h : Ahead g L i j u v) :
    Ahead g L i j (placeOcean L.map.some u) (placeOcean L.map.some v) := by
  unfold Ahead LeadT
  rw [ox_placeOcean, ox_placeOcean, temp_placeOcean, temp_placeOcean]
  exact Lead.oceanBoth m h
theorem Ahead.oceanSkip (m : L.mono) (h : Ahead g L i j u v) (p : v.oceans = 9) :
    Ahead g L i j (placeOcean L.map.some u) v := by
  unfold Ahead LeadT
  rw [ox_placeOcean, temp_placeOcean]
  have h0 : Lead g L i j (i + aired u.ox v.ox) (iced u.temp v.temp) u v := h
  have e := h0.oceans
  exact Lead.oceanFirst m { h0 with oceans := by omega }

theorem any_space (x : L.map.σ) : x = L.map.some := rfl

/-- **Whoever converted early still wins.** -/
theorem ahead_wins (m : L.mono) (hh : c.heatMoney = false) (ht : c.trAction = false) {n : Nat} {u : State L.map}
    (hw : CanWin c n u) : ∀ i j v, Ahead c.greeneryPlants L i j u v → CanWin c n v := by
  induction hw with
  | done h =>
    intro i j v hb
    obtain ⟨h1, h2, h3⟩ := h
    have a1 := hb.temp; have a2 := hb.ox; have a3 := hb.oceans
    exact .done ⟨by omega, by omega, by omega⟩
  | pass _ ih => intro i j v hb; exact .pass (ih i j _ (hb.produce m))
  | @move n u mv hc _ ih =>
    intro i j v hb
    have rich := Lead.richer m hb
    have b1 := hb.bmax
    have oxv : v.ox ≤ 14 := by have := hb.ox; omega
    have tv : v.temp ≤ 19 := by have := hb.temp; omega
    have ov : v.oceans ≤ 9 := by have := hb.oceans; omega
    have can0 {cost : Nat} (q : cost ≤ v.money) : canPay c cost 0 v := ⟨by omega, by omega, by omega, fun _ => rfl⟩
    cases mv with
    | power h =>
      obtain ⟨p1, p2, p3, p4⟩ := hc
      have h0 := p4 hh; subst h0
      have q : c.powerCost ≤ v.money := by omega
      have w := hb.pay (back := 0) (by omega : c.powerCost ≤ u.money) q
      exact .move (.power 0) (can0 q) (ih i j _ { w with energyProd := Nat.succ_le_succ w.energyProd })
    | asteroid h x =>
      obtain ⟨⟨p1, p2, p3, p4⟩, p5, p6⟩ := hc
      have h0 := p4 hh; subst h0
      by_cases r : v.temp < 19
      · have q : 14 ≤ v.money := by omega
        have w := hb.pay (back := 0) (by omega : 14 ≤ u.money) q
        exact .move (.asteroid 0 L.map.some) ⟨can0 q, r, fun _ _ => trivial⟩ (ih i j _ (w.tempBoth m))
      · exact ih i j _ ((hb.payFirst (by omega)).tempSkip m (by omega))
    | aquifer h x =>
      obtain ⟨⟨p1, p2, p3, p4⟩, p5, p6⟩ := hc
      have h0 := p4 hh; subst h0
      by_cases r : v.oceans < 9
      · have q : 18 ≤ v.money := by omega
        have w := hb.pay (back := 0) (by omega : 18 ≤ u.money) q
        exact .move (.aquifer 0 L.map.some) ⟨can0 q, r, fun _ => trivial⟩ (ih i j _ (w.oceanBoth m))
      · exact ih i j _ ((hb.payFirst (by omega)).oceanSkip m (by omega))
    | greenery h y x =>
      obtain ⟨⟨p1, p2, p3, p4⟩, p5, p6⟩ := hc
      have h0 := p4 hh; subst h0
      have q : 23 ≤ v.money := by omega
      have w := (hb.pay (back := c.refund) (by omega : 23 ≤ u.money) q).greenBoth m
      rw [← green_eq _ (show (pay 23 c.refund 0 u).ox ≤ 14 from b1.1),
        ← green_eq _ (show (pay 23 c.refund 0 v).ox ≤ 14 from oxv)] at w
      exact .move (.greenery 0 L.map.some L.map.some) ⟨can0 q, trivial, fun _ _ _ => trivial⟩ (ih i j _ w)
    | city h y =>
      obtain ⟨⟨p1, p2, p3, p4⟩, p5⟩ := hc
      have h0 := p4 hh; subst h0
      have q : 25 ≤ v.money := by omega
      refine .move (.city 0 L.map.some) ⟨can0 q, trivial⟩ (ih i j _ ?_)
      obtain ⟨h1, h2, h3, h4, h5, h6, h7, h8, h9, h10, h11, h12, h13, h14, h15, h16⟩ := hb
      have m1 := m.lm u.board.1; have m2 := m.lm v.board.1
      have m3 := m.lp u.board.1; have m4 := m.lp v.board.1
      constructor <;> simp only [act, placeTile, pay, Limits.map] <;> first | assumption | omega
    | plants y x =>
      obtain ⟨p1, p2, p3⟩ := hc
      cases j with
      | succ j =>
        have w := hb.greenFirst m p1
        have e : act c (.plants y x) u = green { u with plants := u.plants - c.greeneryPlants } := green_eq _ b1.1
        exact ih i j _ (e ▸ w)
      | zero =>
        have q : c.greeneryPlants ≤ v.plants := by simp only [Nat.mul_zero] at rich; omega
        have w := (hb.greenSecond m q).greenFirst m p1
        have e : act c (.plants y x) u = green { u with plants := u.plants - c.greeneryPlants } := green_eq _ b1.1
        have e' : act c (.plants L.map.some L.map.some) v = green { v with plants := v.plants - c.greeneryPlants } :=
          green_eq _ oxv
        refine .move (.plants L.map.some L.map.some) ⟨q, trivial, fun _ _ _ => trivial⟩ (ih i 0 _ ?_)
        rw [e, e']; exact w
    | heat x =>
      obtain ⟨p1, p2, p3⟩ := hc
      have hheat := hb.heat
      cases i with
      | succ i =>
        have w0 : LeadT c.greeneryPlants L i j ((i + aired u.ox v.ox) + 1) { u with heat := u.heat - 8 } v :=
          LeadT.cast (d := i + 1 + aired u.ox v.ox)
            { (show Lead c.greeneryPlants L (i + 1) j _ _ u v from hb) with heat := by simp only; omega } (by omega)
        exact ih i j _ (.of (w0.tempFirst m) (by rw [ox_heat]))
      | zero =>
        by_cases r : v.temp < 19
        · have w0 : Ahead c.greeneryPlants L 0 j { u with heat := u.heat - 8 } { v with heat := v.heat - 8 } :=
            { (show Lead c.greeneryPlants L 0 j _ _ u v from hb) with heat := by simp only; omega }
          exact .move (.heat L.map.some) ⟨by omega, r, fun _ _ => trivial⟩ (ih 0 j _ (w0.tempBoth m))
        · have w0 : Ahead c.greeneryPlants L 0 j { u with heat := u.heat - 8 } v :=
            { (show Lead c.greeneryPlants L 0 j _ _ u v from hb) with heat := by simp only; omega }
          exact ih 0 j _ (w0.tempSkip m (by omega))
    | tr h => simp [can, ht] at hc
    | sell =>
      have p : 0 < u.hand := hc
      refine ih i j _ { (show Lead c.greeneryPlants L i j _ _ u v from hb) with money := ?_ }
      have := hb.money
      simp only [act]; omega

/-- Tile counts agree with the parameters, which are within their limits, and cards are sold. -/
def tidy (s : State L.map) : Prop :=
  s.board.2 = s.oceans ∧ (s.ox ≤ 14 ∧ s.temp ≤ 19 ∧ s.oceans ≤ 9) ∧ s.hand = 0

theorem Ahead.refl (s : State L.map) (h : tidy s) : Ahead g L 0 0 s s := by
  obtain ⟨h1, h2, h3⟩ := h
  have e1 : aired s.ox s.ox = 0 := by simp only [aired]; split <;> omega
  have e2 : iced s.temp s.temp = 0 := by simp only [iced]; split <;> omega
  unfold Ahead LeadT
  rw [e1, e2]
  constructor <;> first | assumption | omega

/-- **Converting 8 heat at once loses nothing** (on the DP's board). -/
theorem heat_at_once (m : L.mono) (hh : c.heatMoney = false) (ht : c.trAction = false) {n : Nat} {s : State L.map}
    (h : tidy s) (h8 : 8 ≤ s.heat) (hw : CanWin c n s) : CanWin c n (act c (.heat L.map.some) s) := by
  refine ahead_wins m hh ht hw 1 0 _ ?_
  have r : Lead c.greeneryPlants L 0 0 _ _ s s := Ahead.refl s h
  have w : LeadT c.greeneryPlants L 1 0 (0 + aired s.ox s.ox) s { s with heat := s.heat - 8 } :=
    { r with heat := by simp only; omega }
  exact .of (w.tempSecond m) (by rw [ox_heat]; omega)

/-- **Converting plants at once loses nothing** (on the DP's board). -/
theorem plants_at_once (m : L.mono) (hh : c.heatMoney = false) (ht : c.trAction = false) {n : Nat} {s : State L.map}
    (h : tidy s) (hp : c.greeneryPlants ≤ s.plants) (hw : CanWin c n s) :
    CanWin c n (act c (.plants L.map.some L.map.some) s) := by
  refine ahead_wins m hh ht hw 0 1 _ ?_
  have w := (Ahead.refl (g := c.greeneryPlants) s h).greenSecond m hp
  have e : act c (.plants L.map.some L.map.some) s = green { s with plants := s.plants - c.greeneryPlants } :=
    green_eq _ h.2.1.1
  rw [e]; exact w

end Mars

#print axioms Mars.local_check
#print axioms Mars.better_wins
#print axioms Mars.dominance
#print axioms Mars.sell_at_once
#print axioms Mars.relaxation
#print axioms Mars.power_last
#print axioms Mars.heat_at_once
#print axioms Mars.plants_at_once
