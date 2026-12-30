// vcqb/battle.cpp — scenario spec, battle core, greedy policy, round loop.
#include "vcqb/battle.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

#include "vcqb/json.hpp"

namespace vcqb {

namespace {

std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\n' || s[a] == '\r')) a++;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\n' || s[b - 1] == '\r')) b--;
  return s.substr(a, b - a);
}

std::string itoa(int v) { return std::to_string(v); }

bool isKnownSecondarySkill(const std::string& name) {
  for (const auto& s : secondarySkills()) {
    if (s == name) return true;
  }
  return false;
}
bool isMasteryLevel(const std::string& lvl) {
  for (const auto& m : masteryLevels()) {
    if (m == lvl) return true;
  }
  return false;
}

std::map<std::string, std::string> readStringMap(const Json* v, std::set<std::string>* allowed,
                                                 const std::string& what) {
  std::map<std::string, std::string> out;
  if (!v || v->isNull()) return out;
  if (!v->isObject()) throw std::runtime_error(what + ": expected object");
  for (const auto& kv : v->obj) {
    if (!kv.second.isString()) throw std::runtime_error(what + ": value must be a string");
    if (allowed && !allowed->count(kv.first)) throw std::runtime_error(what + ": unknown key " + kv.first);
    out[kv.first] = kv.second.text;
  }
  return out;
}

std::vector<CastRule> readCastRules(const Json* v) {
  std::vector<CastRule> out;
  if (!v || v->isNull()) return out;
  if (!v->isArray()) throw std::runtime_error("cast_rules: expected array");
  for (const Json& e : v->arr) {
    if (!e.isObject()) throw std::runtime_error("cast_rules: entry must be an object");
    CastRule r;
    if (const Json* s = e.find("Side"); s) r.side = static_cast<Side>(s->asInt());
    if (const Json* s = e.find("side"); s) r.side = static_cast<Side>(s->asInt());
    if (const Json* s = e.find("Round"); s) r.round = static_cast<int>(s->asInt());
    if (const Json* s = e.find("round"); s) r.round = static_cast<int>(s->asInt());
    if (const Json* s = e.find("Spell"); s) r.spell = s->asString();
    if (const Json* s = e.find("spell"); s) r.spell = s->asString();
    if (const Json* s = e.find("Mastery"); s) r.mastery = s->asString();
    if (const Json* s = e.find("mastery"); s) r.mastery = s->asString();
    if (const Json* s = e.find("Target"); s) r.target = static_cast<int>(s->asInt());
    if (const Json* s = e.find("target"); s) r.target = static_cast<int>(s->asInt());
    out.push_back(r);
  }
  return out;
}

std::vector<SideSlot> parseSide(const Json* raw, const std::string& where) {
  std::vector<SideSlot> out;
  if (!raw) return out;
  if (!raw->isArray()) throw std::runtime_error(where + ": expected array");
  for (size_t i = 0; i < raw->arr.size(); i++) {
    const Json& entry = raw->arr[i];
    if (!entry.isArray() || entry.arr.size() != 2) {
      throw std::runtime_error(where + ": entry " + std::to_string(i) + ": expected [creature, quantity]");
    }
    const Json& a = entry.arr[0];
    const Json& b = entry.arr[1];
    std::string cre;
    if (a.isString()) {
      cre = a.text;
    } else if (a.isNumber()) {
      cre = std::to_string(static_cast<long long>(a.asDouble()));
    } else {
      throw std::runtime_error(where + ": entry " + std::to_string(i) + ": creature must be an id or a name");
    }
    int qty = 0;
    if (b.isNumber()) {
      qty = static_cast<int>(b.asDouble());
    } else {
      throw std::runtime_error(where + ": entry " + std::to_string(i) + ": quantity must be an integer");
    }
    if (qty <= 0) throw std::runtime_error(where + ": entry " + std::to_string(i) + ": quantity must be > 0");
    SideSlot sl;
    sl.creature = trim(cre);
    sl.qty = qty;
    out.push_back(sl);
  }
  return out;
}

Hero readHero(const Json* v) {
  Hero h;
  if (!v || v->isNull()) return h;
  if (!v->isObject()) throw std::runtime_error("hero: expected object");
  if (const Json* x = v->find("attack")) h.attack = static_cast<int>(x->asInt());
  if (const Json* x = v->find("defense")) h.defense = static_cast<int>(x->asInt());
  if (const Json* x = v->find("spellpower")) h.spellpower = static_cast<int>(x->asInt());
  if (const Json* x = v->find("knowledge")) h.knowledge = static_cast<int>(x->asInt());
  if (const Json* x = v->find("luck")) h.luck = static_cast<int>(x->asInt());
  if (const Json* x = v->find("morale")) h.morale = static_cast<int>(x->asInt());
  if (const Json* s = v->find("skills")) h.skills = readStringMap(s, nullptr, "hero.skills");
  for (const char* flat : {"offence", "archery", "armorer"}) {
    if (const Json* s = v->find(flat)) {
      if (s->isString() && !h.skills.count(flat)) h.skills[flat] = s->text;
    }
  }
  if (const Json* arts = v->find("artifacts")) {
    if (!arts->isArray()) throw std::runtime_error("hero.artifacts: expected array");
    for (const Json& a : arts->arr) {
      if (!a.isObject()) throw std::runtime_error("hero.artifacts: entry must be an object");
      Hero::Artifact ar;
      if (const Json* n = a.find("name")) ar.name = n->isString() ? n->text : "";
      if (const Json* s = a.find("slot")) ar.slot = s->isString() ? s->text : "";
      h.artifacts.push_back(ar);
    }
  }
  return h;
}

void validateHero(const Hero* h, bool present, const std::string& where) {
  if (!present || !h) return;
  if (h->skills.size() > 8) {
    throw std::runtime_error(where + ": hero carries " + std::to_string(h->skills.size()) +
                             " secondary skills (at most 8 slots)");
  }
  for (const auto& kv : h->skills) {
    if (!isKnownSecondarySkill(kv.first)) {
      throw std::runtime_error(where + ": hero skill \"" + kv.first + "\" is not a secondary skill");
    }
    if (!isMasteryLevel(kv.second)) {
      throw std::runtime_error(where + ": hero skill \"" + kv.first + "\" has unknown mastery \"" + kv.second + "\"");
    }
  }
  for (size_t i = 0; i < h->artifacts.size(); i++) {
    if (trim(h->artifacts[i].name).empty()) {
      throw std::runtime_error(where + ": hero artifact " + std::to_string(i) + " has no name");
    }
  }
}

std::string readStr(const Json& doc, const char* key, const char* key2) {
  if (const Json* v = doc.find(key)) {
    if (v->isString() && !v->text.empty()) return v->text;
  }
  if (const Json* v = doc.find(key2)) {
    if (v->isString() && !v->text.empty()) return v->text;
  }
  return std::string();
}

}  // namespace

// ---- stack helpers ----

int Stack::speedVal() const {
  int v = combatant.speed();
  if (combatant.bonuses->slowPercent != 0) {
    v = static_cast<int>(static_cast<double>(v) * static_cast<double>(100 - combatant.bonuses->slowPercent) / 100.0);
  }
  if (v < 0) v = 0;
  return v;
}

void Stack::applyDefend() {
  combatant.defending = true;
  int base = combatant.creature->defense + combatant.bonuses->primaryDefense;
  int diff = static_cast<int>(static_cast<double>(base) * 1.2) - base;
  if (diff == 0) diff = 1;
  combatant.bonuses->primaryDefense += diff;
}

void Stack::clearDefend() {
  if (!combatant.defending) return;
  int base = combatant.creature->defense + combatant.bonuses->primaryDefense;
  int diff = static_cast<int>(static_cast<double>(base) * 1.2) - base;
  if (diff == 0) diff = 1;
  combatant.bonuses->primaryDefense -= diff;
  combatant.defending = false;
}

// ---- spec ----

Spec parseSpec(const std::string& src) {
  Json doc = parseJson(src);
  if (!doc.isObject()) throw std::runtime_error("scenario JSON: document must be an object");
  static const std::set<std::string> kKnown = {
      "sideA", "sideB", "side_a", "side_b", "heroA", "heroB", "hero_a", "hero_b", "spellsA", "spellsB",
      "spells_a", "spells_b", "formationA", "formationB", "formation_a", "formation_b", "max_rounds", "width",
      "height", "battlefield_width", "battlefield_height", "trace", "cell_width", "seed", "cast_rules",
      "casts_per_round", "no_edge_fix"};
  for (const auto& kv : doc.obj) {
    if (!kKnown.count(kv.first)) {
      throw std::runtime_error("scenario JSON: unknown field \"" + kv.first + "\"");
    }
  }
  Spec s;
  const Json* sa = doc.find("sideA");
  if (!sa || (sa->isArray() && sa->arr.empty())) sa = doc.find("side_a");
  const Json* sb = doc.find("sideB");
  if (!sb || (sb->isArray() && sb->arr.empty())) sb = doc.find("side_b");
  if (sa) {
    s.sideA = parseSide(sa, "sideA");
    s.hasSideA = true;
  }
  if (sb) {
    s.sideB = parseSide(sb, "sideB");
    s.hasSideB = true;
  }
  auto heroOf = [&](const char* camel, const char* snake, Hero& h, bool& has) {
    const Json* v = doc.find(camel);
    if (!v || v->isNull()) v = doc.find(snake);
    if (v && !v->isNull()) {
      h = readHero(v);
      has = true;
    }
  };
  heroOf("heroA", "hero_a", s.heroA, s.hasHeroA);
  heroOf("heroB", "hero_b", s.heroB, s.hasHeroB);
  auto spellsOf = [&](const char* camel, const char* snake, std::map<std::string, std::string>& out, bool& has) {
    const Json* v = doc.find(camel);
    if (!v || v->isNull()) v = doc.find(snake);
    if (v && !v->isNull()) {
      has = true;
      out = readStringMap(v, nullptr, "spells");
    }
  };
  spellsOf("spellsA", "spells_a", s.spellsA, s.hasSpellsA);
  spellsOf("spellsB", "spells_b", s.spellsB, s.hasSpellsB);
  s.formationA = readStr(doc, "formationA", "formation_a");
  s.formationB = readStr(doc, "formationB", "formation_b");
  if (const Json* v = doc.find("max_rounds")) s.maxRounds = static_cast<int>(v->asInt());
  if (const Json* v = doc.find("width")) s.width = static_cast<int>(v->asInt());
  if (const Json* v = doc.find("battlefield_width")) {
    if (s.width == 0) s.width = static_cast<int>(v->asInt());
  }
  if (const Json* v = doc.find("height")) s.height = static_cast<int>(v->asInt());
  if (const Json* v = doc.find("battlefield_height")) {
    if (s.height == 0) s.height = static_cast<int>(v->asInt());
  }
  if (const Json* v = doc.find("trace")) s.trace = v->isBool() ? v->asBool() : (v->asInt() != 0);
  if (const Json* v = doc.find("seed")) s.seed = v->asInt();
  if (const Json* v = doc.find("casts_per_round")) s.castsPerRound = static_cast<int>(v->asInt());
  if (const Json* v = doc.find("no_edge_fix")) s.noEdgeFix = v->isBool() ? v->asBool() : (v->asInt() != 0);
  s.castRules = readCastRules(doc.find("cast_rules"));
  return s;
}

Options specOptions(const Spec& s) {
  Options o;
  o.sideA = s.sideA;
  o.sideB = s.sideB;
  if (o.sideA.empty() || o.sideB.empty()) throw std::runtime_error("input JSON must contain non-empty sideA and sideB");
  if (o.sideA.size() > 7 || o.sideB.size() > 7) throw std::runtime_error("each side holds at most 7 stacks");
  int w = s.width, h = s.height;
  if (w != 0 || h != 0) {
    if (w == 0) w = kWidth;
    if (h == 0) h = kHeight;
    if (w != kWidth || h != kHeight) {
      throw std::runtime_error("battlefield: only the 17x11 default geometry is supported by the C++ port");
    }
  }
  if (s.hasHeroA) o.heroA = &s.heroA;
  if (s.hasHeroB) o.heroB = &s.heroB;
  o.spellsA = s.spellsA;
  o.spellsB = s.spellsB;
  std::string formA = s.formationA.empty() ? "loose" : s.formationA;
  std::string formB = s.formationB.empty() ? "loose" : s.formationB;
  if (formA != "loose" && formA != "tight") {
    throw std::runtime_error("formationA \"" + formA + "\" must be loose or tight");
  }
  if (formB != "loose" && formB != "tight") {
    throw std::runtime_error("formationB \"" + formB + "\" must be loose or tight");
  }
  o.formationA = formA;
  o.formationB = formB;
  validateHero(o.heroA, o.heroA != nullptr, "heroA");
  validateHero(o.heroB, o.heroB != nullptr, "heroB");
  auto checkSpells = [](const std::map<std::string, std::string>& sp, const std::string& side) {
    for (const auto& kv : sp) {
      if (!spellBonus(kv.first, kv.second)) {
        if (!spellBonus(kv.first, "basic") && !spellBonus(kv.first, "advanced") && !spellBonus(kv.first, "expert") &&
            !spellBonus(kv.first, "none")) {
          throw std::runtime_error(side + ": unknown spell \"" + kv.first + "\"");
        }
        throw std::runtime_error(side + ": spell \"" + kv.first + "\" has unknown mastery \"" + kv.second + "\"");
      }
    }
  };
  checkSpells(o.spellsA, "spellsA");
  checkSpells(o.spellsB, "spellsB");
  o.maxRounds = s.maxRounds == 0 ? 100 : s.maxRounds;
  if (s.seed < 0) throw std::runtime_error("seed must be >= 0");
  o.seed = static_cast<uint64_t>(s.seed);
  o.trace = s.trace;
  o.edgeFix = !s.noEdgeFix;
  o.castRules = s.castRules;
  o.castsPerRound = s.castsPerRound;
  return o;
}

// ---- battle ----

std::unique_ptr<Battle> newBattle(const Options& opts, std::shared_ptr<Table> table, EventSink* log,
                                  std::string* err) {
  if (!table) {
    if (err) *err = "no creature table";
    return nullptr;
  }
  auto b = std::make_unique<Battle>();
  b->table = table;
  b->log = log;
  b->trace = opts.trace;
  b->options = opts;
  b->cfg = defaultConfig();
  const Field& f = opts.field ? *opts.field : defaultField();
  b->field = &f;
  b->cfg.field = &f;
  b->obstacles = opts.obstacles;
  for (int hx : b->obstacles) {
    if (!f.available(hx)) {
      if (err) *err = "invalid obstacle hex";
      return nullptr;
    }
  }
  b->maxRounds = opts.maxRounds <= 0 ? 100 : opts.maxRounds;
  if (opts.seed != 0) b->rng = std::make_unique<SplitMix64>(opts.seed);
  b->heroes[0] = opts.heroA;
  b->heroes[1] = opts.heroB;
  for (int s = 0; s < 2; s++) {
    if (b->heroes[s] != nullptr && opts.castsPerRound > 0) {
      int m = opts.startMana[s];
      if (!opts.hasStartMana) m = b->heroes[s]->knowledge * 10;
      b->mana[s] = m;
    }
  }
  auto makeStack = [&](const Creature& cr, int qty, Side side, const Hero* hero,
                       const std::map<std::string, std::string>& spells, int uid) {
    b->ownedBonuses.push_back(std::make_unique<BonusBag>());
    BonusBag bag = creatureBonuses(*table, cr);
    bag = applyHeroBonuses(bag, hero);
    bag = applySpells(bag, spells);
    *b->ownedBonuses.back() = bag;
    auto st = std::make_unique<Stack>();
    st->combatant = newCombatant(cr, qty, side, b->ownedBonuses.back().get(), uid);
    st->combatant.field = &f;
    st->slot = 0;  // set by caller
    st->hero = hero;
    return st;
  };
  int uid = 0;
  struct SideDesc {
    Side side;
    const std::vector<SideSlot>* spec;
    const Hero* hero;
    const std::map<std::string, std::string>* spells;
    const std::string* form;
    std::string name;
  };
  std::vector<SideDesc> sides = {
      {kSideA, &opts.sideA, opts.heroA, &opts.spellsA, &opts.formationA, "attacker"},
      {kSideB, &opts.sideB, opts.heroB, &opts.spellsB, &opts.formationB, "defender"},
  };
  for (const auto& sd : sides) {
    std::vector<const Creature*> crs;
    std::vector<bool> dw;
    for (const auto& item : *sd.spec) {
      std::string e;
      const Creature* cr = table->byNameOrId(item.creature, &e);
      if (!cr) {
        if (err) *err = e;
        return nullptr;
      }
      crs.push_back(cr);
      dw.push_back(cr->doubleWide);
    }
    std::vector<int> positions;
    try {
      positions = f.placeStacks(sd.name, static_cast<int>(sd.spec->size()), *sd.form, b->obstacles, dw,
                                opts.edgeFix);
    } catch (const std::exception& ex) {
      if (err) *err = ex.what();
      return nullptr;
    }
    for (size_t slot = 0; slot < sd.spec->size(); slot++) {
      std::unique_ptr<Stack> st = makeStack(*crs[slot], (*sd.spec)[slot].qty, sd.side, sd.hero, *sd.spells, uid);
      st->slot = static_cast<int>(slot);
      if (slot < positions.size()) st->combatant.position = positions[slot];
      b->stacks.push_back(st.get());
      b->stackStore.push_back(std::move(st));
      uid++;
    }
  }
  return b;
}

std::vector<Stack*> Battle::aliveStacks(const Side* side) const {
  std::vector<Stack*> out;
  for (Stack* s : stacks) {
    if (!s->alive()) continue;
    if (side && s->combatant.side != *side) continue;
    out.push_back(s);
  }
  return out;
}

std::vector<int> Battle::hexesOccupied(const Stack* exclude) const {
  std::vector<int> out;
  for (Stack* s : stacks) {
    if (!s->alive() || s == exclude) continue;
    for (int hx : s->combatant.hexes(s->combatant.position)) out.push_back(hx);
  }
  return out;
}

std::vector<Stack*> Battle::adjacency(Stack* s) const {
  std::vector<int> sur =
      field->surroundingHexes(s->combatant.position, s->combatant.doubleWide(), s->combatant.side);
  std::vector<Stack*> out;
  for (Stack* o : aliveStacks(nullptr)) {
    if (o == s) continue;
    for (int hx : o->combatant.hexes(o->combatant.position)) {
      if (containsInt(sur, hx)) {
        out.push_back(o);
        break;
      }
    }
  }
  return out;
}

bool Battle::canShoot(Stack* s) const {
  if (!s->combatant.canShoot()) return false;
  for (Stack* adj : adjacency(s)) {
    if (adj->combatant.side != s->combatant.side) return false;
  }
  return true;
}

bool Battle::canShootTarget(Stack* s, Stack* target) const {
  if (!canShoot(s) || !target->alive()) return false;
  if (s->combatant.bonuses->limitedShootingRange) {
    int rng = *s->combatant.bonuses->limitedShootingRange;
    bool ok = false;
    for (int hx : target->combatant.hexes(target->combatant.position)) {
      if (field->distance(s->combatant.position, hx) <= rng) {
        ok = true;
        break;
      }
    }
    if (!ok) return false;
  }
  return true;
}

void Battle::reachableHexes(Stack* s, std::vector<int>& dist, std::vector<int>& avail) const {
  std::vector<int> occ = hexesOccupied(s);
  std::vector<int> acc = field->buildAccessibility(occ, obstacles);
  std::vector<int> own = s->combatant.hexes(s->combatant.position);
  for (int hx : own) {
    if (field->valid(hx)) acc[static_cast<size_t>(hx)] = kAccAccessible;
  }
  std::vector<int> pred;
  field->reachability(acc, s->combatant.position, s->combatant.doubleWide(), s->combatant.side,
                      s->combatant.creature->flying, own, dist, pred);
  avail = field->availableHexes(dist, s->speedVal());
}

bool Battle::meleeFrom(Stack* attacker, int pos, Stack* defender) const {
  return field->isMeleeAttackPossible(pos, attacker->combatant.doubleWide(), attacker->combatant.side,
                                      defender->combatant.position, defender->combatant.doubleWide(),
                                      defender->combatant.side);
}

namespace {
double hpFunction(int start, int end, int maxHP) {
  double rs = static_cast<double>(start) / static_cast<double>(maxHP);
  double re = static_cast<double>(end) / static_cast<double>(maxHP);
  const double base = 0.666666;
  return (base * (4 - rs - re)) * (rs - re) / 2.0;
}
}  // namespace

double Battle::calculateDamageReduce(Stack* attacker, Stack* defender, int damageDealt) const {
  const double healthBounty = 0.5, killBounty = 0.5;
  int maxHP = defender->combatant.maxHealth;
  int avail = defender->combatant.firstHPLeft() + (defender->combatant.count() - 1) * maxHP;
  if (damageDealt > avail) damageDealt = avail;
  AttackInfo ai = newAttackInfo(&defender->combatant, &attacker->combatant, 0, canShootTarget(defender, attacker),
                                 defender->combatant.position, attacker->combatant.position);
  int enemyDmg = averageDamage(ai, cfg);
  int enemiesKilled = damageDealt / maxHP;
  if (damageDealt % maxHP >= defender->combatant.firstHPLeft()) enemiesKilled++;
  int cnt = defender->combatant.count();
  if (cnt < 1) cnt = 1;
  double damagePerEnemy = static_cast<double>(enemyDmg) / static_cast<double>(cnt);
  int exceeding = damageDealt % maxHP;
  double hpValue = static_cast<double>(damageDealt / maxHP);
  if (defender->combatant.firstHPLeft() >= exceeding) {
    hpValue += hpFunction(defender->combatant.firstHPLeft(), defender->combatant.firstHPLeft() - exceeding, maxHP);
  } else {
    hpValue += hpFunction(defender->combatant.firstHPLeft(), 0, maxHP);
    hpValue += hpFunction(maxHP, maxHP + defender->combatant.firstHPLeft() - exceeding, maxHP);
  }
  return damagePerEnemy * (static_cast<double>(enemiesKilled) * killBounty + hpValue * healthBounty);
}

void Battle::resolveAttack(Stack* attacker, Stack* defender, bool shooting, int moveDistance, const int* fromPos,
                           int roundNo) {
  if (fromPos) attacker->combatant.position = *fromPos;
  int totalAttacks = attacker->combatant.totalAttacks(shooting);
  Roller* r = rng.get();
  for (int i = 0; i < totalAttacks; i++) {
    if (!attacker->alive() || !defender->alive()) break;
    int charge = i == 0 ? moveDistance : 0;
    AttackInfo info = newAttackInfo(&attacker->combatant, &defender->combatant, charge, shooting,
                                    attacker->combatant.position, defender->combatant.position);
    Range rng = calculateDmgRange(info, cfg);
    int dealt = 0;
    if (rng.max > 0) {
      dealt = actualDamage(r, rng, attacker->combatant.count());
      if (dealt < 1) dealt = 1;
    }
    if (shooting) attacker->combatant.bonuses->shotsUsed++;
    if (dealt <= 0) break;
    int before = defender->combatant.count();
    int applied = defender->combatant.damage(dealt);
    if (log) {
      log->onDamage(roundNo, shooting ? "shot" : "melee", attacker->combatant.creature->name,
                    attacker->combatant.side, defender->combatant.creature->name, defender->combatant.side,
                    rng.min, rng.max, applied, defender->combatant.count(),
                    defender->combatant.availableHealth(), before - defender->combatant.count());
    }
    if (!shooting && i == 0 && defender->alive() && defender->combatant.ableToRetaliate() &&
        !attacker->combatant.bonuses->blocksRetaliation) {
      AttackInfo rinfo = newAttackInfo(&defender->combatant, &attacker->combatant, 0, false,
                                       defender->combatant.position, attacker->combatant.position);
      Range rr = calculateDmgRange(rinfo, cfg);
      int rdealt = 0;
      if (rr.max > 0) {
        rdealt = actualDamage(r, rr, defender->combatant.count());
        if (rdealt < 1) rdealt = 1;
      }
      defender->combatant.useRetaliation();
      if (rdealt > 0 && attacker->alive()) {
        int abefore = attacker->combatant.count();
        int rapplied = attacker->combatant.damage(rdealt);
        if (log) {
          log->onDamage(roundNo, "retaliation", defender->combatant.creature->name,
                        defender->combatant.side, attacker->combatant.creature->name, attacker->combatant.side,
                        rr.min, rr.max, rapplied, attacker->combatant.count(),
                        attacker->combatant.availableHealth(), abefore - attacker->combatant.count());
        }
      }
    }
  }
}

bool Battle::cast(Side side, const std::string& spell, const std::string& mastery, Stack* target,
                  std::string* err) {
  const Hero* h = heroes[side];
  if (!h) {
    if (err) *err = "cast: side has no hero";
    return false;
  }
  if (options.castsPerRound <= 0) {
    if (err) *err = "cast: casting is disabled (casts_per_round=0)";
    return false;
  }
  if (casts[side] >= options.castsPerRound) {
    if (err) *err = "cast: casts_per_round limit reached";
    return false;
  }
  const int* valPtr = spellBonus(spell, mastery);
  bool knownSpell = spell == "haste" || spell == "slow" || spell == "bless" || spell == "curse" ||
                    spell == "shield" || spell == "airShield" || spell == "slayer";
  if (!knownSpell) {
    if (err) *err = "cast: unknown spell " + spell;
    return false;
  }
  if (!valPtr || mastery.empty()) {
    if (err) *err = "cast: unknown mastery " + mastery;
    return false;
  }
  int val = *valPtr;
  int cost = spellManaCost(spell);
  if (mana[side] < cost) {
    if (err) *err = "cast: not enough mana";
    return false;
  }
  std::vector<Stack*> targets;
  for (Stack* s : aliveStacks(nullptr)) {
    if (target != nullptr) {
      if (s == target) targets.push_back(s);
      continue;
    }
    if (s->combatant.side == side) targets.push_back(s);
  }
  if (targets.empty()) {
    if (err) *err = "cast: no target";
    return false;
  }
  mana[side] -= cost;
  casts[side]++;
  for (Stack* st : targets) {
    BonusBag* b = st->combatant.bonuses;
    if (spell == "haste") {
      if (b->slowPercent == 0) b->stacksSpeed += val;
    } else if (spell == "slow") {
      if (b->stacksSpeed == 0) b->slowPercent = val;
    } else if (spell == "bless") {
      b->alwaysMaxDamage += val;
      b->alwaysMaxPresent = true;
    } else if (spell == "curse") {
      b->alwaysMinDamage += val;
      b->alwaysMinPresent = true;
    } else if (spell == "shield") {
      b->generalDamageReductionMelee += val;
    } else if (spell == "airShield") {
      b->generalDamageReductionRanged += val;
    } else if (spell == "slayer") {
      b->slayerLevel = val;
    }
  }
  if (log) log->onCast(round, side, spell, mastery, cost, mana[side]);
  return true;
}

std::vector<Stack*> Battle::turnOrder() const {
  std::vector<Stack*> living;
  for (Stack* s : stacks) {
    if (s->alive()) living.push_back(s);
  }
  for (size_t i = 1; i < living.size(); i++) {
    for (size_t j = i; j > 0; j--) {
      Stack* a = living[j - 1];
      Stack* c = living[j];
      int sa = a->speedVal(), sc = c->speedVal();
      bool swap = sc > sa || (sc == sa && c->combatant.side < a->combatant.side) ||
                  (sc == sa && c->combatant.side == a->combatant.side && c->slot < a->slot);
      if (swap) {
        living[j - 1] = c;
        living[j] = a;
      } else {
        break;
      }
    }
  }
  return living;
}

bool Battle::act(Stack* stack, const Action& a, int roundNo, std::string* err) {
  if (a.type == "shoot") {
    if (log) log->onTurn(roundNo, stack->combatant.creature->name, stack->combatant.side, stack->slot, "shoot",
                         a.target->combatant.creature->name);
    resolveAttack(stack, a.target, true, 0, nullptr, roundNo);
  } else if (a.type == "melee") {
    int oldPos = stack->combatant.position;
    int targetPos = a.pos;
    if (log) {
      log->onTurn(roundNo, stack->combatant.creature->name, stack->combatant.side, stack->slot, "melee",
                  a.target->combatant.creature->name);
      log->onMove(roundNo, stack->combatant.creature->name, stack->combatant.side, stack->slot, oldPos, targetPos,
                  a.moveDistance);
    }
    // Go's Act("melee") passes &a.Pos as fromPos (the attacker ends on the
    // chosen attack hex), while the log event's From is the old position.
    resolveAttack(stack, a.target, false, a.moveDistance, &targetPos, roundNo);
  } else if (a.type == "move") {
    int from = stack->combatant.position;
    stack->combatant.position = a.pos;
    if (log) log->onMove(roundNo, stack->combatant.creature->name, stack->combatant.side, stack->slot, from, a.pos,
                         a.distance);
  } else if (a.type == "defend") {
    stack->applyDefend();
    if (log) log->onDefend(roundNo, stack->combatant.creature->name, stack->combatant.side, stack->slot);
  } else if (a.type == "wait") {
    if (log) log->onWait(roundNo, stack->combatant.creature->name, stack->combatant.side, stack->slot);
  } else if (a.type == "cast") {
    return cast(a.side, a.spell, a.mastery, a.castTarget, err);
  } else if (a.type == "none") {
    return true;
  } else {
    if (err) *err = "unknown action type " + a.type;
    return false;
  }
  return true;
}

std::vector<StackSummary> Battle::stackSummary(Side side) const {
  std::vector<StackSummary> out;
  for (Stack* s : stacks) {
    if (s->combatant.side != side) continue;
    StackSummary ss;
    ss.id = s->combatant.creature->id;
    ss.name = s->combatant.creature->name;
    ss.qty = s->combatant.count();
    ss.hp = s->combatant.availableHealth();
    ss.pos = s->combatant.position;
    out.push_back(ss);
  }
  return out;
}

int Battle::aliveCount(Side side) const {
  int n = 0;
  for (Stack* s : stacks) {
    if (s->combatant.side == side && s->alive()) n += s->combatant.count();
  }
  return n;
}

bool Battle::castDone(const std::string& key) const {
  auto it = policyState.find(key);
  return it != policyState.end() && it->second;
}

void Battle::markCast(const std::string& key) { policyState[key] = true; }

namespace {
constexpr double kIneffectiveScore = -100000000.0;

std::string castKey(const CastRule& r) {
  return r.spell + "|" + r.mastery + "|" + itoa(r.side) + "|" + itoa(r.round) + "|" + itoa(r.target);
}
}  // namespace

double Battle::evaluateAttack(Stack* stack, Stack* target, bool shooting, int pos, int moveDistance,
                              int* dealtOut) const {
  int attPos = pos;
  if (attPos == kInvalid) attPos = stack->combatant.position;
  AttackInfo info = newAttackInfo(&stack->combatant, &target->combatant, moveDistance, shooting, attPos,
                                  target->combatant.position);
  Range rng = calculateDmgRange(info, cfg);
  int dealt = 0;
  if (rng.max > 0) {
    dealt = (rng.min + rng.max) / 2;
    if (dealt < 1) dealt = 1;
  }
  if (dealt > target->combatant.availableHealth()) dealt = target->combatant.availableHealth();
  if (dealtOut) *dealtOut = dealt;
  int total = stack->combatant.totalAttacks(shooting);
  double defenderReduce = 0.0, attackerReduce = 0.0;
  // clone state proxies
  struct Proxy {
    Combatant c;
    BonusBag bagCopy;
    int retaliationsLeft;
    bool alive() const { return c.totalHP > 0; }
    void useRetaliation() {
      if (retaliationsLeft > 0) retaliationsLeft--;
    }
    int availableHealth() const { return c.totalHP < 0 ? 0 : c.totalHP; }
    int damage(int amount) {
      if (amount <= 0) return 0;
      int applied = amount;
      if (applied > c.totalHP) applied = c.totalHP;
      c.totalHP -= applied;
      return applied;
    }
    bool ableToRetaliate() const {
      if (!alive() || c.bonuses->noRetaliation) return false;
      if (c.bonuses->unlimitedRetaliations || retaliationsLeft < 0) return true;
      return retaliationsLeft > 0;
    }
    Combatant* asCombatant() {
      c.retaliationsLeft = c.bonuses->unlimitedRetaliations || retaliationsLeft < 0 ? -1 : retaliationsLeft;
      return &c;
    }
  };
  auto cloneProxy = [&](Proxy& p, const Stack* src) {
    p.c = src->combatant;
    p.bagCopy = *src->combatant.bonuses;
    p.retaliationsLeft = src->combatant.retaliationsLeft;
    p.c.bonuses = &p.bagCopy;
  };
  Proxy dState = Proxy();
  Proxy aState = Proxy();
  cloneProxy(dState, target);
  cloneProxy(aState, stack);
  int remaining = dealt;
  for (int i = 0; i < total; i++) {
    if (!aState.alive() || !dState.alive()) break;
    defenderReduce += calculateDamageReduce(stack, target, dealt);
    dState.damage(dealt);
    if (!shooting && i == 0 && dState.ableToRetaliate() && !stack->combatant.bonuses->blocksRetaliation &&
        aState.alive()) {
      AttackInfo rinfo = newAttackInfo(&target->combatant, &stack->combatant, 0, false,
                                       target->combatant.position, attPos);
      Range rr = calculateDmgRange(rinfo, cfg);
      int rdealt = 0;
      if (rr.max > 0) {
        rdealt = (rr.min + rr.max) / 2;
        if (rdealt < 1) rdealt = 1;
      }
      if (rdealt > aState.availableHealth()) rdealt = aState.availableHealth();
      attackerReduce += calculateDamageReduce(target, stack, rdealt);
      aState.damage(rdealt);
      dState.useRetaliation();
    }
  }
  (void)remaining;
  return defenderReduce - attackerReduce;
}

Action Battle::choose(Stack* stack) {
  // cast wrapper first
  if (!options.castRules.empty()) {
    for (const auto& r : options.castRules) {
      if (r.side != stack->combatant.side || r.round != round) continue;
      if (casts[r.side] >= options.castsPerRound) continue;
      std::string key = castKey(r) + "|" + itoa(round);
      if (castDone(key)) continue;
      Stack* targetPtr = nullptr;
      if (r.target >= 0) {
        for (Stack* s : aliveStacks(nullptr)) {
          if (s->combatant.side != r.side && s->slot == r.target) targetPtr = s;
        }
      } else if (r.target < -1) {
        int slot = -2 - r.target;
        for (Stack* s : aliveStacks(nullptr)) {
          if (s->combatant.side == r.side && s->slot == slot) targetPtr = s;
        }
      }
      if (r.target >= 0 && targetPtr == nullptr) continue;
      if (r.target < -1 && targetPtr == nullptr) continue;
      if (heroes[r.side] == nullptr || mana[r.side] < spellManaCost(r.spell)) continue;
      markCast(key);
      Action a;
      a.type = "cast";
      a.side = r.side;
      a.spell = r.spell;
      a.mastery = r.mastery;
      a.castTarget = targetPtr;
      return a;
    }
  }
  // GreedyPolicy
  std::vector<Stack*> enemies;
  for (Stack* s : aliveStacks(nullptr)) {
    if (s->combatant.side != stack->combatant.side) enemies.push_back(s);
  }
  if (enemies.empty()) {
    Action a;
    a.type = "none";
    return a;
  }
  bool hasBest = false;
  double bestVal = 0.0;
  Action best;

  if (canShoot(stack)) {
    for (Stack* tgt : enemies) {
      if (!canShootTarget(stack, tgt)) continue;
      int dealt = 0;
      double val = evaluateAttack(stack, tgt, true, kInvalid, 0, &dealt);
      if (!hasBest || val > bestVal) {
        hasBest = true;
        bestVal = val;
        best = Action();
        best.type = "shoot";
        best.target = tgt;
      }
    }
  }

  std::vector<int> dist, avail;
  reachableHexes(stack, dist, avail);
  bool hasMelee = false;
  double meleeVal = 0.0;
  Action melee;
  for (Stack* tgt : enemies) {
    for (int hx : avail) {
      if (!meleeFrom(stack, hx, tgt)) continue;
      int md = 0;
      if (hx != stack->combatant.position && dist[static_cast<size_t>(hx)] < kInfiniteDist) {
        md = dist[static_cast<size_t>(hx)];
      }
      int dealt = 0;
      double val = evaluateAttack(stack, tgt, false, hx, md, &dealt);
      bool better = !hasMelee;
      if (hasMelee) {
        better = val > meleeVal + 1e-9 || (std::fabs(val - meleeVal) <= 1e-9 && md < melee.moveDistance);
      }
      if (better) {
        hasMelee = true;
        meleeVal = val;
        melee = Action();
        melee.type = "melee";
        melee.target = tgt;
        melee.pos = hx;
        melee.moveDistance = md;
      }
    }
  }
  if (hasMelee && (!hasBest || meleeVal > bestVal)) {
    hasBest = true;
    bestVal = meleeVal;
    best = melee;
  } else if (hasMelee && hasBest && std::fabs(meleeVal - bestVal) < 1e-9 && melee.moveDistance == 0 &&
             best.type != "melee") {
    hasBest = true;
    bestVal = meleeVal;
    best = melee;
  }

  if (hasBest && bestVal > kIneffectiveScore) return best;

  if (!avail.empty()) {
    Stack* nearest = nullptr;
    int nearDist = std::numeric_limits<int>::max();
    for (Stack* e : enemies) {
      int d = field->distance(stack->combatant.position, e->combatant.position);
      if (d < nearDist) {
        nearDist = d;
        nearest = e;
      }
    }
    if (nearest != nullptr) {
      std::vector<int> tgtHexes;
      for (int hx : nearest->combatant.hexes(nearest->combatant.position)) {
        if (field->valid(hx)) tgtHexes.push_back(hx);
      }
      bool hasBH = false;
      int bestHex = kInvalid, bestD = 0;
      for (int hx : avail) {
        int d = 999;
        if (!tgtHexes.empty()) {
          d = std::numeric_limits<int>::max();
          for (int th : tgtHexes) {
            int dd = field->distance(hx, th);
            if (dd < d) d = dd;
          }
        }
        if (!hasBH || d < bestD) {
          hasBH = true;
          bestD = d;
          bestHex = hx;
        }
      }
      int curD = 999;
      if (!tgtHexes.empty()) {
        curD = std::numeric_limits<int>::max();
        for (int th : tgtHexes) {
          int dd = field->distance(stack->combatant.position, th);
          if (dd < curD) curD = dd;
        }
      }
      if (hasBH && bestHex != stack->combatant.position && bestD < curD) {
        Action a;
        a.type = "move";
        a.pos = bestHex;
        a.distance = bestD;
        return a;
      }
    }
  }
  Action a;
  a.type = stack->combatant.waited ? "defend" : "wait";
  return a;
}

Result Battle::run() {
  Side att = kSideA, def = kSideB;
  round = 0;
  for (;;) {
    if (!(round < maxRounds && !aliveStacks(&att).empty() && !aliveStacks(&def).empty())) break;
    round++;
    for (Stack* s : stacks) s->combatant.resetRound();
    casts[0] = casts[1] = 0;
    std::vector<Stack*> waiting;
    std::vector<Stack*> queue = turnOrder();
    std::set<int> acted;
    std::string err;
    while (!queue.empty() && !aliveStacks(&att).empty() && !aliveStacks(&def).empty()) {
      Stack* stack = queue.front();
      queue.erase(queue.begin());
      if (!stack->alive() || acted.count(stack->combatant.unitID)) continue;
      stack->clearDefend();
      Action a = choose(stack);
      for (int tries = 0; a.type == "cast" && tries < 8; tries++) {
        if (!act(stack, a, round, &err)) {
          if (log) log->onResult(round, "", 0, 0);
          return finish();
        }
        a = choose(stack);
      }
      if (a.type == "wait" && stack->combatant.waited) {
        a = Action();
        a.type = "defend";
      }
      if (!act(stack, a, round, &err)) {
        if (log) log->onResult(round, "", 0, 0);
        return finish();
      }
      if (a.type == "wait") {
        stack->combatant.waited = true;
        waiting.push_back(stack);
      } else {
        acted.insert(stack->combatant.unitID);
      }
      if (queue.empty() && !waiting.empty()) {
        queue = waiting;
        waiting.clear();
      }
    }
  }
  return finish();
}

Result Battle::finish() {
  int a = aliveCount(kSideA), bb = aliveCount(kSideB);
  Result res;
  res.rounds = round;
  res.aliveA = a;
  res.aliveB = bb;
  res.stacksA = stackSummary(kSideA);
  res.stacksB = stackSummary(kSideB);
  if (a > 0 && bb == 0) {
    res.winner = "A";
  } else if (bb > 0 && a == 0) {
    res.winner = "B";
  } else if (a == 0 && bb == 0) {
    res.winner = "draw";
    res.reason = "mutual";
  } else if (round >= maxRounds) {
    res.winner = "draw";
    res.reason = "max_rounds";
  } else {
    res.winner = "draw";
  }
  if (log) log->onResult(round, res.winner, a, bb);
  return res;
}

}  // namespace vcqb
