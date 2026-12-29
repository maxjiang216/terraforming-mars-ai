// Part of duel_play.cpp: advice during a real game against somebody else.
//
// The page sends the whole game as events separated by ';', so undo is dropping the last ones. We are
// player 0, the others follow in turn order. Their hands are unknown: each holds as many unseen cards as stand-ins, which
// the net cannot tell from the real ones (it sees their number only); a card that turns up elsewhere is swapped out.
//
//   game CORPORATE STARTER [DRAFT [PLAYERS]]   STARTER 0: we start, 1: the player after us, ... No draft with more than two
//   mine CORP CORP CARD x10           what we were dealt
//   begin CORP CARD..                 what we take
//   foe CORP N [PLAYER]               another player's corporation and the number of cards kept; without PLAYER the next one after us
//   offer CARD..  /  take CARD..      our research; take also answers a look at cards
//   pack CARD.., pick CARD, foetook CARD   research with draft, instead of offer: our four cards and a pick, the three passed
//                                     to us and a pick; then the packs come back, so what the other player took says it all
//                                     N 99: not known yet, as after foelater
//   foelater                          the others have bought, how many is not known yet: they hold as many cards as there can be, unpaid
//   hands N..                         the size of each other hand now, in turn order after us: gives what they bought, and they pay
//   holds PLAYER N                    the same for one of them
//   heatpaid PLAYER N                 Helion paid N of its last costs with heat instead of M€
//   synced                            what could not be seen of the last turn was asked (`unsure` in the answer)
//   placed                            who placed which ocean was checked (`oceans` in the answer)
//   foebuy N                          the research of the next player who has not bought yet
//   move KIND ID OPTION A B [TARGET [SAVE]]  an action or tile of the player to move; TARGET: the player it hits, with more than two
//                                     (255: nobody); SAVE: metal kept, see Move::save
//   reveal CARD..                     cards we drew, then looked at
//   later  /  drew CARD..            instead of reveal, for cards drawn with our last action: seen, and entered, at our next turn
//                                     or research; until then our hand holds stand-ins too
//   foekeep 99: whether they bought it is not known yet, as after foelater
//   foesell N, foekeep N, foesearch CARD, foediscard N
//   searched HIT                      Search For Life of either player when the card is not shown: 1 if it gained a science resource
// Corrections, without any other effect: set PLAYER FIELD VALUE, tile SPACE KIND OWNER, hold CARD, drop CARD,
//   table PLAYER CARD, untable CARD, count CARD N, goal K OWNER, award K OWNER, act CARD USED, turn PLAYER LEFT
struct Advisor {
    struct Bad { std::string why; };
    Chooser chooser;
    Duel d;
    std::string setup;           // stage before the first turn: "", "mine", "corporation", "foe", "done"
    std::array<int, 2> corps{};
    Bits dealt, offered;
    bool draft = false;
    int round = 0;               // picks made in this draft
    Bits pack, kept;             // the cards to pick from, and those picked
    std::array<Bits, 2> passed;  // what we handed on: in rounds 0 and 1

    std::array<int, kSeats> owed{};  // cards in other hands that may not have been bought, and are not paid for
    // Moves of the others of which something was not seen: metal or heat used to pay, the card robbed, the amount changed, the way a card was used. Asked when
    // we look at the numbers again: at our turn, or before our research; what was played and produced since is in the
    // numbers expected then.
    struct Unsure { int at, player; Move move; int steel = 0, titanium = 0, heat = 0; std::vector<Move> from = {}; int may = 0; };  // may: takes steel (1), titanium (2), if there is any
    std::vector<Unsure> unsure;
    // Nothing of that player's turn can have gone differently any more, such as heat that was all used later.
    bool settled(int q) const {
        int heat = 0;
        for (const Unsure& u : unsure) if (u.player == q) { if (u.steel || u.titanium || u.from.size() > 1) return false; heat += u.heat; }
        return !heat || !d.p[q].stock[HE];
    }
    // Oceans the others placed since our last move. If several did, only the map is seen, not who placed which: their
    // M€ (2 for each ocean beside it) or the resources of the space tell.
    struct Ocean { int at, player, space; };
    std::vector<Ocean> oceans;
    // What may have happened, and the numbers on the phone it leads to: the one entered first.
    using Edits = std::vector<std::pair<int, std::string>>;  // events to be put in place of others
    struct Way { Edits edits; std::vector<int> have; };
    static constexpr int kCount = 13;  // numbers of a player: stock, production, TR, then resources on the cards
    int warm = 0;        // players whose heat was asked since their research, as bits
    // Helion may have paid for its research with heat: asked with its hand.
    bool warm_buyer(int q) const { return owed[q] && !(warm >> q & 1) && d.p[q].corp == static_cast<int>(Corp::Helion) && d.p[q].stock[HE] > 0; }
    // The others are asked about all at once: at our turn, or before our research, which depends on their numbers.
    bool our_look() const { return !d.over && (d.to_buy ? (d.to_buy & 1) && !offered.any() && !pack.any() && !kept.any() : d.turn == 0 && phase(d) == Phase::Act); }
    // As many of the open moves as can be tried in all combinations; the rest follows in a second form.
    static constexpr size_t kWays = 200;
    size_t batch() const {
        size_t n = 0;
        for (size_t ways = 1; n < unsure.size() && (ways *= std::max<size_t>(1, unsure[n].from.size())) <= kWays;) ++n;
        return std::max<size_t>(n, !unsure.empty());
    }
    int at = 0;          // number of the event being read
    void note_unsure(const Move& m, const std::vector<Move>& list) {
        Unsure u{at, d.turn, m};
        const duel::Payment p = payment(d, m);
        for (const Move& x : list) {
            Move same = x;
            same.save = 0;
            if (m.save || !x.save || !(same == m)) continue;
            if (x.save & 15) u.steel = p.steel;
            if (x.save >> 4) u.titanium = p.titanium;
        }
        const Side& s = d.p[d.turn];
        if (s.corp == static_cast<int>(Corp::Helion)) u.heat = std::min<int>(p.money, s.stock[HE] - p.heat);
        const std::string card = m.kind == Kind::Use || m.kind == Kind::Play ? cards()[m.id].name : "";
        if (m.kind == Kind::Play)
            for (const Move& x : list) if (x.kind == m.kind && x.id == m.id && !x.save) u.from.push_back(x);
        if (card == "Power Infrastructure")
            for (int kept = 0; kept < s.stock[EN]; ++kept) u.from.push_back({Kind::Use, m.id, static_cast<uint8_t>(kept)});
        else if (m.kind == Kind::Use)
            for (const Move& x : list) if (x.kind == Kind::Use && x.id == m.id && !x.save) u.from.push_back(x);
        if (u.from.size() < 2) u.from.clear();
        if (m.kind == Kind::Play) u.may = (cards()[m.id].tags[Building] ? 1 : 0) | (cards()[m.id].tags[Space_] ? 2 : 0);
        if (m.kind == Kind::Use && m.option < cards()[m.id].actions.size()) u.may = (cards()[m.id].actions[m.option].steel_ok ? 1 : 0) | (cards()[m.id].actions[m.option].titanium_ok ? 2 : 0);
        // A later payment would use up what an earlier one is found to have kept.
        const bool before = std::any_of(unsure.begin(), unsure.end(), [&](const Unsure& x) { return x.player == u.player; });
        if (u.steel || u.titanium || u.heat || u.from.size() > 1 || (u.may && before)) unsure.push_back(u);
    }
    Bits late;                           // stand-ins in our hand
    std::array<uint8_t, kSeats> paid{};  // their M€ were seen since, so what they owe is taken off already
    bool owing() const { return std::any_of(owed.begin(), owed.end(), [](int n) { return n > 0; }); }
    void hand_size(int q, int n) {
        Side& s = d.p[q];
        while (s.hand.count() > n) { int out = 0; s.hand.each([&](int i) { out = i; }), s.hand.reset(out); }
        s.hand = s.hand | strangers(n - s.hand.count());
    }
    void holds(int q, int now) {
        need(now >= 0 && now <= 60, "that number is not possible");
        const int bought = std::min({std::clamp(owed[q] - (d.p[q].hand.count() - now), 0, owed[q]), paid[q] ? 60 : most_bought(d, q)});
        owed[q] = 0;
        const auto stock = d.p[q].stock;
        if (paid[q]) d.p[q].stock[MC] = 100;
        const Bits some = strangers(bought);
        buy(d, q, some, some), hand_size(q, now);  // some may have been played already
        if (paid[q]) d.p[q].stock = stock;
        paid[q] = 0;
    }
    int pile = 0, dealt_for = 1;  // cards left to draw; the generation whose research has been dealt

    // Cards leave the draw pile. If it has too few, the discard pile is shuffled into it: all that is neither there nor in a hand or in play.
    void drawn(int n) {
        if (pile < n) pile += deck().count() - pile - (table(d) | hidden(d) | d.offer).count(), d.gone = {};
        pile = std::max(0, pile - n);
    }
    static Bits table(const Duel& d) { Bits b = d.p[0].hand; for (const Side& s : d.sides()) b = b | s.played | s.events; return b; }
    static Bits seen(const Duel& d) { return table(d) | d.gone[0] | d.offer; }
    static Bits hidden(const Duel& d) { Bits b; for (int q = 1; q < d.n(); ++q) b = b | d.p[q].hand; return b; }
    // The other player whose corporation or purchase comes next; 0: none.
    int next_foe() const {
        for (int q = 1; q < d.n(); ++q) if (setup == "foe" ? d.p[q].corp == kNoCorp : d.to_buy >> q & 1) return q;
        return 0;
    }
    bool foe_moves() const { return d.turn != 0; }
    void check_player(int q) const { need(q >= 0 && q < d.n(), "nobody by that number"); }
    // A stand-in for `c` in the hand of the other player who holds it as one.
    void swap_out(int c) {
        if (late[c]) {
            const Bits other = strangers(1);
            late.reset(c), d.p[0].hand.reset(c), late = late | other, d.p[0].hand = d.p[0].hand | other;
        }
        for (int q = 1; q < d.n(); ++q)
            if (d.p[q].hand[c]) {
                const Bits other = strangers(1);
                d.p[q].hand.reset(c), d.p[q].hand = d.p[q].hand | other;
            }
    }
    Bits deck() const { return d.corporate ? all_cards() : base_cards(); }
    // Unseen cards that may stand for cards of the other player. The deck was shuffled again if there are too few.
    Bits strangers(int n) {
        for (int again = 0; again < 2; ++again) {
            Bits left = deck().minus(seen(d) | hidden(d) | offered | pack | kept), out;
            if (left.count() >= n) {
                left.each([&](int c) { if (out.count() < n) out.set(c); });
                return out;
            }
            d.gone = {};
        }
        throw Bad{"more cards in the game than there are"};
    }
    // A card turned up: it cannot be a stand-in, nor in the discard pile.
    void found(int c) {
        if (!deck()[c]) throw Bad{std::string(cards()[c].name) + " is not in this deck"};
        if ((table(d) | d.offer).minus(late)[c]) throw Bad{std::string(cards()[c].name) + " is already in the game"};
        if (d.gone[0][c]) d.gone = {};
        swap_out(c);
    }
    void turn_up(const std::vector<int>& ids) {
        drawn(d.draw + d.look + d.search);
        Table t(1, d.corporate);
        t.deck.assign(ids.rbegin(), ids.rend());
        reveal(d, t);
    }
    // The other players' draws need no input.
    void settle_foe() {
        while (!d.over && !d.to_buy && foe_moves() && phase(d) == Phase::Reveal && !d.look && !d.search) {
            std::vector<int> ids;
            strangers(d.draw).each([&](int c) { ids.push_back(c); });
            turn_up(ids);
        }
    }
    void need(bool fine, const char* why) const { if (!fine) throw Bad{why}; }
    int card(const std::vector<int>& v, size_t k) const {
        need(k < v.size() && v[k] >= 0 && v[k] < kMaxCards, "no such card");
        return v[k];
    }
    Bits set_of(const std::vector<int>& v, size_t from) const {
        Bits b;
        for (size_t k = from; k < v.size(); ++k) b.set(card(v, k));
        need(b.count() == static_cast<int>(v.size() - from), "a card twice");
        return b;
    }

    void event(const std::string& text) {
        std::istringstream in(text);
        std::string word, field;
        in >> word;
        int player = 0;
        if (word == "set") in >> player >> field;
        std::vector<int> v;
        for (int x; in >> x;) v.push_back(x);
        need(in.eof(), "not understood");
        const auto numbers = [&](size_t n) { need(v.size() == n, "wrong number of values"); };
        const int mover = setup == "done" && !d.to_buy && !d.over ? d.turn : 0, had = d.left;
        const bool playing = setup == "done", acting = playing && !d.over && !d.to_buy;
        if (word == "game") {
            need(v.size() >= 2 && v.size() <= 4, "wrong number of values");
            const int players = v.size() == 4 ? v[3] : 2;
            need(players >= 2 && players <= kSeats, "this advisor is not built for that many players");
            draft = v.size() > 2 && v[2], round = 0, pack = kept = {};
            need(!draft || players == 2, "no draft with more than two players");
            d = new_duel(v[0], players), check_player(v[1]);
            d.starter = d.turn = static_cast<uint8_t>(v[1]), setup = "mine", offered = dealt = {}, owed = {}, paid = {};
            pile = deck().count() - 10 * players, dealt_for = 1;
        } else if (word == "mine") {
            need(setup == "mine" && v.size() == 12, "two corporations and ten cards are needed");
            corps = {v[0], v[1]};
            for (int c : corps) need(c >= 0 && c < (d.corporate ? 12 : 10), "no such corporation in this game");
            need(corps[0] != corps[1], "the same corporation twice");
            dealt = set_of(v, 2);
            need(!dealt.minus(deck()).any(), "a card that is not in this deck");
            setup = "corporation";
        } else if (word == "begin") {
            need(setup == "corporation" && !v.empty() && (v[0] == corps[0] || v[0] == corps[1]), "choose a corporation");
            const Bits take = set_of(v, 1);
            need(!take.minus(dealt).any(), "a card that was not dealt");
            take_corporation(d, 0, v[0]);
            need(take.count() <= most_bought(d, 0), "too expensive");
            buy(d, 0, dealt, take), setup = "foe";
        } else if (word == "foe") {
            need(setup == "foe" && (v.size() == 2 || v.size() == 3) && v[0] >= 0 && v[0] < (d.corporate ? 12 : 10), "which corporation, and how many cards?");
            for (const Side& s : d.sides()) need(v[0] != s.corp, "that corporation is taken");
            const int q = v.size() == 3 ? v[2] : next_foe();
            check_player(q), need(d.p[q].corp == kNoCorp, "that player has a corporation");
            take_corporation(d, q, v[0]);
            if (v[1] == 99) {
                d.p[q].hand = strangers(10), owed[q] = 10, d.to_buy &= static_cast<uint8_t>(~(1 << q));
            } else {
                need(v[1] >= 0 && v[1] <= std::min(10, most_bought(d, q)), "too many cards");
                const Bits some = strangers(v[1]);
                buy(d, q, some, some);
            }
            if (!next_foe()) setup = "done";
        } else if (word == "pack") {
            need(draft && playing && d.to_buy & 1 && !offered.any() && !pack.any() && round < 2 && v.size() == size_t(4 - round), "no such pack now");
            const Bits b = set_of(v, 0);
            need(!(b & (kept | passed[0])).any() || !round, "a card that you had before in this draft");
            b.each([&](int c) { found(c); });
            pack = b;
        } else if (word == "pick") {
            numbers(1), need(pack[card(v, 0)], "that card is not in the pack");
            kept.set(v[0]), pack.reset(v[0]);
            if (round < 2) passed[round] = pack;
            ++round, pack = {};
        } else if (word == "foetook") {
            numbers(1), need(draft && playing && d.to_buy & 1 && !pack.any() && (round == 2 || round == 3), "no draft now");
            Bits& back = passed[round - 2];
            need(back[card(v, 0)], "that card was not passed on");
            back.reset(v[0]);
            if (round == 2) pack = back;
            else offered = kept | back, kept = {}, round = 0;
        } else if (word == "offer") {
            need(!draft, "this game has a draft");
            need(playing && d.to_buy & 1 && !offered.any() && !v.empty() && v.size() <= 4, "no research now");
            const Bits b = set_of(v, 0);
            b.each([&](int c) { found(c); });
            offered = b;
        } else if (word == "take") {
            const Bits take = set_of(v, 0);
            if (playing && d.to_buy & 1) {
                need(offered.any() && !take.minus(offered).any() && take.count() <= most_bought(d, 0), "cannot take these cards");
                buy(d, 0, offered, take), offered = {};
            } else {
                need(acting && d.turn == 0 && phase(d) == Phase::Choose && !take.minus(d.offer).any() && take.count() <= most_choices(d), "cannot take these cards");
                choose(d, take);
            }
        } else if (word == "synced") {
            numbers(0);
            // Between turns, in games saved when each turn was asked about: all there was has been answered.
            const auto end = unsure.begin() + static_cast<long>(our_look() ? batch() : unsure.size());
            for (auto u = unsure.begin(); u != end; ++u) if (u->heat) warm |= 1 << u->player;
            unsure.erase(unsure.begin(), end);
        } else if (word == "placed") {
            numbers(0), oceans.clear();
        } else if (word == "heatpaid") {
            numbers(2), check_player(v[0]);
            Side& s = d.p[v[0]];
            need(v[1] <= s.stock[HE] && -v[1] <= s.stock[MC], "not that much heat or M€");  // less than 0: heat kept, M€ paid
            s.stock[HE] = static_cast<int16_t>(s.stock[HE] - v[1]), s.stock[MC] = static_cast<int16_t>(s.stock[MC] + v[1]);
        } else if (word == "foelater") {
            numbers(0), need(playing && d.to_buy && !(d.to_buy & 1), "no research now");
            for (int q = 1; q < d.n(); ++q)
                if (d.to_buy >> q & 1) d.p[q].hand = d.p[q].hand | strangers(4), owed[q] += 4, paid[q] = 0, warm &= ~(1 << q), d.to_buy &= static_cast<uint8_t>(~(1 << q));
        } else if (word == "hands") {
            numbers(d.n() - 1), need(acting && owing(), "the hands are known");
            for (int q = 1; q < d.n(); ++q) holds(q, v[q - 1]);
        } else if (word == "holds") {
            numbers(2), check_player(v[0]), need(playing && owed[v[0]], "that hand is known");
            holds(v[0], v[1]);
        } else if (word == "foebuy") {
            numbers(1), need(playing && d.to_buy && !(d.to_buy & 1), "no research now");
            const int q = next_foe();
            need(v[0] >= 0 && v[0] <= 4 && v[0] <= most_bought(d, q), "that player has not enough M€ for that: correct it first");
            const Bits some = strangers(v[0]);
            buy(d, q, some, some);
        } else if (word == "move") {
            need(v.size() >= 5 && v.size() <= 7, "wrong number of values"), need(acting, "nobody moves now");
            const auto byte = [&](int x) { need(x >= 0 && x < 256, "not understood"); return static_cast<uint8_t>(x); };
            const Move m{static_cast<Kind>(byte(v[0])), byte(v[1]), byte(v[2]), byte(v[3]), byte(v[4]), v.size() > 5 ? byte(v[5]) : kNoCard, v.size() > 6 ? byte(v[6]) : uint8_t{0}};
            if (foe_moves() && m.kind == Kind::Play) show_card(m.id);
            std::vector<Move> list;
            moves(d, list);
            Move plain = m;
            const bool more = m.kind == Kind::Sell && m.option;
            if (more) plain.option = 0;
            plain.save = 0;
            if (m.kind == Kind::Use && m.id < kMaxCards && std::string(cards()[m.id].name) == "Power Infrastructure" && m.option < d.p[d.turn].stock[EN]) plain.option = 0;
            need(std::find(list.begin(), list.end(), plain) != list.end(), "not possible in this position");
            if (m.save) {  // any amount, not only those that moves() lists
                const duel::Payment usual = payment(d, plain), p = payment(d, m);
                need(p.money + p.heat > usual.money + usual.heat, "not enough M€ to pay with so little metal");
            }
            if (!foe_moves()) oceans.clear();
            else if (m.kind == Kind::Place && (d.spots[0] == static_cast<uint8_t>(Spot::Ocean) || d.spots[0] == static_cast<uint8_t>(Spot::LandOcean) || d.spots[0] == static_cast<uint8_t>(Spot::FloodOcean))) oceans.push_back({at, d.turn, m.id});
            if (foe_moves()) note_unsure(m, list);
            duel::play(d, m);
        } else if (word == "reveal") {
            need(acting && d.turn == 0 && phase(d) == Phase::Reveal && v.size() == size_t(d.draw + d.look + d.search), "a different number of cards");
            set_of(v, 0).each([&](int c) { found(c); });
            turn_up(v);
        } else if (word == "later") {
            numbers(0), need(acting && d.turn == 0 && !d.left && phase(d) == Phase::Reveal && !d.look && !d.search, "no cards to enter later");
            const Bits some = strangers(d.draw);
            std::vector<int> ids;
            some.each([&](int c) { ids.push_back(c); });
            turn_up(ids), late = late | some;
        } else if (word == "drew") {
            need(late.any() && v.size() == size_t(late.count()), "a different number of cards");
            const Bits real = set_of(v, 0);
            d.p[0].hand = d.p[0].hand.minus(late), late = {};
            real.each([&](int c) { found(c), d.p[0].hand.set(c); });
        } else if (word == "foesell") {
            numbers(1), need(acting && foe_moves() && phase(d) == Phase::Act && v[0] > 0 && v[0] <= d.p[d.turn].hand.count(), "not that many cards in that hand");
            std::vector<int> ids;
            d.p[d.turn].hand.each([&](int c) { ids.push_back(c); });
            for (int k = 0; k < v[0]; ++k) duel::play(d, {Kind::Sell, static_cast<uint8_t>(ids[k]), static_cast<uint8_t>(k + 1 < v[0])});
        } else if (word == "foekeep") {
            numbers(1), need(acting && foe_moves() && phase(d) == Phase::Reveal && d.look && !d.search, "nothing to keep now");
            std::vector<int> ids;
            strangers(d.draw + d.look).each([&](int c) { ids.push_back(c); });
            turn_up(ids);
            if (v[0] == 99) {  // bought or not (Business Network) is seen in the size of the hand: the card is held, unpaid
                const int q = d.turn, n = std::min<int>(d.keep, d.offer.count());
                choose(d, {});
                d.p[q].hand = d.p[q].hand | strangers(n), owed[q] += n;
                if (owed[q] == n) paid[q] = 0;
            } else {
            need(v[0] >= 0 && v[0] <= most_choices(d), "cannot keep that many");
            Bits take;
            d.offer.each([&](int c) { if (take.count() < v[0]) take.set(c); });
            choose(d, take);
            }
        } else if (word == "foesearch") {
            numbers(1), need(acting && foe_moves() && phase(d) == Phase::Reveal && d.search, "no search now");
            found(card(v, 0)), turn_up(v);
        } else if (word == "searched") {
            numbers(1), need(acting && phase(d) == Phase::Reveal && d.search && !d.draw && !d.look && (v[0] == 0 || v[0] == 1), "no search now");
            const int who = d.turn;
            turn_up({});  // the card stays among the unseen ones
            if (v[0]) d.p[who].played.each([&](int c) { if (std::string(cards()[c].name) == "Search For Life") d.p[who].counter[holder_slot(c)] = 1; });
        } else if (word == "foediscard") {
            numbers(1), need(acting && foe_moves() && phase(d) == Phase::Discard, "nothing to discard now");
            uint8_t c = kNoCard;
            if (v[0]) d.p[d.turn].hand.each([&](int i) { c = static_cast<uint8_t>(i); });
            duel::play(d, {Kind::Discard, c});
        } else {
            need(playing, "the game has not begun");
            correct(word, player, field, v);
        }
        if (setup == "done") {
            settle_foe();
            if (our_look()) std::erase_if(unsure, [&](const Unsure& u) { return settled(u.player); });
            if (d.to_buy && !d.over && d.generation != dealt_for) dealt_for = d.generation, drawn(4 * d.n());
        }
    }
    // The other player shows a card from hand.
    void show_card(int c) {
        Side& s = d.p[d.turn];
        need(c < kMaxCards && s.hand.any(), "that hand is empty: correct its size first");
        if (s.hand[c]) return;
        need(deck()[c] && !table(d).minus(late)[c], "that card is somewhere else");
        if (d.gone[0][c]) d.gone = {};
        swap_out(c);
        int out = -1;
        s.hand.each([&](int i) { out = i; });
        s.hand.reset(out), s.hand.set(c);
    }

    void correct(const std::string& word, int player, const std::string& field, const std::vector<int>& v) {
        const auto owner = [&](int k) { need(v[k] >= 0 && v[k] <= d.n(), "nobody by that number"); return static_cast<uint8_t>(v[k]); };
        const auto numbers = [&](size_t n) { need(v.size() == n, "wrong number of values"); };
        const auto tags = [&](Side& s, int c, int sign) { for (int t = 0; t < kTags; ++t) s.tags[t] = static_cast<uint8_t>(std::max(0, s.tags[t] + sign * cards()[c].tags[t])); };
        if (word == "set") {
            numbers(1), check_player(player);
            Side& s = d.p[player];
            const int x = v[0];
            const auto range = [&](int low, int high) { need(x >= low && x <= high, "that number is not possible"); return x; };
            if (field.size() == 6 && field.substr(0, 5) == "stock" && field[5] >= '0' && field[5] < '6') {
                s.stock[field[5] - '0'] = static_cast<int16_t>(range(0, 999));
                if (field[5] == '0' && owed[player]) paid[player] = 1;
            }
            else if (field.size() == 5 && field.substr(0, 4) == "prod" && field[4] >= '0' && field[4] < '6') s.prod[field[4] - '0'] = static_cast<int16_t>(range(field[4] == '0' ? -5 : 0, 99));
            else if (field == "tr") s.tr = static_cast<int16_t>(range(0, 120));
            else if (field == "hand") {
                need(player > 0, "add or remove the cards themselves"), range(0, 60), hand_size(player, x);
            } else if (field == "passed") s.passed = static_cast<uint8_t>(range(0, 1));
            else if (field == "temp") d.temp = static_cast<uint8_t>(range(0, kTempSteps));
            else if (field == "oxygen") d.oxygen = static_cast<uint8_t>(range(0, kMaxOxygen));
            else throw Bad{"not understood"};
        } else if (word == "tile") {  // kind 0 none, 1 ocean, 2 greenery, 3 city, 4 special
            numbers(3), need(v[0] >= 0 && v[0] < kSpaces && v[1] >= 0 && v[1] <= 4, "not understood"), check_player(v[2]);
            const Mask at = bit(v[0]);
            need(v[1] != 1 || d.ocean & at || d.oceans < kMaxOceans, "all nine oceans are placed");
            d.ocean &= ~at;
            for (Side& s : d.p) {
                s.green &= ~at, s.city &= ~at, s.special &= ~at, s.claim &= ~at;
                if (s.capital == v[0]) s.capital = -1;
                if (s.commercial == v[0]) s.commercial = -1;
            }
            Side& s = d.p[v[2]];
            if (v[1]) (v[1] == 1 ? d.ocean : v[1] == 2 ? s.green : v[1] == 3 ? s.city : s.special) |= at;
            d.oceans = static_cast<uint8_t>(std::popcount(d.ocean));
        } else if (word == "hold") {
            numbers(1);
            const int c = card(v, 0);
            found(c), d.p[0].hand.set(c);
        } else if (word == "drop") {
            numbers(1), need(d.p[0].hand[card(v, 0)], "not in the hand");
            d.p[0].hand.reset(v[0]), d.gone[0].set(v[0]);
        } else if (word == "table") {
            numbers(2), check_player(v[0]);
            const int c = card(v, 1);
            if (v[0] == 0 && d.p[0].hand[c]) d.p[0].hand.reset(c);
            else found(c);
            Side& s = d.p[v[0]];
            if (cards()[c].type == Type::Event) s.events.set(c);
            else s.played.set(c), tags(s, c, 1);
        } else if (word == "untable") {
            numbers(1);
            const int c = card(v, 0);
            for (Side& s : d.p) {
                if (s.played[c]) tags(s, c, -1);
                if (s.played[c] && holder_slot(c) >= 0) s.counter[holder_slot(c)] = 0;
                s.played.reset(c), s.events.reset(c);
            }
        } else if (word == "count" || word == "act") {
            numbers(2);
            const int c = card(v, 0), slot = word == "count" ? holder_slot(c) : action_slot(c);
            int who = -1;
            for (int q = 0; q < d.n(); ++q) if (d.p[q].played[c]) who = q;
            need(slot >= 0 && who >= 0 && v[1] >= 0 && v[1] < 100, "not possible for that card");
            Side& s = d.p[who];
            if (word == "count") s.counter[slot] = static_cast<uint8_t>(v[1]);
            else s.acted = (s.acted & ~(1ull << slot)) | uint64_t(v[1] != 0) << slot;
        } else if (word == "goal" || word == "award") {
            numbers(2), need(v[0] >= 0 && v[0] < 5, "not understood");
            (word == "goal" ? d.milestone : d.award)[v[0]] = owner(1);
            need(claimed(d) <= 3 && funded(d) <= 3, "only three of them");
        } else if (word == "turn") {
            numbers(2), check_player(v[0]), need((v[1] == 1 || v[1] == 2) && !d.to_buy, "not possible now");
            need(!d.spots[0] && !d.draw && !d.look && !d.search && !d.offer.any() && !d.university, "finish the present action first");
            d.turn = static_cast<uint8_t>(v[0]), d.left = static_cast<uint8_t>(v[1]), d.p[v[0]].passed = 0;
        } else throw Bad{"not understood"};
    }

    void legal(Story& out, const std::vector<Move>& list, const Trace* trace) {
        // The best score of any turn that begins with the move.
        std::vector<const Option*> best(list.size());
        if (trace)
            for (const Option& o : trace->options)
                for (size_t k = 0; k < list.size(); ++k)
                    if (!best[k] && o.turn.path[0].kind == list[k].kind && o.turn.path[0].id == list[k].id && (list[k].kind == Kind::Sell || o.turn.path[0] == list[k])) best[k] = &o;
        size_t k = 0;
        out.list("legal", list, [&](const Move& m) {
            out.text += "{\"m\":", out.raw(m), out.add(",\"name\":\"%s\"", name(m).c_str());
            if (const std::string more = note(d, m); !more.empty()) out.add(",\"note\":\"%s\"", more.c_str());
            if (foe_moves() && list.size() > 1 && (m.kind == Kind::Use || m.kind == Kind::Play)) {
                Duel e = d;
                duel::play(e, m);
                if (phase(e) == Phase::Place) out.text += ",\"tile\":1";
            }
            if (best[k]) out.add(",\"score\":%.2f", best[k]->score);
            out.text += '}', ++k;
        });
    }

    std::string answer(const std::string& line) {
        Story out;
        if (line == "cards") {
            Bits all;
            for (int c = 0; c < kMaxCards; ++c) all.set(c);
            out.text = "{", out.cards_of("cards", all), out.text += ',';
            out.list("corps", std::array{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}, [&](int c) { out.add("\"%s\"", corp_name(static_cast<Corp>(c))); }), out.text += ',';
            out.cards_of("base", base_cards()), out.text += ',', out.cards_of("corporate", all_cards()), out.text += ',';
            Bits act, hold;
            for (int k = 0; k < kActionCards && action_card(k) >= 0; ++k) act.set(action_card(k));
            for (int k = 0; k < kHolders && holder_card(k) >= 0; ++k) hold.set(holder_card(k));
            out.cards_of("actions", act), out.text += ',', out.cards_of("holders", hold), out.add(",\"seats\":%d,\"bonus\":%.0f,", kSeats, chooser.brain.bonus);
            out.list("board", board(), [&](const Space& s) {
                out.add("[%d,%d,%d,%d,\"%s\"]", s.row, s.x, s.ocean_area, s.noctis, (std::string(s.plants, 'P') + std::string(s.steel, 'S') + std::string(s.titanium, 'T') + std::string(s.cards, 'C')).c_str());
            });
            return out.text + '}';
        }
        try {
            std::vector<std::string> parts;
            std::istringstream in(line);
            for (std::string part; std::getline(in, part, ';');) parts.push_back(part);
            replay(parts), write(out, parts);
        } catch (const Bad& bad) {
            return "{\"error\":\"" + bad.why + "\"}";
        }
        return out.text;
    }
    void replay(const std::vector<std::string>& parts) {
        setup.clear(), oceans.clear(), owed = {}, paid = {}, unsure.clear(), warm = 0, at = 0, late = {}, offered = dealt = pack = kept = {}, passed = {}, draft = false, round = 0, d = Duel{};
        for (const std::string& part : parts) event(part), ++at;
    }

    // The net knows no draft: a card is worth the best purchase that has it, from the cards picked so far.
    void write_picks(Story& out) {
        struct Pick { int card; Bits take; Value value; double score = kNotPlayed; };
        std::vector<Candidate> list;
        std::vector<Bits> sets;
        std::vector<Value> values;
        Chooser::subsets(kept | pack, most_bought(d, 0), sets);
        std::erase_if(sets, [&](const Bits& b) { return (b & pack).count() > 1; });
        for (const Bits& take : sets) list.push_back({d, {}, 0}), buy(list.back().d, 0, kept | pack, take);
        chooser.evaluate(static_cast<int>(list.size()), [&](int i) -> const Duel& { return list[i].d; }, d, 0, values);
        double without = kNotPlayed;
        std::vector<Pick> picks;
        pack.each([&](int c) { picks.push_back({c, {}, {}}); });
        for (size_t i = 0; i < sets.size(); ++i) {
            const double score = chooser.score(values[i]);
            if (!(sets[i] & pack).any()) without = std::max(without, score);
            for (Pick& p : picks) if (sets[i][p.card] && score > p.score) p.score = score, p.value = values[i], p.take = sets[i];
        }
        std::stable_sort(picks.begin(), picks.end(), [](const Pick& a, const Pick& b) { return a.score > b.score; });
        out.list("picks", picks, [&](const Pick& p) {
            out.add("{\"card\":\"%s\"", cards()[p.card].name);
            if (p.score > kNotPlayed) out.add(",\"gain\":%.2f,\"win\":%.4f,\"margin\":%.2f", p.score - without, p.value.win, p.value.margin);
            out.text += '}';
        });
        out.text += ',';
    }

    std::vector<int> numbers() const {
        std::vector<int> v;
        for (const Side& s : d.sides()) {
            v.insert(v.end(), s.stock.begin(), s.stock.end()), v.insert(v.end(), s.prod.begin(), s.prod.end()), v.push_back(s.tr);
            v.insert(v.end(), s.counter.begin(), s.counter.end());
        }
        return v;
    }
    std::vector<Way> outcomes(const std::vector<std::string>& parts, const std::vector<Edits>& all) {
        std::vector<Way> ways{{{}, numbers()}};
        for (const Edits& edits : all) {
            auto other = parts;
            for (const auto& [k, text] : edits) other[k] = text;
            try { replay(other); } catch (const Bad&) { continue; }
            ways.push_back({edits, numbers()});
        }
        replay(parts);
        return ways;
    }
    std::vector<Way> ocean_ways(const std::vector<std::string>& parts) {
        std::vector<Edits> all;
        std::vector<int> order(oceans.size());
        std::iota(order.begin(), order.end(), 0);
        for (int tries = 0; tries < 120 && std::next_permutation(order.begin(), order.end()); ++tries) {
            Edits edits;
            for (size_t k = 0; k < oceans.size(); ++k) {
                std::istringstream in(parts[oceans[k].at]);
                std::string word, kind, space, rest;
                in >> word >> kind >> space, std::getline(in, rest);
                edits.push_back({oceans[k].at, word + ' ' + kind + ' ' + std::to_string(oceans[order[k]].space) + rest});
            }
            all.push_back(edits);
        }
        return outcomes(parts, all);
    }
    std::vector<Way> move_ways(const std::vector<std::string>& parts, const std::vector<Unsure>& open) {
        std::vector<Edits> all{{}};
        for (const Unsure& u : open)
            if (const size_t n = all.size(); !u.from.empty())
                for (const Move& m : u.from) {
                    if (m == u.move) continue;
                    std::string text = "move";
                    for (int x : {static_cast<int>(m.kind), int{m.id}, int{m.option}, int{m.a}, int{m.b}, int{m.target}}) text += ' ' + std::to_string(x);
                    for (size_t k = 0; k < n; ++k) all.push_back(all[k]), all.back().push_back({u.at, text});
                }
        all.erase(all.begin());
        return outcomes(parts, all);
    }
    // Which numbers tell the ways apart: as few as possible, and those easiest to see first. `metal`: steel, titanium
    // and heat that are asked anyway, as they depend on how was paid.
    std::vector<int> telling(const std::vector<Way>& ways, bool ocean, const std::vector<int>& metal) const {
        std::vector<int> ask, order;
        const int size = static_cast<int>(ways[0].have.size()) / d.n();
        if (ocean) order = {MC, PL, ST, TI, HE, EN};
        else {
            for (int h = kCount; h < size; ++h) order.push_back(h);
            for (int x : std::initializer_list<int>{EN, PL, ST, TI, 6 + HE, HE, 12, 6 + PL, 6 + EN, 6 + ST, 6 + TI, 6 + MC, MC}) order.push_back(x);
        }
        const auto kinds = [&] { std::set<std::vector<int>> all; for (const Way& w : ways) { std::vector<int> v; for (int a : ask) v.push_back(w.have[a]); all.insert(v); } return all.size(); };
        for (int x : order)
            for (int q = 0; q < d.n(); ++q) {
                const int a = q * size + x;
                if ((q == 0 && x < kCount) || std::find(metal.begin(), metal.end(), a) != metal.end()) continue;
                const size_t before = kinds();
                ask.push_back(a);
                if (kinds() == before) ask.pop_back();
            }
        return ask;
    }
    void write_ways(Story& out, const std::vector<Way>& ways, const std::vector<int>& ask) const {
        const int size = static_cast<int>(ways[0].have.size()) / d.n();
        out.list("ask", ask, [&](int a) {
            const int q = a / size, x = a % size;
            const std::string field = x < 6 ? "stock" + std::to_string(x) : x < 12 ? "prod" + std::to_string(x - 6) : x == 12 ? "tr" : "on " + std::to_string(holder_card(x - kCount));
            out.add("{\"q\":%d,\"f\":\"%s\"}", q, field.c_str());
        }), out.text += ',';
        out.list("ways", ways, [&](const Way& w) {
            out.text += '{', out.list("edits", w.edits, [&](const auto& e) { out.add("[%d,\"%s\"]", e.first, e.second.c_str()); }), out.text += ',';
            out.list("have", ask, [&](int a) { out.add("%d", w.have[a]); }), out.text += '}';
        }), out.text += ',';
    }

    void write(Story& out, const std::vector<std::string>& parts) {
        out.text = "{", out.from = &d, out.late = late;
        Trace trace;
        std::vector<Candidate> list;
        std::vector<Bits> sets;
        // Advice on sets of cards: positions after taking each.
        const auto advise_sets = [&](const Bits& from, bool next) {
            chooser.trace = &trace, chooser.set(list, d, 0, next), chooser.trace = nullptr;
            out.options(trace, 0, &from), out.cards_of("offered", from), out.text += ',';
        };
        if (setup != "done") {
            if (setup == "corporation") {
                for (int c : corps) {
                    Duel e = d;
                    take_corporation(e, 0, c);
                    Chooser::subsets(dealt, most_bought(e, 0), sets);
                    for (const Bits& take : sets) list.push_back({e, {}, 0}), buy(list.back().d, 0, dealt, take);
                }
                advise_sets(dealt, d.starter == 0);
                out.list("corps", corps, [&](int c) { out.add("\"%s\"", corp_name(static_cast<Corp>(c))); }), out.text += ',';
            }
            if (setup == "foe") {  // the page asks in turn order, from the first player on
                int q = d.starter;
                while (d.p[q].corp != kNoCorp) q = d.after(q);
                out.add("\"who\":%d,", q);
            }
            out.add("\"corporate\":%d,\"phase\":\"%s\",", d.corporate, setup.c_str()), out.state(d), out.text += '}';
            return;
        }
        const Phase at = phase(d);
        const char* names[] = {"research", "place", "discard", "reveal", "choose", "act", "over"};
        std::string now = d.over ? "over" : d.to_buy & 1 ? offered.any() ? "buy" : !draft ? "offer" : pack.any() ? "pick" : round < 2 ? "pack" : "foetook" : d.to_buy ? "foebuy" : names[static_cast<int>(at)];
        if (now == "act" && d.turn == 0 && owing()) {
            std::vector<int> buyers;
            for (int q = 1; q < d.n(); ++q) if (warm_buyer(q)) buyers.push_back(q);
            out.list("warm", buyers, [&](int q) { out.add("%d", q); }), out.text += ',';
        }
        std::vector<Unsure> now_asked;
        if (our_look()) now_asked.assign(unsure.begin(), unsure.begin() + static_cast<long>(batch()));
        if (!now_asked.empty())
            out.list("unsure", now_asked, [&](const Unsure& u) {
                out.add("{\"at\":%d,\"q\":%d,\"steel\":%d,\"titanium\":%d,\"heat\":%d,\"may\":%d,\"what\":\"%s\",\"m\":", u.at, u.player, u.steel, u.titanium, u.heat, u.may, name(u.move).c_str()), out.raw(u.move);
                out.text += '}';
            }), out.text += ',';
        bool open = false;  // something is asked about their moves
        if (!now_asked.empty()) {
            const int size = static_cast<int>(numbers().size()) / d.n();
            std::vector<int> metal;
            for (int q = 1; q < d.n(); ++q)
                for (const Unsure& u : now_asked) if (u.player == q) {
                    if (u.steel) metal.push_back(q * size + ST);
                    if (u.titanium) metal.push_back(q * size + TI);
                    if (u.heat && d.p[q].stock[HE]) metal.push_back(q * size + HE);
                }
            for (int q = 1; q < d.n(); ++q) if (owed[q]) metal.push_back(q * size + MC);  // not known before the hand
            for (int q = 1; q < d.n(); ++q) if (warm_buyer(q)) metal.push_back(q * size + HE);
            const auto ways = move_ways(parts, now_asked);
            const auto ask = telling(ways, false, metal);
            if (!ask.empty()) write_ways(out, ways, ask);
            open = !ask.empty() || std::any_of(now_asked.begin(), now_asked.end(), [](const Unsure& u) { return u.steel || u.titanium || u.heat; });
        }
        if (owing()) out.list("paid", std::vector<int>(paid.begin(), paid.begin() + d.n()), [&](int n) { out.add("%d", n); }), out.text += ',';
        if (late.any()) out.add("\"late\":%d,", late.count());
        if (late.any() && ((d.to_buy & 1) || (now == "act" && d.turn == 0))) {  // our hand first: all advice needs it
            out.add("\"corporate\":%d,\"phase\":\"drew\",\"left\":%d,", d.corporate, d.left), out.state(d), out.text += '}';
            return;
        }
        if (now == "act" && d.turn == 0 && owing()) {  // before any advice
            out.list("owed", std::vector<int>(owed.begin(), owed.begin() + d.n()), [&](int n) { out.add("%d", n); });
            out.add(",\"corporate\":%d,\"phase\":\"hands\",\"left\":%d,", d.corporate, d.left), out.state(d), out.text += '}';
            return;
        }
        if (!open && ((now == "act" && d.turn == 0) || ((d.to_buy & 1) && !offered.any() && !pack.any() && !kept.any())) &&
            std::any_of(oceans.begin(), oceans.end(), [&](const Ocean& o) { return o.player != oceans[0].player; })) {
            const auto ways = ocean_ways(parts);
            if (const auto ask = telling(ways, true, {}); !ask.empty()) {
                write_ways(out, ways, ask);
                out.add("\"corporate\":%d,\"phase\":\"oceans\",\"left\":%d,", d.corporate, d.left), out.state(d), out.text += '}';
                return;
            }
        }
        if (owing()) out.list("owed", std::vector<int>(owed.begin(), owed.begin() + d.n()), [&](int n) { out.add("%d", n); }), out.text += ',';
        if (now == "foebuy") out.add("\"who\":%d,", next_foe());
        if (now == "pack") out.add("\"need\":%d,", 4 - round), out.cards_of("passed", round ? passed[0] : Bits{}), out.text += ',';
        if (now == "foetook") out.cards_of("passed", passed[round - 2]), out.text += ',';
        if (now == "pick" || now == "pack" || now == "foetook") out.cards_of("kept", kept), out.text += ',';
        if (now == "pick") write_picks(out);
        if (now == "buy") {
            Chooser::subsets(offered, most_bought(d, 0), sets);
            for (const Bits& take : sets) list.push_back({d, {}, 0}), buy(list.back().d, 0, offered, take);
            out.add("\"most\":%d,", std::min(4, most_bought(d, 0)));
            advise_sets(offered, d.starter == 0);
        } else if (!d.over && !d.to_buy) {
            if (at == Phase::Reveal) out.add("\"draw\":%d,\"look\":%d,\"search\":%d,\"price\":%d,\"keep\":%d,", d.draw, d.look, d.search, d.price, d.keep);
            if (at == Phase::Choose) {
                Chooser::subsets(d.offer, most_choices(d), sets);
                for (const Bits& take : sets) list.push_back({d, {}, 0}), choose(list.back().d, take);
                out.add("\"most\":%d,\"price\":%d,", most_choices(d), d.price);
                advise_sets(d.offer, false);
            }
            std::vector<Move> all;
            if (at == Phase::Place || at == Phase::Discard || at == Phase::Act) moves(d, all);
            if (d.turn == 0 && !all.empty()) {
                chooser.trace = &trace, chooser.turn(d, chooser.brain.limit, false), chooser.trace = nullptr;
                out.options(trace, 0, nullptr);
                legal(out, all, &trace), out.text += ',';
            } else if (!all.empty()) {
                // Moves that show no card; then what each unseen card could do.
                std::erase_if(all, [](const Move& m) { return m.kind == Kind::Sell || m.kind == Kind::Play || m.kind == Kind::Discard || m.save; });  // how they paid is seen in their numbers at our turn
                legal(out, all, nullptr), out.text += ",\"plays\":{";
                if (const Bits& hand = d.p[d.turn].hand; at == Phase::Act && hand.any() && !d.p[d.turn].first_action) {
                    bool comma = false;
                    int stand_in = 0;
                    hand.each([&](int c) { stand_in = c; });
                    deck().minus(table(d).minus(late)).each([&](int c) {
                        Duel e = d;
                        e.p[e.turn].hand.reset(stand_in), e.p[e.turn].hand.set(c);
                        moves(e, all);
                        std::erase_if(all, [&](const Move& m) { return m.kind != Kind::Play || m.id != c || m.save; });
                        if (all.empty()) return;
                        out.add("%s\"%s\":{", comma ? "," : "", cards()[c].name), comma = true;
                        legal(out, all, nullptr), out.text += '}';
                    });
                }
                out.text += "},";
            }
        }
        if (d.over) out.add("\"result\":%.1f,", result(d, 0));
        if (!d.to_buy) {
            std::vector<Value> v;
            chooser.evaluate(1, [&](int) -> const Duel& { return d; }, d, 0, v);
            out.add("\"view\":[%.4f,%.2f,%.1f],", v[0].win, v[0].margin, v[0].left);
        }
        out.add("\"corporate\":%d,\"phase\":\"%s\",\"left\":%d,\"first\":%d,", d.corporate, now.c_str(), d.left, d.p[d.turn].first_action);
        out.state(d), out.text += '}';
    }
};
