// vcqb_cli.cpp — VC Quick Battle C++ CLI (clean-room port of cmd/vcqb).
//
// Usage: vcqb_cli <scenario.json> [--table PATH | --embedded] [--seed N] [--json]
// Output: the result document as JSON (winner, rounds, aliveA, aliveB, stacksA, stacksB).
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "vcqb/battle.hpp"
#include "vcqb/creature.hpp"
#include "vcqb/json.hpp"

#ifndef VCQB_CREATURES_JSON
#define VCQB_CREATURES_JSON ""
#endif

using namespace vcqb;

static std::string readFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw std::runtime_error("cannot read " + path);
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

static void printJsonString(std::string& out, const std::string& s) {
  out.push_back('"');
  for (char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default: out.push_back(c);
    }
  }
  out.push_back('"');
}

static void printStacks(std::string& out, const std::vector<StackSummary>& v) {
  out += "[";
  for (size_t i = 0; i < v.size(); i++) {
    if (i) out += ", ";
    out += "{\"id\": " + std::to_string(v[i].id) + ", \"name\": ";
    printJsonString(out, v[i].name);
    out += ", \"qty\": " + std::to_string(v[i].qty) + ", \"hp\": " + std::to_string(v[i].hp) +
           ", \"pos\": " + std::to_string(v[i].pos) + "}";
  }
  out += "]";
}

struct TraceSink : EventSink {
  void onDamage(int round, const std::string& type, const std::string& attacker, int attackerSide,
                const std::string& defender, int defenderSide, int damageMin, int damageMax, int damage,
                int defenderLeft, int defenderHPLeft, int killed) override {
    std::printf("r%d %s %s(s%d)->%s(s%d) dmg=%d range=[%d,%d] left=%d hp=%d killed=%d\n", round, type.c_str(),
                attacker.c_str(), attackerSide, defender.c_str(), defenderSide, damage, damageMin, damageMax,
                defenderLeft, defenderHPLeft, killed);
  }
  void onMove(int round, const std::string& unit, int side, int slot, int from, int to, int distance) override {
    std::printf("r%d move %s(s%d#%d) %d->%d dist=%d\n", round, unit.c_str(), side, slot, from, to, distance);
  }
  void onCast(int round, int side, const std::string& spell, const std::string& mastery, int manaCost,
              int manaLeft) override {
    std::printf("r%d cast s%d %s/%s cost=%d mana=%d\n", round, side, spell.c_str(), mastery.c_str(), manaCost,
                manaLeft);
  }
};

int main(int argc, char** argv) {
  std::string scenario;
  std::string tablePath, seedStr;
  bool jsonOut = false;
  bool traceEvents = false;
  std::string reportPath;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--table" && i + 1 < argc) {
      tablePath = argv[++i];
    } else if (a == "--seed" && i + 1 < argc) {
      seedStr = argv[++i];
    } else if (a == "--json") {
      jsonOut = true;
    } else if (a == "--events") {
      traceEvents = true;
    } else if (a == "--report" && i + 1 < argc) {
      reportPath = argv[++i];
    } else if (scenario.empty() && !a.empty() && a[0] != '-') {
      scenario = a;
    }
  }
  if (scenario.empty()) {
    std::fprintf(stderr, "usage: vcqb_cli <scenario.json> [--table PATH] [--seed N] [--json]\n");
    return 2;
  }
  try {
    std::string tableSrc = tablePath.empty() ? readFile(VCQB_CREATURES_JSON) : readFile(tablePath);
    auto table = std::make_shared<Table>(parseTable(tableSrc));
    std::string specSrc = readFile(scenario);
    Spec spec = parseSpec(specSrc);
    if (!seedStr.empty()) {
      spec.seed = std::strtoll(seedStr.c_str(), nullptr, 10);
    }
    Options opts = specOptions(spec);
    std::string err;
    TraceSink sink;
    auto battle = newBattle(opts, table, nullptr, &err);
    if (!battle) throw std::runtime_error(err);
    Result res = battle->run();
    if (traceEvents) {
      std::cout << battle->eventsJsonl();
      return 0;
    }
    if (jsonOut) {
      std::string out = "{\"winner\": ";
      printJsonString(out, res.winner);
      out += ", \"rounds\": " + std::to_string(res.rounds) + ", \"aliveA\": " + std::to_string(res.aliveA) +
             ", \"aliveB\": " + std::to_string(res.aliveB) + ", \"stacksA\": ";
      printStacks(out, res.stacksA);
      out += ", \"stacksB\": ";
      printStacks(out, res.stacksB);
      out += "}\n";
      std::cout << out;
      if (!reportPath.empty()) {
        std::ofstream rf(reportPath, std::ios::binary);
        rf << out;
      }
    } else {
      std::string reasonSuffix = res.reason.empty() ? "" : (" (" + res.reason + ")");
      std::printf("winner=%s%s rounds=%d aliveA=%d aliveB=%d\n", res.winner.c_str(), reasonSuffix.c_str(),
                  res.rounds, res.aliveA, res.aliveB);
    }
  } catch (const std::exception& ex) {
    std::fprintf(stderr, "vcqb_cli: error: %s\n", ex.what());
    return 1;
  }
  return 0;
}
