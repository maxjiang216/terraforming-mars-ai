// Part of duel_play.cpp: advice during a real game against somebody else.
//
// The page sends the whole game as events separated by ';', so undo is dropping the last ones. We are
// player 0. The other hand is unknown: it holds as many unseen cards as stand-ins, which the net cannot
// tell from the real ones (it sees their number only); a card that turns up elsewhere is swapped out.
//
//   game CORPORATE STARTER [DRAFT]    STARTER 0: we start, 1: the other player
//   mine CORP CORP CARD x10           what we were dealt
//   begin CORP CARD..                 what we take
//   foe CORP N                        the other corporation and the number of cards kept
//   offer CARD..  /  take CARD..      our research; take also answers a look at cards
//   pack CARD.., pick CARD, foetook CARD   research with draft, instead of offer: our four cards and a pick, the three passed
//                                     to us and a pick; then the packs come back, so what the other player took says it all
//   foebuy N                          the other research
//   move KIND ID OPTION A B           an action or tile of the player to move
//   reveal CARD..                     cards we drew, then looked at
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

    static Bits seen(const Duel& d) { return d.p[0].hand | d.p[0].played | d.p[0].events | d.p[1].played | d.p[1].events | d.gone[0] | d.offer; }
    Bits deck() const { return d.corporate ? all_cards() : base_cards(); }
    // Unseen cards that may stand for cards of the other player. The deck was shuffled again if there are too few.
    Bits strangers(int n) {
        for (int again = 0; again < 2; ++again) {
            Bits left = deck().minus(seen(d) | d.p[1].hand | offered | pack | kept), out;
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
        if ((d.p[0].hand | d.p[0].played | d.p[0].events | d.p[1].played | d.p[1].events | d.offer)[c]) throw Bad{std::string(cards()[c].name) + " is already in the game"};
        if (d.gone[0][c]) d.gone = {};
        if (d.p[1].hand[c]) {
            const Bits other = strangers(1);
            d.p[1].hand.reset(c), d.p[1].hand = d.p[1].hand | other;
        }
    }
    void turn_up(const std::vector<int>& ids) {
        Table t(1, d.corporate);
        t.deck.assign(ids.rbegin(), ids.rend());
        reveal(d, t);
    }
    // The other player's draws need no input.
    void settle_foe() {
        while (!d.over && !d.to_buy && d.turn == 1 && phase(d) == Phase::Reveal && !d.look && !d.search) {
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
        const bool playing = setup == "done", acting = playing && !d.over && !d.to_buy;
        if (word == "game") {
            need(v.size() == 2 || v.size() == 3, "wrong number of values");
            draft = v.size() == 3 && v[2], round = 0, pack = kept = {};
            d = new_duel(v[0]), d.starter = d.turn = v[1] != 0, setup = "mine", offered = dealt = {};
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
            need(setup == "foe" && v.size() == 2 && v[0] >= 0 && v[0] < (d.corporate ? 12 : 10) && v[0] != d.p[0].corp, "which corporation, and how many cards?");
            take_corporation(d, 1, v[0]);
            need(v[1] >= 0 && v[1] <= std::min(10, most_bought(d, 1)), "too many cards");
            const Bits some = strangers(v[1]);
            buy(d, 1, some, some), setup = "done";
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
        } else if (word == "foebuy") {
            numbers(1), need(playing && d.to_buy & 2 && !(d.to_buy & 1), "no research now");
            need(v[0] >= 0 && v[0] <= 4 && v[0] <= most_bought(d, 1), "the other player has not enough M€ for that: correct it first");
            const Bits some = strangers(v[0]);
            buy(d, 1, some, some);
        } else if (word == "move") {
            numbers(5), need(acting, "nobody moves now");
            const auto byte = [&](int x) { need(x >= 0 && x < 256, "not understood"); return static_cast<uint8_t>(x); };
            const Move m{static_cast<Kind>(byte(v[0])), byte(v[1]), byte(v[2]), byte(v[3]), byte(v[4])};
            if (d.turn == 1 && m.kind == Kind::Play) show_card(m.id);
            std::vector<Move> list;
            moves(d, list);
            Move plain = m;
            const bool more = m.kind == Kind::Sell && m.option;
            if (more) plain.option = 0;
            need(std::find(list.begin(), list.end(), plain) != list.end(), "not possible in this position");
            duel::play(d, m);
        } else if (word == "reveal") {
            need(acting && d.turn == 0 && phase(d) == Phase::Reveal && v.size() == size_t(d.draw + d.look + d.search), "a different number of cards");
            set_of(v, 0).each([&](int c) { found(c); });
            turn_up(v);
        } else if (word == "foesell") {
            numbers(1), need(acting && d.turn == 1 && phase(d) == Phase::Act && v[0] > 0 && v[0] <= d.p[1].hand.count(), "not that many cards in that hand");
            std::vector<int> ids;
            d.p[1].hand.each([&](int c) { ids.push_back(c); });
            for (int k = 0; k < v[0]; ++k) duel::play(d, {Kind::Sell, static_cast<uint8_t>(ids[k]), static_cast<uint8_t>(k + 1 < v[0])});
        } else if (word == "foekeep") {
            numbers(1), need(acting && d.turn == 1 && phase(d) == Phase::Reveal && d.look && !d.search, "nothing to keep now");
            std::vector<int> ids;
            strangers(d.draw + d.look).each([&](int c) { ids.push_back(c); });
            turn_up(ids);
            need(v[0] >= 0 && v[0] <= most_choices(d), "cannot keep that many");
            Bits take;
            d.offer.each([&](int c) { if (take.count() < v[0]) take.set(c); });
            choose(d, take);
        } else if (word == "foesearch") {
            numbers(1), need(acting && d.turn == 1 && phase(d) == Phase::Reveal && d.search, "no search now");
            found(card(v, 0)), turn_up(v);
        } else if (word == "searched") {
            numbers(1), need(acting && phase(d) == Phase::Reveal && d.search && !d.draw && !d.look && (v[0] == 0 || v[0] == 1), "no search now");
            const int who = d.turn;
            turn_up({});  // the card stays among the unseen ones
            if (v[0]) d.p[who].played.each([&](int c) { if (std::string(cards()[c].name) == "Search For Life") d.p[who].counter[holder_slot(c)] = 1; });
        } else if (word == "foediscard") {
            numbers(1), need(acting && d.turn == 1 && phase(d) == Phase::Discard, "nothing to discard now");
            uint8_t c = kNoCard;
            if (v[0]) d.p[1].hand.each([&](int i) { c = static_cast<uint8_t>(i); });
            duel::play(d, {Kind::Discard, c});
        } else {
            need(playing, "the game has not begun");
            correct(word, player, field, v);
        }
        if (setup == "done") settle_foe();
    }
    // The other player shows a card from hand.
    void show_card(int c) {
        Side& s = d.p[1];
        need(c < kMaxCards && s.hand.any(), "that hand is empty: correct its size first");
        if (s.hand[c]) return;
        need(deck()[c] && !(d.p[0].hand | d.p[0].played | d.p[0].events | s.played | s.events)[c], "that card is somewhere else");
        if (d.gone[0][c]) d.gone = {};
        int out = -1;
        s.hand.each([&](int i) { out = i; });
        s.hand.reset(out), s.hand.set(c);
    }

    void correct(const std::string& word, int player, const std::string& field, const std::vector<int>& v) {
        const auto owner = [&](int k) { need(v[k] >= 0 && v[k] <= 2, "nobody by that number"); return static_cast<uint8_t>(v[k]); };
        const auto numbers = [&](size_t n) { need(v.size() == n, "wrong number of values"); };
        const auto tags = [&](Side& s, int c, int sign) { for (int t = 0; t < kTags; ++t) s.tags[t] = static_cast<uint8_t>(std::max(0, s.tags[t] + sign * cards()[c].tags[t])); };
        if (word == "set") {
            numbers(1), need(player == 0 || player == 1, "nobody by that number");
            Side& s = d.p[player];
            const int x = v[0];
            const auto range = [&](int low, int high) { need(x >= low && x <= high, "that number is not possible"); return x; };
            if (field.size() == 6 && field.substr(0, 5) == "stock" && field[5] >= '0' && field[5] < '6') s.stock[field[5] - '0'] = static_cast<int16_t>(range(0, 999));
            else if (field.size() == 5 && field.substr(0, 4) == "prod" && field[4] >= '0' && field[4] < '6') s.prod[field[4] - '0'] = static_cast<int16_t>(range(field[4] == '0' ? -5 : 0, 99));
            else if (field == "tr") s.tr = static_cast<int16_t>(range(0, 120));
            else if (field == "hand") {
                need(player == 1, "add or remove the cards themselves"), range(0, 60);
                while (s.hand.count() > x) { int out = 0; s.hand.each([&](int i) { out = i; }), s.hand.reset(out); }
                s.hand = s.hand | strangers(x - s.hand.count());
            } else if (field == "passed") s.passed = static_cast<uint8_t>(range(0, 1));
            else if (field == "temp") d.temp = static_cast<uint8_t>(range(0, kTempSteps));
            else if (field == "oxygen") d.oxygen = static_cast<uint8_t>(range(0, kMaxOxygen));
            else throw Bad{"not understood"};
        } else if (word == "tile") {  // kind 0 none, 1 ocean, 2 greenery, 3 city, 4 special; owner 0 or 1
            numbers(3), need(v[0] >= 0 && v[0] < kSpaces && v[1] >= 0 && v[1] <= 4 && (v[2] == 0 || v[2] == 1), "not understood");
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
            numbers(2), need(v[0] == 0 || v[0] == 1, "nobody by that number");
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
            need(slot >= 0 && (d.p[0].played | d.p[1].played)[c] && v[1] >= 0 && v[1] < 100, "not possible for that card");
            Side& s = d.p[d.p[1].played[c]];
            if (word == "count") s.counter[slot] = static_cast<uint8_t>(v[1]);
            else s.acted = (s.acted & ~(1ull << slot)) | uint64_t(v[1] != 0) << slot;
        } else if (word == "goal" || word == "award") {
            numbers(2), need(v[0] >= 0 && v[0] < 5, "not understood");
            (word == "goal" ? d.milestone : d.award)[v[0]] = owner(1);
            need(claimed(d) <= 3 && funded(d) <= 3, "only three of them");
        } else if (word == "turn") {
            numbers(2), need((v[0] == 0 || v[0] == 1) && (v[1] == 1 || v[1] == 2) && !d.to_buy, "not possible now");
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
            out.cards_of("actions", act), out.text += ',', out.cards_of("holders", hold), out.add(",\"bonus\":%.0f,", chooser.brain.bonus);
            out.list("board", board(), [&](const Space& s) {
                out.add("[%d,%d,%d,%d,\"%s\"]", s.row, s.x, s.ocean_area, s.noctis, (std::string(s.plants, 'P') + std::string(s.steel, 'S') + std::string(s.titanium, 'T') + std::string(s.cards, 'C')).c_str());
            });
            return out.text + '}';
        }
        try {
            setup.clear(), offered = dealt = pack = kept = {}, passed = {}, draft = false, round = 0, d = Duel{};
            std::istringstream in(line);
            for (std::string part; std::getline(in, part, ';');) event(part);
            write(out);
        } catch (const Bad& bad) {
            return "{\"error\":\"" + bad.why + "\"}";
        }
        return out.text;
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

    void write(Story& out) {
        out.text = "{", out.from = &d;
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
            out.add("\"corporate\":%d,\"phase\":\"%s\",", d.corporate, setup.c_str()), out.state(d), out.text += '}';
            return;
        }
        const Phase at = phase(d);
        const char* names[] = {"research", "place", "discard", "reveal", "choose", "act", "over"};
        std::string now = d.over ? "over" : d.to_buy & 1 ? offered.any() ? "buy" : !draft ? "offer" : pack.any() ? "pick" : round < 2 ? "pack" : "foetook" : d.to_buy ? "foebuy" : names[static_cast<int>(at)];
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
                std::erase_if(all, [](const Move& m) { return m.kind == Kind::Sell || m.kind == Kind::Play || m.kind == Kind::Discard; });
                legal(out, all, nullptr), out.text += ",\"plays\":{";
                if (at == Phase::Act && d.p[1].hand.any() && !d.p[1].first_action) {
                    bool comma = false;
                    int stand_in = 0;
                    d.p[1].hand.each([&](int c) { stand_in = c; });
                    deck().minus(d.p[0].hand | d.p[0].played | d.p[0].events | d.p[1].played | d.p[1].events).each([&](int c) {
                        Duel e = d;
                        e.p[1].hand.reset(stand_in), e.p[1].hand.set(c);
                        moves(e, all);
                        std::erase_if(all, [&](const Move& m) { return m.kind != Kind::Play || m.id != c; });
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
