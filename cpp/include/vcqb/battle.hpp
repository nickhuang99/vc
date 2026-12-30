// vcqb/battle.hpp — Quick Battle core: scenario spec, battle state, greedy
// policy, scripted casts and the round loop (clean-room port of VC internal/qb).
#ifndef VCQB_BATTLE_HPP
#define VCQB_BATTLE_HPP

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "vcqb/creature.hpp"
#include "vcqb/damage.hpp"
#include "vcqb/hex.hpp"

namespace vcqb {

struct SideSlot {
  std::string creature;
  int qty = 0;
};

struct CastRule {
  Side side = kSideA;
  int round = 0;
  std::string spell, mastery;
  int target = 0;
};

struct Options {
  std::vector<SideSlot> sideA, sideB;
  const Hero* heroA = nullptr;
  const Hero* heroB = nullptr;
  std::map<std::string, std::string> spellsA, spellsB;
  std::string formationA = "loose", formationB = "loose";
  int maxRounds = 100;
  const Field* field = nullptr;
  std::vector<int> obstacles;
  bool trace = false;
  uint64_t seed = 0;
  bool edgeFix = true;
  std::vector<CastRule> castRules;
  int castsPerRound = 0;
  bool hasStartMana = false;
  int startMana[2] = {0, 0};
};

struct Spec {
  bool hasSideA = false, hasSideB = false;
  std::vector<SideSlot> sideA, sideB;
  Hero heroA, heroB;
  bool hasHeroA = false, hasHeroB = false;
  std::map<std::string, std::string> spellsA, spellsB;
  bool hasSpellsA = false, hasSpellsB = false;
  std::string formationA, formationB;
  int maxRounds = 0;
  int width = 0, height = 0;
  bool trace = false;
  long long seed = 0;
  std::vector<CastRule> castRules;
  int castsPerRound = 0;
  bool noEdgeFix = false;
};

// parseSpec decodes a scenario JSON document and refuses unknown fields.
Spec parseSpec(const std::string& json);
Options specOptions(const Spec& s);

struct Stack {
  Combatant combatant;
  int slot = 0;
  int slowPercent = 0;
  const Hero* hero = nullptr;
  int speedVal() const;
  void applyDefend();
  void clearDefend();
  bool alive() const { return combatant.alive(); }
  // forwarding accessors matching the Go embedded Combatant
  const Creature* creature() const { return combatant.creature; }
  BonusBag* bonuses() const { return combatant.bonuses; }
  const Field& fieldRef() const { return combatant.fieldRef(); }
};

struct StackSummary {
  int id = 0;
  std::string name;
  int qty = 0;
  int hp = 0;
  int pos = 0;
};

struct Result {
  std::string winner;
  std::string reason;
  int rounds = 0;
  int aliveA = 0;
  int aliveB = 0;
  std::vector<StackSummary> stacksA, stacksB;
  std::string goheWinner() const {
    if (reason == "mutual") return "mutual";
    if (reason == "max_rounds") return "timeout";
    return winner;
  }
};

struct Action {
  std::string type;  // shoot|melee|move|wait|defend|cast|none
  Stack* target = nullptr;
  int pos = kInvalid;
  int moveDistance = 0;
  int distance = 0;
  Side side = kSideA;
  std::string spell, mastery;
  Stack* castTarget = nullptr;
};

// Event is one JSONL record, same field order and omitempty semantics as the
// Go internal/qb Event (VC spec §4 event log).
struct Event {
  int seq = 0;
  int round = 0;
  std::string type;
  std::string attacker;
  int attackerSide = 0;
  bool hasAttackerSide = false;
  std::string defender;
  int defenderSide = 0;
  bool hasDefenderSide = false;
  int strike = 0;
  int damageMin = 0, damageMax = 0, damage = 0;
  int defenderLeft = 0, defenderHPLeft = 0, killed = 0;
  bool hasDamage = false;  // damage_min..killed block
  bool hasFactors = false;
  double attackTotal = 0, defenseTotal = 0;
  int baseMin = 0, baseMax = 0;
  std::vector<std::pair<std::string, double>> attackFactors, defenseFactors;
  std::string unit;
  int side = 0;
  int slot = 0;
  bool hasSide = false, hasSlot = false;
  std::string action;
  int from = 0, to = 0, distance = 0;
  bool hasFrom = false, hasTo = false, hasDistance = false;
  std::string target;
  std::string spell, mastery;
  int manaCost = 0, manaLeft = 0;
  bool hasManaCost = false, hasManaLeft = false;
  std::string targetStack;
  int targetHex = 0;
  bool hasTargetHex = false;
  std::string effectsApplied;
  std::string phase;
  int snapAliveA = 0, snapAliveB = 0, totalHPA = 0, totalHPB = 0;
  bool hasSnap = false;
  struct SnapStack {
    std::string side;
    int slot = 0;
    std::string name;
    int qty = 0, hp = 0, maxHP = 0, pos = 0, firstHP = 0;
  };
  std::vector<SnapStack> snapStacks;
  std::string winner;
  int resRounds = 0, resAliveA = 0, resAliveB = 0;
  bool hasResult = false;
  std::vector<StackSummary> resStacksA, resStacksB;
};

// EventSink receives the damage-relevant events (nil = discard).
struct EventSink {
  virtual ~EventSink() = default;
  virtual void onDamage(int round, const std::string& type, const std::string& attacker, int attackerSide,
                        const std::string& defender, int defenderSide, int damageMin, int damageMax, int damage,
                        int defenderLeft, int defenderHPLeft, int killed) = 0;
  virtual void onTurn(int round, const std::string& unit, int side, int slot, const std::string& action,
                      const std::string& target) {
    (void)round; (void)unit; (void)side; (void)slot; (void)action; (void)target;
  }
  virtual void onMove(int round, const std::string& unit, int side, int slot, int from, int to, int distance) {
    (void)round; (void)unit; (void)side; (void)slot; (void)from; (void)to; (void)distance;
  }
  virtual void onDefend(int round, const std::string& unit, int side, int slot) {
    (void)round; (void)unit; (void)side; (void)slot;
  }
  virtual void onWait(int round, const std::string& unit, int side, int slot) {
    (void)round; (void)unit; (void)side; (void)slot;
  }
  virtual void onCast(int round, int side, const std::string& spell, const std::string& mastery, int manaCost,
                      int manaLeft) {
    (void)round; (void)side; (void)spell; (void)mastery; (void)manaCost; (void)manaLeft;
  }
  virtual void onResult(int round, const std::string& winner, int aliveA, int aliveB) {
    (void)round; (void)winner; (void)aliveA; (void)aliveB;
  }
};

class Battle {
 public:
  Config cfg;
  const Field* field = nullptr;
  std::vector<int> obstacles;
  int maxRounds = 100;
  std::vector<std::unique_ptr<Stack>> stackStore;
  std::vector<Stack*> stacks;
  int round = 0;
  bool trace = false;
  std::unique_ptr<Roller> rng;
  const Hero* heroes[2] = {nullptr, nullptr};
  int mana[2] = {0, 0};
  int casts[2] = {0, 0};
  Options options;
  EventSink* log = nullptr;
  std::vector<std::unique_ptr<BonusBag>> ownedBonuses;
  std::shared_ptr<Table> table;

  std::vector<Event> events;  // full JSONL event stream (Go internal/qb parity)
  void emit(const Event& ev);
  void snapshotEvent(const std::string& phase);
  std::string eventsJsonl() const;
  std::vector<Stack*> aliveStacks(const Side* side = nullptr) const;
  std::vector<int> hexesOccupied(const Stack* exclude) const;
  std::vector<Stack*> adjacency(Stack* s) const;
  bool canShoot(Stack* s) const;
  bool canShootTarget(Stack* s, Stack* target) const;
  void reachableHexes(Stack* s, std::vector<int>& dist, std::vector<int>& avail) const;
  bool meleeFrom(Stack* attacker, int pos, Stack* defender) const;
  double calculateDamageReduce(Stack* attacker, Stack* defender, int damageDealt) const;
  void resolveAttack(Stack* attacker, Stack* defender, bool shooting, int moveDistance, const int* fromPos,
                     int roundNo);
  bool cast(Side side, const std::string& spell, const std::string& mastery, Stack* target, std::string* err);
  std::vector<Stack*> turnOrder() const;
  bool act(Stack* stack, const Action& a, int roundNo, std::string* err);
  std::vector<StackSummary> stackSummary(Side side) const;
  int aliveCount(Side side) const;
  Result run();
  Result finish();
  Action choose(Stack* stack);  // policy (greedy + cast wrapper)
  double evaluateAttack(Stack* stack, Stack* target, bool shooting, int pos, int moveDistance, int* dealtOut) const;

 private:
  std::map<std::string, bool> policyState;
  bool castDone(const std::string& key) const;
  void markCast(const std::string& key);
};

// New builds a battle from options. table must outlive the battle.
std::unique_ptr<Battle> newBattle(const Options& opts, std::shared_ptr<Table> table, EventSink* log,
                                  std::string* err);

}  // namespace vcqb

#endif  // VCQB_BATTLE_HPP
