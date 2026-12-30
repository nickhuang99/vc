<!-- doc-class: historical -->
# VC C1：Quick Battle 核心 C++ 化（clean-room C++17，完整 T2 规格）

> 任务行 `01a2c692-46a0-71cb-9be8-70a1d61e2f62`（VC C1）。基线 `236738e`（T5 种子 `07891f5` 之上）。
> 本文件是 C1 的交付记录：做了什么、怎么验、数字是多少、还差什么。

## 1. 结果一句话

`cpp/` 从 T5 的「伤害 11+11 + 8/15 阵型种子」扩为**完整 T2 规格 C++ 实现**：
8 个场景 + 4 个新增场景（施法 / 满编阵型 / 超时平局 / no_edge_fix 复合）× 4 种子 =
**48/48 结果文档逐项一致，且 48/48 完整 JSONL 事件流逐字节一致**（与 Go `internal/qb`
同场景同种子），selftest **36 checks 0 failed**，`go test ./...` 全绿，双编译台账
（g++ vs ftlc，c++17/20/23）本次追加 **3 新行**（`cpp/dual/events_main.cpp` × 3 std）、
全库 **27 数据行：24 MATCH / 3 DIFF_RUN（全部是已知的 `__cplusplus` 打印，单列）**（见 §5）。

## 2. 本次新增/改动的文件

| 路径 | 改动 |
|---|---|
| `cpp/include/vcqb/battle.hpp` | 新增 `Event` 结构（与 Go `qb.Event` 同字段同顺序、同 omitempty 语义）、`Battle::events` / `emit()` / `snapshotEvent()` / `eventsJsonl()` |
| `cpp/src/battle.cpp` | 全事件流落地：`battle_start` / `snapshot`（start + 每回合）/ `round_start` / `turn` / `move` / `wait` / `defend` / `melee` / `shot` / `retaliation` / `cast` / `round_end` / `result`；`factors` 明细（11+11 因子名与值、`attack_total`/`defense_total`/`base_min`/`base_max`）；`goFloat` 最短往返浮点打印（对齐 Go `encoding/json`）；`specOptions` 缺 `sideA`/`sideB` 键显式报错（与 Go 一致） |
| `cpp/src/vcqb_cli.cpp` | `--events` 输出完整 JSONL 事件流（与 `go run ./cmd/vcqb --events` 逐字节可比）；新增 `--report PATH`；修 `winner=%s%s` printf 临时对象 `.c_str()` 生命周期 |
| `cpp/src/selftest_main.cpp` | 新增 `testSpecAndJson()`：未知字段 / 8 栈 / 空边 / 非法阵型 / 负种子 / 未知法术 拒绝，`side_a`/`side_b` 别名接受，JSON 嵌套与 `\uXXXX` 解码（+11 checks，共 36） |
| `cpp/dual/events_main.cpp` | 新双编译 driver：4 个内联场景跑完整事件流并打 FNV-1a 哈希，供 g++/ftlc 比较 |
| `cpp/run.sh` | parity 扩到 **12 场景 × 4 种子 = 48 组**，同时比结果文档与完整 JSONL 事件流 md5；台账 driver 表加 `dual/events_main.cpp` |
| `testdata/scenarios/scen_xcast.json` | 新场景：`casts_per_round=1` + 8 条 `cast_rules`（bless/curse/shield/slow/airShield/bless·expert/basic 混合，敌我双方，含 own-slot 目标 `-1`/`-2`），`trace:true` |
| `testdata/scenarios/scen_xform.json` | 新场景：双方 7 栈满编（含双格 35/41/137/67 等）、`formationA/B="tight"`、`trace:true` → 15 格上限与紧凑形 |
| `testdata/scenarios/scen_xtimeout.json` | 新场景：`max_rounds=1` → 胜负判定 `draw (max_rounds)` |
| `testdata/scenarios/scen_xedge.json` | 新场景：`no_edge_fix=true` + 双方英雄/技能/神器/开局法术 + tight/loose 混合 → 与 Go 的 gohe 兼容口径一致 |
| `devdoc/dual-compile-ledger.tsv` | 本次重跑：原有 24 行逐字段不变（同 driver 同 std 重跑），新增 `cpp/dual/events_main.cpp` 3 行 = **27 数据行**（24 MATCH / 3 DIFF_RUN） |

## 3. 覆盖对照（T2 规格 → C++ 实现）

| T2 规格节 | C++ 落点 | 证据 |
|---|---|---|
| §2 场景 JSON（顶层字段、`side_a` 别名、拒未知字段、hero 校验、法术校验） | `parseSpec` / `specOptions` (`cpp/src/battle.cpp`) | selftest `testSpecAndJson` 11 checks；4 个新场景实跑 |
| §3 回合状态（重置、行动顺序 speed→side→slot、快照 schema、首兵血量） | `run()` / `turnOrder()` / `snapshotEvent()` | 48/48 事件流逐字节（含 `snapshot` 事件 `start`+round） |
| §4 行动 `move` / `attack(melee)` / `wait` / `defend` / `shoot` / `cast` | `Battle::act` / `resolveAttack` / `cast` | 事件统计（12 场景 seed=1）：move 34, melee 123, shot 52, retaliation 76, cast 7, turn 164, snapshot 29 |
| §5 伤害公式边界 11+11 因子 + 随机/反击/多击/开局法术 | `cpp/src/damage.cpp`（T5 已有）+ 本次 `factors` 事件 | selftest 公式两例 97..292 / 129..194；48/48 含 `factors` 全字段事件相同 |
| §6 胜负判定（A/B/draw mutual/draw max_rounds） | `Battle::finish()` | `scen_xtimeout` → `draw (max_rounds)`；全部 12 场景 `result` 事件一致 |
| §11/阵型裁定（英雄 1 格 + ≤7 栈、双格 2 格、8/15 上限、行军队形、相邻/swap） | `cpp/src/formation.cpp`（T5 已有）+ `scen_xform` 满编 | selftest 8/15 格、8 栈拒、swap、战略→hex 映射 |
| 事件/战报输出 | `Battle::eventsJsonl` + `--events` / `--json` / `--report` | 48/48 JSONL md5 一致 |

## 4. 验证命令与原始输出

```
$ ./cpp/run.sh test
[cpp/run.sh] g++ -std=c++17 build (zero third-party deps)
[cpp/run.sh] self-test (pinned formula + formation contracts)
selftest: 36 checks, 0 failed
[cpp/run.sh] Go-vs-C++ parity check across scenarios x seeds (result doc + full JSONL event stream)
[cpp/run.sh] parity: 48/48 identical (scenarios: pike angel archer complex dragon halberd hero spell xcast xform xtimeout xedge; seeds: 0 1 42 424242)
[cpp/run.sh] events: 48/48 identical JSONL streams

$ go test ./...
ok  	vc/internal/battle	...
ok  	vc/internal/h3res/def	...
ok  	vc/internal/h3res/lod	...
ok  	vc/internal/h3res/pal	...
ok  	vc/internal/h3res/pcx	...
ok  	vc/internal/qb	...
ok  	vc/internal/render	...
ok  	vc/internal/scene	...
```

Go 侧 `internal/qb` **一行未改**（`git diff 236738e..HEAD -- internal/` 为空）。
clean-room：C++ 只 include 标准库 + 自有头；无第三方依赖；未引 VCMI GPL。

## 5. 双编译台账（g++ vs ftlc，c++17 / c++20 / c++23）

`DUAL_QUIET=1 ALLOW_KNOWN_FTLC_DIFF=1 ./cpp/run.sh ledger` 重跑（后台 job 约 5 分钟），
`devdoc/dual-compile-ledger.tsv` 共 **27 数据行 + 表头 = 28 行**：

- **24 MATCH**：8 个 driver × 3 std（`hex/creature/damage/formation/battle/events/vcqb_cli/selftest_main`）
  加 `dual_compile_driver.cpp` 之外的全部编译单元，gcc_rc=0 / gcc_run_rc=0 / ftlc_rc=0 / ftlc_run_rc=0，
  且两边**运行输出 md5 逐字节相同**（含新增 `events_main.cpp`：4 个内联场景的完整 JSONL 事件流 FNV-1a 哈希相同）。
- **3 DIFF_RUN（已知，单列）**：`cpp/dual/dual_compile_driver.cpp` × c++17/20/23 —— 该 driver 只打印
  `__cplusplus`；g++ 输出 201703 / 202002 / 202100，ftlc 0.5.5 恒输出 202302。这是 FTLC 的文档化设计
  （`ftlc docs/differences.md`：-std=c++ < c++26 都按 C++23 编），**不是 VC 代码缺陷**，
  按 T5 口径记 DIFF_RUN + note 列并交 HP C++ Agent 走既有 FTLC issue 流程。
- 与重跑前比对：原有 24 行 `(file, std, gcc_rc, gcc_run_rc, ftlc_rc, ftlc_run_rc, verdict)` 逐字段不变，
  唯一新增是 `cpp/dual/events_main.cpp` 的 3 行 MATCH。

## 6. 未决 / 如实记录

- 战场几何只支持 17×11 默认（非默认在 `specOptions` 显式报错，不静默近似）。
- `--events` 是唯一事件流输出；Go 侧 `cmd/vcqb` 的人类可读逐步战报文本格式未复刻（结果 + JSONL 已逐字节一致）。
- **与 Go 的一处行为差异已对齐**：`specOptions` 缺 `sideA`/`sideB` 键在网络版原本会空指针后置判断，本次改为显式 `hasSideA/hasSideB` 报错，与 Go `ParseSpec/Options` 行为相同。
- 旧台账里 T5 的 24 行是「重写」还是「追加」：本次 `run.sh ledger` 的行为是**整体重写** `devdoc/dual-compile-ledger.tsv`（先写 header 再写 30 行），所以 T5 的 24 行在本次重跑中**被新结果覆盖**（同一批 driver 的新一轮、含新增 `events_main.cpp`）。若要保留历史两份，可把旧文件另存为 `devdoc/dual-compile-ledger-t5.tsv`（未做，避免动 T5 归档）。
