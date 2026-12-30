# cpp/ — clean-room C++ Quick Battle 子模块（VC T5）

零第三方依赖的 C++17 子模块：把 `internal/qb`（Go，T3 交付）的 **Quick Battle
伤害公式（11+11 因子）** 与 **8/15 阵型规则** 逐条复刻，同场景同种子同结果。

- **clean-room**：只用 C++ 标准库（`<string>` `<vector>` `<map>` `<optional>` `<cmath>` `<algorithm>`）。
  不引 VCMI GPL、不引 gohe、不引任何第三方头文件。
- **不改 T3/T4 Go 行为**：Go 侧 `internal/qb` 一行未动；生物表共用 `internal/qb/creatures.json`
  （编译期 `-DVCQB_CREATURES_JSON=...` 指向它）。
- **双编译（FTLC）**：每个 `.cpp` 用 `/home/nick/opt/ftlc/dual-compile.sh` 做
  `g++ -std=c++XX -O0` vs `ftlc -std=c++XX -O0` 双编译 + 双运行比较，覆盖
  c++17 / c++20 / c++23，结果存档到 `devdoc/dual-compile-ledger.tsv`。

## vcres（C2）：h3res LOD/PAL/DEF/PCX + makeBFS clean-room C++

`cpp/include/vcres/` + `cpp/src/vcres_*.cpp`：只标准库（自写 SHA-256、自写 RFC1950/1951 inflate）的
h3res 解码器（与 Go `internal/h3res` 逐样本哈希一致）和 VCMI `makeBFS` 语义寻路。

```bash
./cpp/run.sh vcres   # 编译 vcres + selftest 84 checks + Go/C++ 43245 样本清单 diff + makeBFS 1500 case 对照
./cpp/run.sh all     # 以上 + 既有 QB parity + dual-compile ledger
```

- 环境变量：`VC_DATA_DIR`（原版 Data 目录，只读）、`VCMI_HARNESS`（VCMI 无头 makeBFS harness）、`VCMI_CASES`（默认 1500）。
- 详见 `devdoc/C2-h3res-cpp.md`。

## 一键复跑

```bash
./cpp/run.sh            # 编译 + 自测 + Go/C++ 对照 + 双编译 ledger
./cpp/run.sh test       # 只编译 + 自测 + 对照（快）
./cpp/run.sh ledger     # 只重跑双编译 ledger（需要 /home/nick/opt/ftlc/dual-compile.sh）
```

`build output` 落在 `${TMPDIR:-/tmp}/vcqb-cpp-build/`（不污染工作树）。

## 文件

| 路径 | 内容 |
|---|---|
| `include/vcqb/json.hpp` | 手写 JSON 读取（零依赖；对象/数组/字符串转义/\uXXXX/数字原文） |
| `include/vcqb/hex.hpp`, `src/hex.cpp` | 17×11 奇偶行六角格：邻居、距离、布局表、双格占地、边界修正、BFS 可达、近战判定 |
| `include/vcqb/creature.hpp`, `src/creature.cpp` | 生物表解析、`BonusBag`、英雄/法术加成、技能百分比表 |
| `include/vcqb/damage.hpp`, `src/damage.cpp` | 11 攻 + 11 防因子、`calculateDmgRange`、`actualDamage`（确定性/随机）、`SplitMix64` |
| `include/vcqb/formation.hpp`, `src/formation.cpp` | 8/15 格阵型（英雄 1 格 + ≤7 栈）、行列行军队形、相邻 swap、战略格→战场 hex 映射 |
| `include/vcqb/battle.hpp`, `src/battle.cpp` | 场景 Spec 解析（拒未知字段）、战场状态、greedy 策略、脚本化施法、回合循环、结算、完整 JSONL 事件流（`Event` / `eventsJsonl`） |
| `src/vcqb_cli.cpp` | 命令行入口：`vcqb_cli <scenario.json> [--json] [--seed N] [--events] [--report PATH] [--table PATH]` |
| `src/selftest_main.cpp` | 36 条断言（伤害公式两例、因子序、SplitMix64 可复现、8/15 阵型/swap/映射、spec 校验 11 条 + JSON 解码） |
| `dual/*.cpp` | 每个模块一个 `main`（hex / creature / damage / formation / battle / events）+ `dual_compile_driver.cpp`，供 `dual-compile.sh` 直接编译运行 |
| `run.sh` | 一键复跑脚本 |

## 对照（与 Go `internal/qb` 同场景同种子）

`./cpp/run.sh test` 会跑 12 个场景（8 个 T2 场景 + `xcast` 施法 / `xform` 满编 tight / `xtimeout` 超时 / `xedge` no_edge_fix+hero 复合）
× 4 个种子（0 / 1 / 42 / 424242）= 48 组，比较 `winner / rounds / aliveA / aliveB` 与逐栈 `(qty, hp, pos)`，
并且逐字节比较完整 JSONL 事件流（`--events`），全部一致。

```
[cpp/run.sh] self-test (pinned formula + formation contracts)
selftest: 36 checks, 0 failed
[cpp/run.sh] Go-vs-C++ parity check across scenarios x seeds (result doc + full JSONL event stream)
[cpp/run.sh] parity: 48/48 identical (scenarios: pike angel archer complex dragon halberd hero spell xcast xform xtimeout xedge; seeds: 0 1 42 424242)
[cpp/run.sh] events: 48/48 identical JSONL streams
```

自测里固定了两个手算例（`devdoc/quickbattle-spec.md` §5.3）：
Pikeman(100) vs Pikeman(100) → `97..292` avg `194`；Halberdier(100) vs Angel(10) → `129..194` avg `161`。

## 用法示例

```bash
g++ -std=c++17 -O2 -Icpp/include \
  -DVCQB_CREATURES_JSON="\"$PWD/internal/qb/creatures.json\"" \
  cpp/src/hex.cpp cpp/src/creature.cpp cpp/src/damage.cpp cpp/src/formation.cpp cpp/src/battle.cpp \
  cpp/src/vcqb_cli.cpp -o /tmp/vcqb_cli
/tmp/vcqb_cli --json testdata/scenarios/scen_pike.json
```

## 范围与已知差异

- 只支持 17×11 默认战场（非默认几何在 `specOptions` 里**显式报错**而不是静默近似）。
- `--events` 输出与 Go `cmd/vcqb --events` 同字段同顺序的完整 JSONL 事件流（`battle_start` / `snapshot` / `round_start` / `turn` / `move` / `wait` / `defend` / `melee` / `shot` / `retaliation` / `cast` / `round_end` / `result`，含 11+11 `factors` 明细）；parity 同时比结果文档与整条事件流。
- Go 侧人类可读逐步战报文本未复刻（`--json` / `--events` / `--report` 已有）。
- `gcc` 版本：`g++ (Ubuntu 12.3.0-1ubuntu1~22.04.5) 12.3.0`；`ftlc` 0.5.5（`/home/nick/opt/ftlc/current/ftlc`）。

## viewport（C3）：C++ 统一视窗渲染器

`cpp/include/vcres/viewport.hpp` + `cpp/src/vcres_viewport.cpp` + `cpp/src/vcres_viewport_main.cpp`：
用 C2 的 C++ h3res 解码器读 LOD/DEF，渲染统一视窗（战略=战术同窗口 20×12 格 × 32px），
整型 smoothstep 平滑 pan，英雄 1 格 + 7 兵（4 大 2 格 + 3 小 1 格 = 12/15 格）；
兵 sprite 按 frame 框有效像素中心对齐自己高亮格中心（禁 full-canvas bottom-centre），
英雄按原生比例缩放到有效高 26px（格高 32 → 81.25%）；写出 PNG 帧 + manifest + GIF；
落格断言（每帧每兵 + 英雄 centreIn=true）不通过 exit 1。

```bash
./cpp/run.sh viewport   # 编译 + 45 帧 + GIF + manifest 两次重跑比对 + 落格断言
```

- 环境变量：`VC_DATA_DIR`（原版 Data 目录，只读）、`VC_DEMO_SCENE`（默认 `scenes/unified-viewport-cpp-c3-424242.json`）、
  `VC_DEMO_FRAMES`（默认 45）、`VC_DEMO_OUT`（默认 `/tmp/vc-c3-demo`）。
- 交付：`devdoc/C3-demo-cpp.md`、`demo-cpp/`（4 关键帧 + GIF + manifest + assert.txt）。
