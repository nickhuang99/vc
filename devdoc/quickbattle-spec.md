# Quick Battle 独立化规格（VC T2，clean-room）

> 状态：**规格草案 v1（T2 交付物）** · 2026-12-30 · 只写文档，不写实现代码；不复制、不导入 VCMI GPL 源码，VCMI 只作黑盒观测与 `文件:行号` 证据引用。
> 证据目录（本 run，不在本仓）：`/home/nick/.gopi/sessions/01a2c4a0-7f89-7b19-9265-4a30c60e02d1/t2-evidence/`。
> 复算命令见 §10；文中每个数字都可按 §10 重跑得到。

## 0. 基线（可复算）

| 项 | 值 | 来源 |
|---|---|---|
| VCMI 源码树（1.7.5） | `/tmp/vcmi_qb/vcmi-1.7.5-src`（`ChangeLog.md` 首节 `1.7.4 -> 1.7.5`；无 `.git`，拷贝树） | 实测 `head -3 /tmp/vcmi_qb/vcmi-1.7.5-src/ChangeLog.md` |
| VCMI 无头 harness（trace 版） | `/home/nick/.gopi/sessions/01a2bb7a-ff5a-741b-992c-18419f137171/harness/quickbattle_trace`，md5 `6bee19bf3d827b8814d5f21bc9a1d0df` | 实测 `md5sum` |
| VCMI 无头 harness（plain 版） | `/tmp/vcmi_qb/qb/quickbattle`（经 `/tmp/vcmi_qb/qb/run.sh` 调用），md5 `61327e8ba7daf047381c1b5e5b467397` | 实测 `md5sum`；与 `/home/nick/.gopi/sessions/01a2b7eb-d817-7de6-ba0c-6d0e1810dbbf/vcmi_quickbattle_bin` 同 md5 |
| gohe 参考实现 | `/home/nick/work/gohe`，HEAD `886a655b44c6d5e13c70649f7b18685e3c3c5148`，Go 1.24.0，零第三方依赖 | 实测 `git -C /home/nick/work/gohe rev-parse HEAD` |
| 兵种表 | `/home/nick/work/gohe/internal/battlesim/damage/creatures.json`，sha256 `3a9a35236d45016b43ace701b6bac8170ba89e47f9f91420ea9903edb29839a9`（与同目录 `.sha256` 一致） | 实测 `sha256sum` |
| 主对照场景 | `complex-demo.json`（md5 `d3813c591e8fc31bcdfb45090b65449e`），种子 `--seed 424242` | 实测 |

**标注约定**：

- **[实测]** = 本轮在本机跑过的命令+输出（证据在 `t2-evidence/` 或此表里的命令）。
- **[源码]** = 只读引用 VCMI 1.7.5 或 gohe 的 `文件:行号` 作为黑盒行为的解释证据（不复制代码）。
- **[推断]** = 未直接验证的推论，必须显式标注。
- **[待定]** = 进入 §9 待定项清单，不在本版裁断。

## 1. 范围与非目标

**范围（本规格定义）**：Quick Battle（战术战场）的 clean-room 数据与接口契约 —— 场景 JSON、回合状态、行动（move / attack / wait / defend / shoot / cast）、伤害公式边界（攻防差、随机因子、士气/幸运）、胜负判定；以及与 gohe 的关系（复用 / 分叉 / 并行及理由）。

**非目标**：实现代码（T3）、显示模块（T4）、网络/存档、冒险地图（h3m 解析属 gohe 的 `h3m` 包，只作为场景来源）。

**硬边界**：
1. clean-room —— 不抄 VCMI GPL 源码；本规格只引用行号与配置数值作为行为证据，所有公式以自述语言/伪代码重写。
2. 与 gohe 并行，不改 gohe（本轮对 `/home/nick/work/gohe` 只读：`git status --porcelain` 空，未写任何文件；`h3sim` 二进制构建到证据目录）。
3. 只写文档在 VC 仓（本 run clone ground：`/home/nick/workspace/01a2c4a0-7f89-7b19-9265-4a30c60e02d1`，基线 `db5d669`）。
4. 零第三方依赖优先（规格本身不引入依赖）。

## 2. 场景 JSON 规格

场景 JSON 是 VC Quick Battle 的**唯一输入**（一次对战 = 一份 JSON 文档）。与本仓参考实现 gohe 的 `internal/battlesim/scenario`（`ParseSpec`，`scenario.go:58`）和 VCMI 无头 harness 的 compact 输入形状**双向兼容**（同名字段、同语义），便于逐场景对照。

### 2.1 顶层字段

| 字段 | 类型 | 必填 | 语义 | 兼容性 / 来源 |
|---|---|---|---|---|
| `sideA` | array | 是 | 攻方栈列表，元素 `[creature, qty]`（creature = 数值 id 或兵种 key 名，qty ≥ 1），最多 7 栈 | gohe `Spec.SideA`（`scenario.go:24`）、`parseSide`；VCMI harness 只认数值 id（`vcmi-1.7.5-quickbattle.trace.cpp:194-205`，`pair[0].Integer()`） |
| `sideB` | array | 是 | 守方栈列表，同上 | 同上 |
| `side_a` / `side_b` | array | 否 | `sideA`/`sideB` 的 snake_case 别名 | gohe `scenario.go:26-27` [源码] |
| `heroA` / `heroB` | object | 否 | 英雄块（§2.2） | 见 §2.2 |
| `spellsA` / `spellsB` | object | 否 | 开局法术效果 map：`haste/slow/bless/curse/shield/airShield/slayer → basic|advanced|expert` | gohe `ApplySpells`（`creature.go:460`）；**VCMI harness 不读该字段** |
| `formationA` / `formationB` | string | 否 | `loose`（默认）或 `tight`，决定开局站位表 | gohe `Options.FormationA/B`（`battle.go:34-35`），VCMI 用 `attackerUnitsLoose/Tight`（`gameConfig.json:632-668`） |
| `max_rounds` | int | 否 | 最大回合数，缺省 100；到达后未分胜负则 `winner="timeout"` | gohe `scenario.go:132-133`、`battle.go:808`；VCMI 侧无此上限（[源码] `battleIsFinished` 只看存活，`CBattleInfoCallback.cpp:2408`） |
| `width` / `height` | int | 否 | 战场尺寸，缺省 17×11；必须奇数宽、≥5×≥3 | gohe `hexgrid.NewField`（`hexgrid.go:35-52, 103`）；**VCMI 固定 17×11**（`BattleHex.h:20-22`） |
| `frame` | object | 否 | 战略地图取景框：`{width,height,x0,y0,cells|blocked}`，`blocked` 格 → 障碍 | gohe `scenario.Frame`（`frame.go:41,74`）；**VCMI harness 不读** |
| `trace` | bool | 否 | 是否输出逐回合 `snapshot` 事件 | gohe `Spec.Trace`（`scenario.go:47`） |
| `cell_width` | int | 否 | console 渲染字符宽（4..16） | gohe `Spec.CellWidth`（`scenario.go:49`），纯表现不影响战斗 |
| `seed` | int | 否 | 随机种子（**VC 新增字段**） | gohe 场景无 seed（其伤害确定，见 §5.4）；VCMI harness 用命令行 `--seed N`（`vcmi-1.7.5-quickbattle.trace.cpp:372`）。VC 规格把它放进 JSON，缺省 0 表示确定性模式（等价 gohe 平均伤害），非 0 用 §5.4 的 PRNG |

**未知字段**：gohe `ParseSpec` 对未知 key 静默忽略（[实测] `{"sideA":[[0,100]],"sideB":[[0,100]],"unknown_key":1}` → 正常跑完）。VC 规格建议**拒绝**未知字段（fail loud）——记为 [待定] D1。

### 2.2 Hero 块

| 字段 | 类型 | 语义 | gohe 是否消费 | VCMI 1.7.5 是否消费 |
|---|---|---|---|---|
| `attack` / `defense` | int | 主属性，加到该方所有栈 | 是（`ApplyHeroBonuses`，`creature.go:439`） | 是（`pushPrimSkill`，harness 行 210-211） |
| `spellpower` / `knowledge` | int | 主属性（施法相关） | 仅记录 | 是（`pushPrimSkill`；但 harness 关施法 → 对伤害无影响 [推断]） |
| `skills` | object | 最多 8 项次要技能：`name → basic|advanced|expert`（28 个合法名，顺序同 VCMI `config/skills.json`） | 只用 3 项：`offence/archery/armorer`（`SkillPct`，`creature.go:179`） | 全 28 项由引擎结算（trace harness 建 `secSkills`，行 214-232） |
| `artifacts` | array | `[{name, slot}]`：`name` = VCMI `artifacts.json` key；`slot` = VCMI `ArtifactPosition` 名（`BACKPACK*` = 未装备） | `ArtifactCatalog`（`creature.go:251`）内的主属性 + `speed` 生效；其余记录 | 引擎 `putArtifact` 全生效（harness 行 233-253） |
| `luck` / `morale` | int | 幸运/士气（旧式平铺写法） | 仅记录（无掷骰） | 未解析（harness 不读 `luck`/`morale` 字段）[源码] |
| `offence`/`archery`/`armorer`（顶层平铺） | string | 旧式写法，解码进 `skills` | 是（`Hero.UnmarshalJSON`，`creature.go:327-357`） | 否 |

**三项生效技能百分比 [实测/源码一致]**（VCMI `config/skills.json:29-58, 694-760`；gohe `SkillPct`）：

| 技能 | basic | advanced | expert | 进入的伤害因子 |
|---|---|---|---|---|
| `offence` | 10 | 20 | 30 | 攻击因子 `offense_archery`（近战，`PctDamageBoostMelee`） |
| `archery` | 10 | 25 | 50 | 攻击因子 `offense_archery`（远程，`PctDamageBoostRanged`） |
| `armorer` | 5 | 10 | 15 | 防御因子 `armorer`（`GeneralDamageReductionAll`） |

其余 25 项技能：gohe 不用；VCMI 会用（例：`leadership` 给 MORALE 1/2/3（`skills.json:186-212`），`luck` 给 LUCK 1/2/3（`skills.json:270-297`），`tactics` 给战术阶段距离，`earthMagic`/`airMagic` 影响施法）。这解释了 §8 的 hero 场景差异（见 §8.5）。

### 2.3 兵种表（creature catalog）

VC 的兵种静态数据字段（对齐 gohe `creatures.json` 的 `Creature` 结构，`creature.go:16-53`）：

```
id, key, name, faction, level, attack, defense, dmg_min, dmg_max, health, speed,
shooter, shots, flying, double_wide, no_melee_penalty, no_distance_penalty,
blocks_retaliation, additional_retaliation, additional_attacks,
add_attacks_melee, add_attacks_ranged, unlimited_retaliations,
charge_immunity, enemy_attack_reduction, enemy_defence_reduction, jousting,
level_spell_immunity, mind_immunity, ai_value, rare, hates[]
```

**注意 [实测]**：gohe `CreatureBonuses`（`creature.go:149-177`）用的是 `add_attacks_melee`/`add_attacks_ranged`，而 `creatures.json` 的 marksman/crusader 只填了 `additional_attacks=1` 与 `add_attacks_ranged=1`/`add_attacks_melee=1`——两者都存在，故双射/双击生效（[实测] marksman 场景每次 shoot 两击，见 `go_marksman.jsonl`）。VC 规格要求：**双击字段语义明确为 `total_attacks = 1 + add_attacks_melee|add_attacks_ranged`**（对齐 VCMI `CUnitState::getTotalAttacks`，`CUnitState.cpp:715-720`），`additional_attacks` 只作数据冗余/校验。

**hates**：兵种互克表（如 `titan → [blackDragon]`、`blackDragon → [titan]`、`archangel → [archDevil, devil]`），VCMI 侧是 `HATE` bonus val=50（`config/creatures/tower.json:299` 区域、`dungeon.json` 区域）；gohe 侧 `Hates` 按 50% 计入 `hate_creature` 因子（[实测] dragon 场景 `hate_creature=0.5`，`go_dragon.jsonl` round 1）。

### 2.4 最小场景样例（VC 规格自述）

```json
{
  "sideA": [[0, 100]],
  "sideB": [[0, 100]],
  "seed": 424242,
  "max_rounds": 100,
  "formationA": "loose",
  "formationB": "loose"
}
```

字段顺序无意义；`sideA`/`sideB` 必须非空、每方 ≤ 7 栈（gohe `scenario.go:83-89`；VCMI `ARMY_SIZE=7`，`NumericConstants.h:34`）。

## 3. 回合状态（battle state）

### 3.1 状态文档（快照 schema）

一次对战的状态可由如下 JSON 完整描述（字段名与 gohe `log.StackSnapshot` 和 VCMI `SNAP` 行对齐，`log.go:101-110`；两套观测字段对照见 §8.0）：

```
BattleState {
  round: int                       // 1-based；0 = 开局（尚未进入第 1 回合）
  phase: "begin"|"start"|"turn"|"round_end"|"end"
  active_side: 0|1                 // 0 = 攻方 (A, ATTACKER), 1 = 守方 (B, DEFENDER)
  active_stack: int|null           // 栈的 unitID；null = 无
  stacks: [ StackState ]           // 全部栈，含已灭的（qty=0）
  aliveA: int                      // Σ count(攻方存活栈)
  aliveB: int
  total_hp_a: int                  // Σ availableHealth(攻方)
  total_hp_b: int
  winner: null|"A"|"B"|"draw"|"mutual"|"timeout"
}

StackState {
  unit_id: int                     // 分配顺序：A 先 0..n-1，B 后
  side: 0|1
  slot: int                        // 0..6（army 槽位）
  creature: string                 // 兵种 key（或 id）
  qty: int                         // count = ceil(totalHP / maxHP)  见 §3.3
  total_hp: int                    // 栈剩余总血量（唯一真值）
  max_hp: int                      // 单兵血量
  first_hp: int                    // 首兵剩余血量（= totalHP mod maxHP，0 时取 maxHP）
  pos: int                         // 17x11 线性 hex 下标 = y*W + x；双格栈 pos 是「头格」
  shots_left: int                  // 剩余箭数（shooter 才有意义）
  retaliations_left: int           // 剩余反击次数；-1 = 无限
  defending: bool                  // 本回合处于防御姿态
  waited: bool                     // 本回合已等待
  speed: int                       // 当前速度（含 haste/slow/神器）
}
```

**开场前布局（位置）**：
- 战场固定 17×11（`BattleHex.h:20-22`；gohe `hexgrid.go:35-38`）；x=0 与 x=W-1 是边列，不可站（`BattleHex.h:98`；gohe `available`）。
- 站位表 = VCMI `config/gameConfig.json:632-668` 的 `attackerUnitsLoose/defenderUnitsLoose/attackerUnitsTight/defenderUnitsTight`：每方 7 个数组，`count` 栈取第 `count-1` 行；`loose` 是缺省。gohe `hexgrid.go:708-786, 914-926` 照抄该表（作为几何数据，非代码）。
- **双格单位边缘修正 [实测]**：VCMI 对每个栈调 `getAvailableHex`→`getClosestTile`（`CBattleInfoCallback.cpp:1625-1653`，`BattleHex.cpp:16-40`）：若双格栈的落脚 footprint 压到边列（如 defender 5 栈末位 185 + 186 越 x=16），会被挪到最近可站格（184）。实测 complex 场景开局：VCMI A4=172、B4=184；gohe A4=171、B4=185（`vcmi_complex_trace.err` 第 1 行 vs `go_complex.jsonl` 第 2 行）。gohe 有意不保留该修正（`devdoc/battlesim-demo.md` §6.2）。**VC 规格：采用 VCMI 行为（修正到最近可站格）**，因为它是黑盒观测到的实际开局状态；理由与代价见 §9 D2。

### 3.2 回合与回合内结构

```
round = 0
emit battle_start
while round < max_rounds and alive(A)>0 and alive(B)>0:
    round += 1
    for each living stack: reset_round_stacks()        # 见 §3.4
    queue = turn_order(living stacks)                  # §3.5
    waiting = []
    while queue not empty and alive(A)>0 and alive(B)>0:
        s = queue.pop_front()
        if not s.alive or s.acted: continue
        s.defending = false                            # 行动前清防御姿态
        a = choose_action(s)                           # 见 §7.2（VC 的 AI 是独立可替换策略）
        apply(s, a)
        if a == WAIT: s.waited = true; waiting.append(s)
        else: s.acted = true
        if queue empty and waiting non-empty: queue = waiting; waiting = []
    emit round_end; emit snapshot("round")
```

（结构与 gohe `Battle.Run`（`battle.go:797-861`）一致；VCMI 的对应物是 `BattleFlowProcessor::activateNextStack`（`BattleFlowProcessor.cpp:303` 起）+ `startNextRound`（`:265`），`BattleInfo::nextRound`（`BattleInfo.cpp:651-671`）在每回合开始重置所有栈。）

### 3.3 血量 / 数量 / 首兵血量

- 栈的真值是 `total_hp`（整数）。
- `qty = (total_hp + max_hp - 1) / max_hp`（`total_hp<=0` → 0）；`first_hp = total_hp % max_hp`（余数 0 → `max_hp`）。
- 受击：`applied = min(damage, total_hp)`；`total_hp -= applied`。
- **来源**：VCMI `CHealth::damage`/`getCount`/`getFirstHPleft`（`CUnitState.cpp:193-223, 282-290`）；gohe `Combatant.Count/FirstHPLeft/Damage`（`damage.go:168-210`）。两者语义等价。
- 阵亡：`total_hp <= 0` → 栈从 `alive` 集合移除（栈本身仍保留在 `stacks` 里，`qty=0`）。

### 3.4 每回合开始重置（`reset_round_stacks`）

每个存活栈：`retaliations_left = retaliations_total`（0 / 1+额外 / -1 无限）、`waited=false`、`defending=false`、`acted=false`、`had_morale=false`、`shots` 不回补。
- 来源：VCMI `CUnitState::afterNewRound`（`CUnitState.cpp:913-926`：`defending=false; waiting=false; waitedThisTurn=false; movedThisRound=false; hadMorale=false; castSpellThisTurn=false; fear=false; drainedMana=false; counterAttacks.reset()`）；gohe `Combatant.ResetRound`（`damage.go:287-292`）。VCMI 另有 `castSpellThisTurn` 等本规格不建模的字段。

### 3.5 行动顺序（turn order）

每回合开始按以下键排序（降序 speed，平手按方，再按槽位）：
1. `speed` 降序（`speed = creature.speed + StacksSpeed`；`slow` 百分比按整数截断 `int(speed*(100-slow%)/100)`，见 gohe `Stack.Speed`，`battle.go:59-70`）；
2. speed 相等：**攻方 (A) 先于守方 (B)**（VCMI `CMP_stack`：第 0 回合攻方优先 `BattleInfo.cpp:987-1013`；VCMI 实际是交替规则 `sideThatLastMoved`，见 `CBattleInfoCallback.cpp:454-488` —— 本规格取 gohe 的简化「A 在 B 前」，[待定] D3）；
3. 同方同速：slot 小者先。

**等待后的队列**：等待的栈进入本轮末尾的 `waiting` 队列，按**等待时的次序**（gohe 实现）再次行动，行动后 `waited=true` 不再可等待。VCMI 的等待段是「按 initiative 升序」（`CBattleInfoCallback.cpp:476` `WAIT_MORALE`/`WAIT` 分支）——与 gohe 的「等待顺序」不同，[待定] D3。

## 4. 行动（actions）

VC 规格的规范行动集合为 6 种：`move` / `attack`（近战）/ `wait` / `defend` / `shoot` / `cast`。每种行动的**前置条件、效果、事件输出**如下（对 gohe 的映射：gohe 有 move、melee（=attack）、wait、defend、shoot；**没有 cast**，见 §4.7）。

### 4.1 `move`（移动，不带攻击）

- 前置：栈存活、本回合未行动。
- 合法目标格：`AvailableHexes(dist, speed)` —— 从当前位置做 BFS（地面）或飞行的直线距离（飞行生物 `flying=true`：`dist[h] = hexDistance(start,h)` 对所有可落脚格），只保留 `dist <= speed` 的格（gohe `hexgrid.Reachability` `hexgrid.go:598-636`，`AvailableHexes` `:658-669`；VCMI `getReachability`/`battleGetAvailableHexes`，`CBattleInfoCallback.cpp:612-655, 1681`）。
- 可达格判定：`accessible(acc, h)` 要求该格（双格栈还要第二格）类别 = 可通行，且不被其他栈占用；障碍格不可达。
- 效果：`pos = 目标`；不放任何伤害。
- 事件：`{type:"move", unit, side, slot, from, to, distance}`。

### 4.2 `attack`（近战攻击，可先移动）

- 前置：目标存活、敌对方；攻击者站在某格 `pos` 属于可达集（或原位），且 `IsMeleeAttackPossible(pos, dbl, side, target.pos, targetDoubleWide, targetSide)`（目标在攻击者的邻接环上；双格按两格算）——gohe `MeleeFrom`（`battle.go:287-291`）/ `hexgrid.go:704-730`；VCMI `CStack::isMeleeAttackPossible`（`CStack.cpp:264-270`）。
- **冲锋距离** `moveDistance`：本回合为第 1 击时 = 从出发格到目标格的移动步数（仅当实际移动了才 > 0；`dist[pos]`），用于 jousting 因子（§5.3）。
- **多击**：`total_attacks = 1 + add_attacks_melee`（`CUnitState::getTotalAttacks`，`CUnitState.cpp:715-720`；gohe `TotalAttacks`，`damage.go:303-309`）。第 1 击带冲锋距离，其后 0。
- 每击顺序：
  1. 若攻方或守方已死 → break；
  2. 结算伤害（§5）→ 扣守方 `total_hp`；
  3. **反击**（仅近战、仅第 1 击、守方仍存活、`ableToRetaliate()` 且攻方不 `blocks_retaliation`）：
     - 守方反击 = 一次近战攻击（距离 0），用守方当前状态（**已受伤后的状态**）计算；
     - `retaliations_left -= 1`（无限则不变）；
     - 反击只在第 1 击发生（`i == 0`）——gohe `ResolveAttack` 的条件 `!shooting && i == 0 && defender.Alive() && defender.AbleToRetaliate() && !attacker.Bonuses.BlocksRetaliation`（`battle.go:399`）；VCMI `makeAttack` 的 `i == 0 && !firstStrike`（`BattleActionProcessor.cpp:325-333`）。
- 事件：`{type:"melee", attacker, defender, strike, damage_min, damage_max, damage, defender_left, defender_hp_left, killed, factors}`；反击 `{type:"retaliation"}`（字段同 melee schema）。

### 4.3 `wait`（等待）

- 前置：本回合未等待（`waited=false`）。
- 效果：无伤害、无状态变化（不 +防御）；栈进入本轮末尾等待队列（§3.5）。VCMI `doWaitAction`（`BattleActionProcessor.cpp:52-61`）只处理触发器和标记。
- 事件：`{type:"wait", unit, side, slot}`。

### 4.4 `defend`（防御）

- 前置：无（未行动即可）。
- 效果：**防御姿态 = 防御属性 +20%，向下取整，至少 +1**：`diff = int(base*1.2) - base; if diff==0 {diff=1}; PrimaryDefense += diff`，其中 `base = creature.defense + PrimaryDefense`（gohe `Stack.ApplyDefend`，`battle.go:72-81`；VCMI `doDefendAction` 加 `PRIMARY_SKILL(DEFENSE) 20% PERCENT_TO_ALL` + `DEFENSIVE_STANCE` 加值，`BattleActionProcessor.cpp:160-200`）。
- **持续到该栈下次行动前**：`ClearDefend` 在每次 `ChooseAction` 前调用（gohe `battle.go:823`）。
- 事件：`{type:"defend", unit, side, slot}`。

### 4.5 `shoot`（远程）

- 前置：
  - `canShoot(stack)`：`shots_left = creature.shots + bonus.Shots - shots_used > 0` 且未被 `forgetfulness` 禁射（gohe `Combatant.CanShoot`，`damage.go:239-252`）；
  - **未被敌方邻接**（`battleCanShoot`：`canShootBlocked || !battleIsUnitBlocked`），gohe `CanShoot`（`battle.go:239-250`）用 `Adjacency` 判；
  - 目标合法：敌方存活栈；若有 `limited_shooting_range`，距离 ≤ range。
  - VCMI：`battleCanShoot(attacker)`（`CBattleInfoCallback.cpp:911-927`）、`battleCanShoot(attacker,dest)`（`:984-1027`）。
- 效果：
  - 每击扣 1 箭（`shots_used += 1`，**两击单位每击都扣**，gohe `battle.go:384`）；
  - `total_attacks = 1 + add_attacks_ranged`；
  - 无反击（VCMI 远程也受反击，但只对近战反击生效 [源码] `BattleActionProcessor.cpp:428-432` 的 `ranged counterattack` 分支存在但在标准模型下无触发条件 —— [推断] 标准 H3 远程攻击无反击）；
  - 伤害用 `shooting=true` 的 `AttackInfo`（距离惩罚、Archery、shield/airShield 因子）。
- 事件：`{type:"shot"}`（字段同 melee schema）。

### 4.6 `wait` 与 `defend` 的选择（AI）

gohe 的 `ChooseAction`（`battle.go:575-697`）：无有效攻击 → 向最近的敌人移动 → `wait`（若未 wait）→ `defend`。VC 规格把「行动选择」定义为**可替换策略接口** `choose_action(state, active_stack) -> Action`；规格内置一个参照策略（= gohe 的 1-ply greedy）用于回归，但对照表里 VCMI 的行为是 CBattleAI 的 1-ply + 估价 + 2 回合模拟（`AI/BattleAI/BattleAI.cpp:125-127` `getSimulationTurnsCount` difficulty<4 → 2），差异见 §8。

### 4.7 `cast`（施法）—— VC 规格新增，gohe 无

**现状 [实测/源码]**：
- gohe **无战斗中施法**；只有开局法术效果 `spellsA/spellsB`（`haste/slow/bless/curse/shield/airShield/slayer`，`ApplySpells`，`creature.go:460-487`）。
- VCMI harness 也**关闭 AI 施法**：`prefs.enableSpellsUsage = false`（`vcmi-1.7.5-quickbattle.trace.cpp:160`），且默认英雄 SPELLBOOK 被移除（`:460-461`）。
- 因此 §8 的对照表里 `cast` 双方都未触发（[实测] 无 cast 事件）。

**VC 规格的 `cast` 契约（clean-room 定义，供 T3 实现；不依赖 VCMI 代码）**：

| 项 | 规格 | 证据/备注 |
|---|---|---|
| 施法者 | 英雄（每方 1 个），在**该方任一栈行动前/后**均可施法，或按「每方每回合 1 次」 | VCMI `HERO_SPELL_CASTS_PER_COMBAT_TURN` 全局默认 1（`CGameState.cpp:1573-1576`）；超限返回 `CASTS_PER_TURN_LIMIT`（`CBattleInfoCallback.cpp:150-151`） |
| 每回合次数 | 1 次 / 方 / 回合（`cast_spells_count >= 1` 则拒绝） | `castSpellsCount` 每回合清零（`BattleInfo.cpp:655`） |
| 法术消耗 | `mana_cost = spell.level_cost - reduction + increase`（最简：每法术固定值，见下） | VCMI `battleGetSpellCost`（`CBattleInfoCallback.cpp:2111-2135`） |
| 目标 | 单一栈 / 格（按法术定义）；`targetType: CREATURE|LOCATION` | VCMI `config/spells/*.json` 的 `targetType` |
| 效果 | 开局 7 个可施法法术用同一 `SpellBonus` 表（§5.5）；其他法术 [待定] D4 | gohe `SpellBonus`（`creature.go:186-194`） |
| 每回合限 1 次的检查点 | 进入 `cast` 前；拒绝则返回错误、状态不变 | [规格] |

**`cast` 的规范行动记录**：`{type:"cast", side, hero, spell, mastery, target_stack|target_hex, mana_cost, effects_applied[]}`。
**不在本版裁断**：伤害法术公式（Fireball 等）、抗魔/免疫、buff 持续时间（N_TURNS 语义）。[待定] D4。

## 5. 伤害公式边界（damage formula）

这是 VC Quick Battle 的核心契约。**数学结构 = VCMI 1.7.5 `DamageCalculator` 的 1 攻 + 1 防 两段因子模型**（[源码] `lib/battle/DamageCalculator.cpp:480-512, 556-595`），gohe 已逐因子复刻（`internal/battlesim/damage/damage.go:693-798`）。

### 5.1 三行公式（规范版）

```
base_min, base_max = (单兵 dmg_min + bless/curse 修正) * attacker_qty   # 精确式见 §5.2
                       × ceil 之后的数 — 见 §5.2 精确表达式
attack_total  = 1 + Σ attack_factors[11]                              # 加法
defense_total = Π (1 - min(1, defense_factor))   (11 项)              # 乘法
resulting     = attack_total * defense_total
dmin = max(1, floor(base_min * resulting))
dmax = max(1, floor(base_max * resulting))
若 defender 有 DAMAGE_RECEIVED_CAP：dmin, dmax = min(dmin,cap), min(dmax,cap)   # cap = max_hp*pct/100
每次击中实际伤害 = f(dmin, dmax, 随机模式)   # §5.4
```

**来源 [源码]**：`DamageCalculator::calculateDmgRange`（`DamageCalculator.cpp:556-595`）；gohe `CalculateDmgRange`（`damage.go:755-777`）。顺序：先 `max(1, floor(x))` 再与 cap 取 min 截断。

### 5.2 基础伤害 `base_min/base_max`

1. 单兵伤害：`mn = attacker.min_damage(shooting)`，`mx = attacker.max_damage(shooting)`；若 `mn > mx` 则交换（`DamageCalculator.cpp:27-40`；gohe `GetBaseDamageSingle`）。
2. **bless/curse 修正**：`additive = AlwaysMaxDamage - AlwaysMinDamage`；
   `modMn = max(1, mn + additive)`，`modMx = max(1, mx + additive)`；
   - 有 curse 无 bless → `(modMn, modMn)`（强制最小）
   - 有 bless 无 curse → `(modMx, modMx)`（强制最大）
   - 两者都有 → `(modMn, modMx)`（互相抵消）
   来源：`DamageCalculator.cpp:79-121`；gohe `GetBaseDamageBlessCurse`（`damage.go:349-370`）。
   开局 spell 的 bless/curse 数值：`bless` basic 0 / adv 1 / expert 1，`curse` 同（`config/spells/timed.json:351-450`，gohe `SpellBonus` `creature.go:186-194`）。
3. **乘数量**：`base = modMn * count`、`base_max = modMx * count`（`DamageCalculator.cpp:123-130`；gohe `GetBaseDamageStack`）。
4. **箭塔例外**（不建模）：`ARROW_TOWERS` 用城镇伤害（`DamageCalculator.cpp:41-55`）。

### 5.3 攻击因子（11 项，加法）与防御因子（11 项，乘法）

**顺序是契约的一部分**（gohe 测试 `damage_test.go:84-87` 钉死 11+11）。名称与计算：

| # | 攻击因子（加进 `1 + Σ`） | 计算 | VCMI 行 | gohe 函数 |
|---|---|---|---|---|
| 1 | `skill` | `adv = eff_attack - eff_defense`；若 adv>0 → `min(0.05*adv, 4.0)`；否则 0 | `DamageCalculator.cpp:210-224` | `GetAttackSkillFactor` |
| 2 | `offense_archery` | shooting → `PctDamageBoostRanged/100`；否则 `PctDamageBoostMelee/100` | `:233-245` | `GetAttackOffenseArcheryFactor` |
| 3 | `bless` | `GeneralDamagePremy/100` | `:226-231` | `GetAttackBlessFactor` |
| 4 | `luck` | `luckyStrike ? 1.0 : 0` | `:247-252` | `GetAttackLuckFactor` |
| 5 | `jousting` | `chargeDistance>0 && JOUSTING && !defender.CHARGE_IMMUNITY` → `chargeDistance*jousting/100` | `:271-277` | `GetAttackJoustingFactor` |
| 6 | `from_back` | 防御者 `VULNERABLE_FROM_BACK` 且 `isToReverse` → `value/100` | `:279-286` | `GetAttackFromBackFactor` |
| 7 | `death_blow` | `deathBlow ? 1.0 : 0` | `:254-259` | `GetAttackDeathBlowFactor` |
| 8 | `double_damage` | `doubleDamage ? BonusDamagePercentage/100 : 0` | `:261-269` | `GetAttackDoubleDamageFactor` |
| 9 | `hate_creature` | 攻击者对防御者兵种 key 的 `HATE` val /100 | `:288-293` | `GetAttackHateCreatureFactor` |
| 10 | `hate_trait` | 攻击者 `HATES_TRAIT` 中防御者拥有的 trait 的 val 和 /100 | `:295-306` | `GetAttackHateTraitFactor` |
| 11 | `revenge` | `REVENGE` 时 `sqrt((baseCount+1)*maxHP/(availableHP+maxHP)-1)` | `:308-320` | `GetAttackRevengeFactor` |

| # | 防御因子（`Π (1-min(1,f))`） | 计算 | VCMI 行 | gohe 函数 |
|---|---|---|---|---|
| 1 | `skill` | `adv = eff_defense - eff_attack`；若 adv>0 → `min(0.025*adv, 0.70)` | `:322-337` | `GetDefenseSkillFactor` |
| 2 | `armorer` | `GeneralDamageReductionAll/100`（非 SPELL_EFFECT 来源） | `:339-345` | `GetDefenseArmorerFactor` |
| 3 | `magic_shield` | shooting → `GeneralDamageReductionRanged/100`；否则 `GeneralDamageReductionMelee/100` | `:347-360` | `GetDefenseMagicShieldFactor` |
| 4 | `range_penalties` | **远程**：`battleHasDistancePenalty(shooter, shooterPos, destHex) || 防御者 advAirShield` → 0.5；**近战**：攻击者是 shooter 且无 `NO_MELEE_PENALTY` → 0.5 | `:362-392` | `GetDefenseRangePenaltiesFactor` |
| 5 | `obstacle` | 远程且有城墙惩罚 → 0.5（本规格无城墙 = 0） | `:394-406` | `GetDefenseObstacleFactor`（gohe 恒 0） |
| 6 | `blind_paralysis` | `GENERAL_ATTACK_REDUCTION/100` | `:415-419` | `GetDefenseBlindParalysisFactor` |
| 7 | `unlucky` | `unluckyStrike ? 0.5 : 0` | `:408-413` | `GetDefenseUnluckyFactor` |
| 8 | `forgetfulness` | 射击且 `FORGETFULL` 值 0/1 → 0.5 | `:421-441` | `GetDefenseForgetfulnessFactor` |
| 9 | `petrification` | 防御者 `GENERAL_DAMAGE_REDUCTION(damageTypeAll, SPELL_EFFECT)` /100 | `:443-450` | `GetDefensePetrificationFactor` |
| 10 | `magic` | `magicElemental` 对 `LEVEL_SPELL_IMMUNITY>=5` → 0.5 | `:452-464` | `GetDefenseMagicFactor` |
| 11 | `mind` | `psychicElemental` 对 `MIND_IMMUNITY` → 0.5 | `:466-478` | `GetDefenseMindFactor` |

**有效攻防**（`eff_attack = base + slayer + ignored`）：
- `base = creature.attack + PrimaryAttack`（0 下限）；`eff_defense = creature.defense + PrimaryDefense`（0 下限）——`CUnitState::getAttack/getDefense`（`CUnitState.cpp:737-777`）；gohe `Combatant.Attack/Defense`（`damage.go:212-228`）。
- `ignored`：攻击者 `ENEMY_ATTACK_REDUCTION` → `-(base*pct/100 向下取整, ≤ base)`（`DamageCalculator.cpp:143-154`）；防御者 `ENEMY_DEFENCE_REDUCTION` → `-(floor(pct*base)+1, ≤ base)`（`:198-208`）。
- `slayer`：`SLAYER` 法术对 KING 单位；本规格 `SlayerLevelPower` 全 0（gohe `damage.go:396`）——[待定] D5。

**常量 [源码]**：`attackFactor=0.05`、`attackCap=4.0`、`defenseFactor=0.025`、`defenseCap=0.70` 来自 VCMI 1.7.5 `config/gameConfig.json:606-612`（gohe `damage.go:13-19` 引同一行号）。
**注意**：同机另有一份 VCMI 1.8 源码树 `/home/nick/workspace/vcmi`（T1 预研用），其 `gameConfig.json:634-640` 是 `attackPointDamageFactorCap=3.0` —— **不是 1.7.5**，对照基准必须用 `/tmp/vcmi_qb/vcmi-1.7.5-src`（[实测] `grep` 两处数值）。

**远程距离惩罚 [实测/源码]**：`BATTLE_SHOOTING_PENALTY_DISTANCE = 10`（`NumericConstants.h:32`；gohe `ShootingPenaltyDist = 10`，`damage.go:19`）。判定 `battleHasDistancePenalty`：`NO_DISTANCE_PENALTY` → 无；目标任一格距离 ≤ 10（或 `LIMITED_SHOOTING_RANGE` 值）→ 无；否则 → 有（0.5）（`CBattleInfoCallback.cpp:2018-2047`；gohe `damage.go:584-617`）。
[实测] archer 场景：`archer`（不动、距离 86→100 = 远）首轮两箭无距离惩罚（def=1）；被 halberdier 贴身反击后 archer 近战 0.5（`melee` 且攻击者是 shooter）——`go_archer.jsonl` 第 3 回合 `retaliation Archer -> Halberdier def 0.5 [range_penalties 0.5]`。

**边界（cap 后的最小值）**：`dmin/dmax ≥ 1` 先取，再 ≤ cap（`DamageCalculator.cpp:575-583`）；gohe `damage.go:767-775`。

**算例（可手算，来自实测日志）**：
1. `pike` 场景第 2 回合 `Pikeman->Pikeman` 第 1 击：攻 4 vs 防 5 → adv=-1 → 防御因子 `0.025*1=0.025` → `defense_total=0.975`，`attack_total=1.0`；`base_min=100*1=100`, `base_max=100*3=300`；`floor(100*0.975)=97`，`floor(300*0.975)=292`；平均 `(97+292)/2 = 194`（`go_pike.jsonl`：`damage_min=97, damage_max=292, damage=194`）。**注意浮点**：`1-0.025*1 = 0.975`，`300*0.975=292.5 → floor 292`（实测 `damage_max=292`）。
2. `halberd` 场景第 1 回合 `Halberdier->Angel`：攻 6 vs 防 20 → adv=-14 → 防因子 `min(0.025*14, 0.70)=0.35` → `defense_total = 0.65`；`base 200..300`；`floor(200*0.65)=129`、`floor(300*0.65)=194`（IEEE754：`200*0.6499999999999999=129.99999999999997→129`、`300*0.6499999999999999=194.99999999999997→194`）；平均 `(129+194)/2 = 161`（实测 `129/194/161`）。**VC 实现提示：必须用 IEEE754 double 同样的运算顺序，否则 floor 会差 1（[推断]）。**
3. `halberd` 场景反击 `Angel->Halberdier`：攻 20 vs 防 5 → adv=15 → 攻因子 `min(0.05*15, 4.0)=0.75` → `attack_total=1.75`；`base=10*50=500`；`500*1.75=875`（实测 `damage_min=damage_max=875`）。

### 5.4 随机因子（随机数 → 每次击中伤害）

**VCMI [源码]**：`BattleInfo::getActualDamage`（`BattleInfo.cpp:622-639`）：

```
if dmin != dmax:
    n = min(10, attackerCount)
    sum = Σ_{g=1..n} rng.nextInt64(dmin, dmax)     # inclusive 均匀
    return sum / n                                  # 整数除法（向零截断，均为正）
else:
    return dmin
```

- **逐击**调用（`BattleActionProcessor.cpp:1574` 每次 `applyBattleEffects` 一次），**每次反击也调用**。
- RNG 来源 `gameHandler->randomizer->getDefault()` = `GameRandomizer::globalRandomNumberGenerator`（`GameRandomizer.cpp:239-247`），种子由 harness `--seed` 设（`vcmi-1.7.5-quickbattle.trace.cpp:507`，`randomizer->setSeed`），算法 `std::minstd_rand` + `std::uniform_int_distribution<int64_t>`（`CRandomGenerator.h:23-25`；`CRandomGenerator.cpp:90-97`）。
- **但 [实测] 同 seed 重复跑结果并不稳定**：trace harness 5 次系列里 `dragon` 出现 `A/4/5`、`A/4/7`、`A/5/4`、`B/7/1` 等；`complex` 出现 `A/5/253`、`A/6/266`、`A/10/26`。见 §8.7 复跑分布。原因 [推断]：`std::minstd_rand` 虽只 seed 了 `GameRandomizer::getDefault`，但 `CRandomGenerator::getDefault()` 是另一个 `thread_local` 实例，其种子来自 `std::hash<std::thread::id> * time(nullptr)`（`CRandomGenerator.cpp:47-52`），被 AI 侧代码调用（如 `BattleEvaluator.cpp:144`、`AI/BattleAI/SpellTargetsEvaluator.cpp:58`），以及 `std::uniform_int_distribution` 的实现细节与运行期状态；**未在本版定位到唯一根因**，[待定] D6。
- **gohe**：无 RNG。每次击中伤害 = `(dmin + dmax) / 2`（整数除法），若 <1 取 1（`battle.go:375-378`，反击同 `:414-417`）；选目标估价也用平均（`battle.go:521`）。
- **VC 规格**：两种伤害模式，由 `seed` 决定：
  - `seed == 0` → 确定性模式：`dmg = max(1, (dmin+dmax)/2)`（与 gohe 逐字节兼容，作为回归基线）。
  - `seed != 0` → 随机模式：**必须** `n = min(10, attacker_qty)` 次 inclusive 均匀整数 `[dmin, dmax]` 求和整除 `n`；`dmin == dmax` 时直接取 `dmin`。PRNG 的 bit 级一致性不承诺（见 D6），只承诺分布。

### 5.5 士气 / 幸运（morale / luck）

VCMI 的规则 [源码]：

| 项 | 数值 | 来源 |
|---|---|---|
| 幸运正/负值上限 | `+len(goodLuckChance)` / `-len(badLuckChance)`，即 **+3 / 0**（`badLuckChance: []` 空 → 无负幸运） | `BasicTypes.cpp:105-127`；`gameConfig.json:589-602` |
| 士气正/负值上限 | `+3 / -3`（`goodMoraleChance:[1,2,3]`，`badMoraleChance:[2,4,6]` 长度 3） | 同上；`gameConfig.json:589-594` |
| 判定概率 | `chanceValue[morale-luck] / diceSize`，`diceSize=24`，带 bias 调整 | `gameConfig.json:589-602`；`GameRandomizer.cpp:65-95` |
| bias | `RandomizationBias::roll`：`success = roll*totalWeight - accumulatedBias <= successChance*totalWeight`；成功 `accumulatedBias -= failChance*biasValue`，失败 `+= successChance*biasValue` | `GameRandomizer.cpp:28-45` |
| 幸运影响 | 好运气 → 攻击因子 `luck=+1.0`（伤害 ×2）；坏运气 → 防御因子 `unlucky=0.5`（伤害 ×0.5） | `DamageCalculator.cpp:247-252, 408-413` |
| 士气（好） | 行动后再次行动（同一栈第二次 turn，`rollGoodMorale` 返 true → `setActiveStack(battle, actedStack, BattleUnitTurnReason::MORALE)`）；条件 `!hadMorale && !defending && !waited && !fear && alive && canMove && morale>0` | `BattleFlowProcessor.cpp:739-765, 807-812` |
| 士气（坏） | 该栈跳过本回合（`BAD_MORALE`）；条件 `!hadMorale && !waited && morale<0` | `BattleFlowProcessor.cpp:378-397` |
| 掷骰时机 | 幸运：`makeAttack` 前（`BattleActionProcessor.cpp:1063-1070`）；士气：回合切换/行动后（`BattleFlowProcessor.cpp:358, 807`） | [源码] |
| 不死/机械/无士气单位 | `moraleVal` 对 `NON_LIVING|MECHANICAL|UNDEAD|SIEGE_WEAPON|NO_MORALE` 返回 0 | `BasicTypes.cpp:76-103` |

**gohe 现状 [实测/源码]**：**无 luck/morale 掷骰**（`battle.go:3-4` 包注释；`Creature` 的 `Hero.Luck/Morale` 仅记录）。所以 §8 的对照都是「无士气/幸运事件」下的结果（VCMI 侧 hero 场景有 leadership/luck 技能 → 有士气/幸运掷骰，见 §8.5）。

**VC 规格**：
- `luck` 与 `morale` 进入状态（值域 clamp 到 `[-len(bad), +len(good)]`）。
- 判定用 §5.4 的同源 PRNG 实现「均匀抽 1..diceSize」+ bias 累积（bias 初值 0）；`biasValue` 从 `gameConfig.json` 读（ability 25 / morale 8 / luck 8）。
- 确定性模式（`seed=0`）下：**不掷士气/幸运**（对齐 gohe）；只有在 `seed != 0` 时才启用。
- 触发条件、效果值如上表；`hadMorale` 每回合重置（`afterNewRound`）。
- 法术/神器提供的 `MORALE`/`LUCK` bonus：gohe `ArtifactCatalog` 只存主属性 + speed（[待定] D7：宝物次级 bonus / luck/morale 是否纳入 T3）。

### 5.6 反击与多击

- 反击只在**近战第 1 击**后发生（§4.2）；反击本身不触发新的反击。
- `total_attacks` = `1 + add_attacks_melee|ranged`；`retaliations_total = 0` if `no_retaliation`；`-1` if `unlimited_retaliations`；否则 `1 + additional_retaliation`（`damage.go:254-263`；`CUnitState::ableToRetaliate` `:486-490`）。
- 第一击 `charge` = 移动距离（冲锋 jousting）；后续击 0（`battle.go:380-395`；`BattleActionProcessor.cpp:310`）。
- **首次打击（first strike）**、**反伤（fire shield）**、**吸血**、**龙息**、**双击概率（death blow）**：VCMI 有，gohe 不建模（`devdoc/battlesim-demo.md` §6.2）；VC 规格标为 [待定]（D8），本版不进公式。

### 5.7 开局法术效果（`spellsA/spellsB`）

| 法术 | basic | advanced | expert | 作用字段 | 来源 |
|---|---|---|---|---|---|
| `haste` | +3 | +5 | +5 | `StacksSpeed` | `config/spells/timed.json:957-1006`；gohe `SpellBonus` |
| `slow` | 25% | 50% | 50% | `SlowPercent`（速度乘 `(100-pct)/100` 取整） | `timed.json:1007-1057`；gohe `Stack.Speed` |
| `bless` | 0 | 1 | 1 | `AlwaysMaxDamage += v`，`AlwaysMaxPresent` | `timed.json:351-402` |
| `curse` | 0 | 1 | 1 | `AlwaysMinDamage += v`，`AlwaysMinPresent` | `timed.json:403-450` |
| `shield` | 30 | 30 | 30 | `GeneralDamageReductionMelee += v` | `timed.json:2-32` |
| `airShield` | 30 | 30 | 30 | `GeneralDamageReductionRanged += v` | `timed.json:33-60` |
| `slayer` | 1 | 2 | 3 | `SlayerLevel`（gohe 中 power 查表全 0） | `timed.json:1058-1110` |

**冲突规则**：`haste` 与 `slow` 同时出现时二者都不生效（gohe `ApplySpells` 的 `&& spells["slow"]==""` 条件，`creature.go:463-468`）；bless/curse 同时出现互相抵消（§5.2）。
**注意 [实测]**：VCMI harness 不读 `spellsA`，所以 `spell` 场景（`{"sideA":[[0,100]],"sideB":[[0,100]],"spellsA":{"shield":"advanced"}}`）gohe 结果 `A/6/53+0`，VCMI `A/7/24+0`（即 VCMI 侧无 shield 效果）——这类场景**不能**用来做双方对照，只能做 gohe 回归。

## 6. 胜负判定

```
after each action (or each strike) / at round end:
  aliveA = Σ count(stacks, side=0, alive)   ; aliveB 同理
  if aliveA == 0 and aliveB == 0: winner = "mutual"   # 同归于尽
  elif aliveB == 0: winner = "A"
  elif aliveA == 0: winner = "B"
  elif round >= max_rounds: winner = "timeout"
  else: continue
```

**来源**：
- VCMI `battleIsFinished`（`CBattleInfoCallback.cpp:2408-2442`）：只统计「存活 && 非炮塔 && 非攻城武器」的单位；双方都无 → `BattleSide::NONE`（平局）；一方无 → 另一方胜。**VCMI 没有回合上限**（在 `BattleProcessor::checkBattleStateChanges` 里只查 `battleIsFinished`，`BattleProcessor.cpp:193-209`）。
- gohe `Battle.Run`（`battle.go:846-857`）：`a>0 && bb==0 → "A"`，`bb>0&&a==0 → "B"`，都 0 → `"mutual"`，否则（达到 `max_rounds`）→ `"timeout"`。
- **两边对「平局」的拼写**：gohe `mutual`/`timeout`；VCMI harness 输出 `draw`（`vcmi-1.7.5-quickbattle.trace.cpp:683` 的 `finalResult.winner == NONE ? "draw"`）。
- **VC 规格**：采用 `winner ∈ {"A","B","draw"}`（`draw` 覆盖同时全灭；`timeout` 归入 `draw` 并附 `reason:"max_rounds"`），因为对外契约需要稳定枚举。与 gohe 的 `mutual`/`timeout` 映射见 §7。

## 7. 与 gohe 的关系：复用 / 分叉 / 并行

**结论：并行（parallel development）+ 领养 gohe 作为「确定性基线 oracle」，不 fork、不 merge 代码。** VC 的 T3 实现是 clean-room 新写；gohe 保持不动，用作回归对照的「参考实现」。

### 7.1 三选一的理由

| 选项 | 结论 | 理由 |
|---|---|---|
| **复用**（VC 直接 import gohe 包） | 否 | ① gohe 的 `internal/battlesim` 下各包是 `internal` 包（Go module `github.com/nickhuang99/gohe`，`go.mod:1`），跨模块不可 import；② VC 路线未定（T1 建议 Go clean-room，见 `devdoc/dependency-research.md` §5），把 VC 绑到 gohe 的 Go 内部结构上会让「可替换/可重写」的 clean-room 目标落空；③ README 边界明确「与 gohe 并行互不改动」（`README.md` §边界）。 |
| **分叉**（fork gohe 成 VC 起点） | 否 | ① 分叉后两边修 bug 不再同步（gohe 在活跃演进：HEAD 2026-12-30 06:15，R6 刚加 `gh-demo`）；② 分叉会把 gohe 的「已知简化」冻结成 VC 的负债（无 RNG/无士气幸运/无施法）；③ 与 README「gohe 主线保持不动，VC 做独立化」矛盾。 |
| **并行**（各自独立，用同一场景 JSON + 同种子对照） | **是** | ① 两者共享同一份**数据契约**（§2 场景 JSON 与 gohe `scenario.ParseSpec` 字段同名同义），所以对照可零成本；② 差异被显式登记（§8 对照表 + §9 待定项），而不是靠 fork 隐式继承；③ 只有「数据/公式口径」是共同的，实现语言/结构自由。 |

### 7.2 复用面（只复用「数据与口径」，不复用代码）

| 复用项 | 形式 | 说明 |
|---|---|---|
| 场景 JSON schema | **逐字段兼容** | §2 与 gohe `Spec` 同名；VC 可读 gohe 的 testdata（`complex-demo.json`, `frame-adiado-127-122-19x33.json`）直接跑 |
| 伤害因子名与顺序 | **11+11 名称契约** | `AttackFactorNames` / `DefenseFactorNames`（gohe `damage.go:681-692`）；日志 `factors` 逐项可对 |
| 常量 | 同一组 `gameConfig.json:606-612` 数值 | 0.05/4.0/0.025/0.70；距离惩罚 10 |
| 兵种表 | **同一份 `creatures.json`**（sha256 见 §0） | VC 可照抄数据（数据源自 H3 与 VCMI config，非 GPL 代码） |
| 日志事件类型 | `battle_start/round_start/turn/move/wait/defend/melee/shot/retaliation/round_end/snapshot/result` | gohe `log.go:15-31`；VC 建议同一枚举（外加 `cast`） |

### 7.3 分叉面（VC 有意与 gohe 不同的行为）

| 项 | gohe | VC 规格 | 理由 / 待定 |
|---|---|---|---|
| 随机伤害 | 恒平均 `(min+max)/2` | `seed=0` 平均；`seed≠0` 用 `min(10,qty)` 次掷骰（§5.4） | 对齐 VCMI 黑盒；保留确定性回归模式 |
| 士气 / 幸运 | 不建模 | `seed≠0` 时建模（§5.5） | 对齐 VCMI；[待定] D7（宝物次级 bonus） |
| 施法 `cast` | 无（只有开局 spells） | 定义行动契约（§4.7） | 阶段目标「行动含 cast」；VCMI harness 关施法，暂不可对照（D4） |
| 双格单位开局边缘修正 | 不修（A4=171/B4=185） | **修到最近可站格**（VCMI A4=172/B4=184） | 对齐 VCMI 黑盒实际开局（§3.1）；代价：gohe 基线对照在 5 栈场景有 1 格差 |
| 回合上限 | `max_rounds`（缺省 100）→ `timeout` | 同（保留），但 winner 输出 `draw` + `reason` | 契约稳定；见 §6 |
| 等待队列次序 | 按发起等待的次序 | 同 gohe（[待定] D3：VCMI 为 initiative 升序） | 先与 gohe 对齐，差异登记 D3 |
| 行动选择（AI） | 1-ply greedy（`ChooseAction`） | 可替换策略接口；参照策略 = gohe 同款 | 对照中 VCMI 用 CBattleAI（2 回合模拟），差异是已归因的 A 类来源 |

### 7.4 并行协作的接口纪律

1. gohe 不改：本 run 对 `/home/nick/work/gohe` 零写入（`git status --porcelain` 空 [实测]）；VC 需要的对照二进制构建到 VC 自己的证据目录或 `/tmp`。
2. 场景 JSON 是唯一输入契约；新增字段（`seed`）只能是**可选**，缺省时行为与 gohe 完全一致（向后兼容）。
3. 对照表的每一行都能用 §10 的命令复算；差异必须归因到具体因子（或标 [待定]）。
4. 两边的「已知简化清单」各自维护；冲突时以「实测 VCMI 1.7.5 黑盒」为裁决基准，而不是以任一方代码为准。

## 8. 对照表：gohe vs VCMI 1.7.5（种子 424242）

### 8.0 观测口径与对齐

- **gohe 侧**：`h3sim run --scenario S --trace --log go_S.jsonl`；`snapshot` 的 `phase:"round"` 在第 N 回合**结束后**；`round=0, phase:"start"` 为开局。
- **VCMI trace harness 侧**：`VCMI_QB_TRACE=1 quickbattle_trace S --seed 424242`；`stderr` 的 `SNAP` 行：`round 0 phase begin` 开局，`phase:"start"` 出现在第 R 回合**开始**（等价于第 R-1 回合结束后的状态），`phase:"end"` 为终局。
- **对齐规则**：第 N 行 = gohe `snapshot(round=N, phase=round)` 对 VCMI `SNAP(round=N+1, phase=start)`；N = 终局时取 VCMI `phase:"end"`。VCMI 的 `rounds` 字段 = 终局 `getRound()`（`vcmi-1.7.5-quickbattle.trace.cpp:606-610`），与 gohe 的 `rounds` 同义（都从 1 数）。
- **两套 harness**：`trace`（带 `SNAP` 输出，带 hero `skills/artifacts` 解析）与 `plain`（`/tmp/vcmi_qb/qb/quickbattle`，**只读 hero 的 4 维主属性**，不解析 `skills`/`artifacts`，见 `vcmi-1.7.5-quickbattle.cpp:204-212`）。两者都有非确定性（§8.7）。下表主列用 trace harness 的**单次**运行，并另列 plain 单次；复跑分布见 §8.7。
- **`date` 事实**：全部场景的命令与原始输出在 `t2-evidence/`（`run_all.sh` 一次重生成）。

### 8.1 场景总表（终局结果）

| 场景 | 军队（A / B） | gohe | VCMI 1.7.5 trace | VCMI 1.7.5 plain | 胜负一致? |
|---|---|---|---|---|---|
| `complex`（gohe testdata `complex-demo.json`，5 栈+英雄+神器） | 见 `scen_complex.json` | A / 6 / 228+0 | A / 5 / 253+0 | B / 5 / 0+103 | trace 一致；plain **不一致** |
| `pike` | 100 Pikeman vs 100 Pikeman | B / 8 / 0+20 | A / 7 / 24+0 | A / 7 / 24+0 | **不一致** |
| `dragon` | 20 Titan vs 20 Black Dragon | B / 7 / 0+1 | A / 4 / 7+0 | A / 4 / 5+0 | **不一致** |
| `archer` | 40 Archer vs 40 Halberdier | A / 5 / 28+0 | A / 5 / 26+0 | A / 5 / 26+0 | 一致 |
| `hero` | 100 Pikeman + heroA vs 100 Pikeman + heroB | A / 4 / 61+0 | A / 4 / 66+0 | A / 7 / 24+0 | trace 一致；plain 回合不同 |
| `halberd` | 10 Angel vs 100 Halberdier | A / 2 / 10+0 | A / 2 / 10+0 | A / 2 / 10+0 | 一致 |
| `angel` | 10 Archangel vs 100 Halberdier | A / 1 / 10+0 | A / 1 / 10+0 | A / 1 / 10+0 | 一致 |

（格式：`winner / rounds / aliveA + aliveB`；全部 `--seed 424242`，`seed` 对 gohe 无影响 [实测：场景里加 `seed` 不改结果]。）

**读法**：7 场景里胜负一致 5 个（complex-trace、archer、hero-trace、halberd、angel），不一致 2 个（pike、dragon）。**「同种子 424242 胜负一致」只在部分场景成立**（本版修正 README 里「同种子 424242 胜负一致」的泛述，[实测] 见上表）——这是 [待定] D0 的第一条。

### 8.2 `complex` 逐回合对照

- gohe: `A / 6 / 228+0`；VCMI trace: `A / 5 / 253+0`；VCMI plain: `B / 5 / 0+103`。
- 开局站位：gohe A=`1,35,86,137,171` / B=`15,49,100,151,185`；VCMI A=`1,35,86,137,172` / B=`15,49,100,151,184`（双格边缘修正 1 格，§3.1）。

| 回合后 | gohe 存活 A/B | gohe 总血 A/B | VCMI 存活 A/B | VCMI 总血 A/B |
|---|---|---|---|---|
| 1 | 633/583 | 20846/16503 | 747/398 | 22563/20263 |
| 2 | 455/464 | 17276/12342 | 537/146 | 18354/10383 |
| 3 | 291/154 | 15394/6553 | 283/64 | 15439/7599 |
| 4 | 246/94 | 13627/3220 | 267/30 | 13785/3564 |
| 5 | 230/75 | 13057/846 | 253/0 | 12666/0 |
| 6 | 228/0 | 13015/0 | — | — |

第 1 回合起分歧（gohe B 方剩 583，VCMI 剩 398，差 31.7%）。归因（[实测] 事件流 + [源码]）：① 逐击 RNG（VCMI）vs 平均（gohe）——§5.4；② VCMI 用真 CBattleAI（2 回合模拟、估价、目标切换）vs gohe 的 1-ply greedy；③ VCMI 结算英雄的 8 项技能与 5 件神器全 bonus，gohe 只结算 offence/archery/armorer 三项与主属性/speed。

### 8.3 `pike` 逐回合对照（纯镜像对局，最干净的 RNG 差异观测）

- gohe: `B / 8 / 0+20`；VCMI trace: `A / 7 / 24+0`；VCMI plain: `A / 7 / 24+0`。
- 开局：A=`86`，B=`100`（双方一致）；**第 1 回合**：gohe A `86→90`、B `100→96`（`go_pike.jsonl` 两条 move 事件），VCMI 第 2 回合 `start` 时 A=`90`、B=`96`（一致）；**第 2 回合**：gohe A `90→94`(move 2)、B `96→95` melee；VCMI 第 3 回合 `start` 时 A=`59`、B=`75`（各自走了更远）。注：gohe 的 `move` 事件 `distance` 字段记录的是「所选格到最近敌人格的距离」（`bestD`，`battle.go:660-680`），不是移动步数——VC 规格要求改名为 `move_cost` 并另给 `dist_from_target`（[待定] D3 附注）。

| 回合后 | gohe 存活 A/B | gohe 总血 A/B | VCMI 存活 A/B | VCMI 总血 A/B |
|---|---|---|---|---|
| 1 | 100/100 | 1000/1000 | 100/100 | 1000/1000 |
| 2 | 81/85 | 806/843 | 77/85 | 768/845 |
| 3 | 54/59 | 538/582 | 52/47 | 519/462 |
| 4 | 36/41 | 352/408 | 38/28 | 380/279 |
| 5 | 22/30 | 220/296 | 30/16 | 292/159 |
| 6 | 12/24 | 120/231 | 24/6 | 240/59 |
| 7 | 4/21 | 40/201 | 24/0 | 238/0 |
| 8 | 0/20 | 0/194 | — | — |

**归因**：开局镜像（完全同技能同攻防），唯一系统性差异是 §5.4 的随机伤害与「谁先手/谁先受伤」的级联（the same dmg 公式：`attack_total=1`, `defense_total=0.975`，gohe 第 2 回合 `damage_min=97/damage_max=292` 与公式一致 [实测]）。胜负翻转（gohe B 胜 8 回合 vs VCMI A 胜 7 回合）是 RNG 的级联效应，不是公式差异 —— 这条最能说明「逐回合数值一致无意义、winner 一致率的上界也不是 100%」（`devdoc/battlesim-demo.md` §4 的 259 格 oracle：winner 245/259 = 94.59%）。

### 8.4 `dragon` 逐回合对照

- gohe: `B / 7 / 0+1`；VCMI trace: `A / 4 / 7+0`；VCMI plain: `A / 4 / 5+0`。

| 回合后 | gohe 存活 A/B | gohe 总血 A/B | VCMI 存活 A/B | VCMI 总血 A/B |
|---|---|---|---|---|
| 1 | 13/13 | 3699/3660 | 13/12 | 3822/3489 |
| 2 | 8/8 | 2235/2198 | 9/6 | 2612/1799 |
| 3 | 5/5 | 1329/1322 | 7/2 | 2060/589 |
| 4 | 3/3 | 772/738 | 7/0 | 1932/0 |
| 5 | 2/2 | 424/446 | — | — |
| 6 | 1/2 | 146/302 | — | — |
| 7 | 0/1 | 0/158 | — | — |

**归因**：① 互相 `HATE` 50%（titan→blackDragon、blackDragon→titan）两边都计对了（gohe `hate_creature=0.5` [实测]）；② **Black Dragon 是双格 + 龙息（TWO_HEX_ATTACK_BREATH）+ 魔法免疫 5 级（`dungeon.json` abilities）**，gohe 不建模龙息/免疫——但本场景只有 1 敌栈，龙息不额外命中，所以主差异仍是 RNG + 双格站位（`-7.7%` 第 1 回合 B 方）。③ 第 1 回合 B 方 VCMI=12 vs gohe=13（VCMI 多掉 1 条龙）——归因以「RNG + AI 站位差」为主，不逐事件裁断 [待定] D9。

### 8.5 `hero` 逐回合对照（英雄块差异）

- gohe: `A / 4 / 61+0`；VCMI trace: `A / 4 / 66+0`；VCMI plain（不解析 skills/artifacts）: `A / 7 / 24+0`。

| 回合后 | gohe 存活 A/B | gohe 总血 A/B | VCMI 存活 A/B | VCMI 总血 A/B |
|---|---|---|---|---|
| 1 | 100/100 | 1000/1000 | 100/100 | 1000/1000 |
| 2 | 77/57 | 764/568 | 77/57 | 766/562 |
| 3 | 65/23 | 644/222 | 66/5 | 660/43 |
| 4 | 61/0 | 610/0 | 66/0 | 654/0 |

**归因**：① 两边都用 `attack/defense` 4 维 + offence/archery/armorer 三项（第 2 回合几乎逐位相同：77/57 vs 77/57）；② 第 3 回合起分歧（gohe B 剩 23，VCMI 剩 5）来自 VCMI 侧额外的 5 项技能（leadership/luck/tactics/earthMagic/pathfinding）与宝物的次级 bonus（士气/幸运掷骰）；③ plain harness 不读 skills/artifacts → 退化成无英雄加成的 100v100（7 回合 24 存活），正好说明「VCMI 侧 hero 块解析范围不同会给出完全不同的结果」。

### 8.6 `archer` / `halberd` / `angel` 逐回合对照

`archer`（40 Archer vs 40 Halberdier）：gohe `A/5/28+0` vs VCMI trace `A/5/26+0`。

| 回合后 | gohe 存活 A/B | gohe 总血 A/B | VCMI 存活 A/B | VCMI 总血 A/B |
|---|---|---|---|---|
| 1 | 40/30 | 400/295 | 40/35 | 400/342 |
| 2 | 40/19 | 400/190 | 40/22 | 400/217 |
| 3 | 32/10 | 318/100 | 30/10 | 294/94 |
| 4 | 29/3 | 282/26 | 26/3 | 259/23 |
| 5 | 28/0 | 274/0 | 26/0 | 252/0 |

归因：① 远程距离惩罚 `range_penalties=0.5`（gohe：贴身之后 archer 近战/反击受 0.5，距离 >10 的射击不受，§5.3 [实测]）；② RNG（第 1 回合 B 方 30 vs 35 = 14%）；③ **Arc/Archer 的 `archery` 技能双方均无（无英雄）**，所以第 1-2 回合的 gohe 射击 `atk 1.05` 来自 `skill` 因子（攻 6 vs 防 5 → 0.05）[实测]。

`halberd`（10 Angel vs 100 Halberdier）：gohe `A/2/10+0` vs VCMI trace `A/2/10+0`；第 1 回合 gohe 存活 10/13 总血 1839/125，VCMI 10/13 1978/125（差 175 HP 在 A 方 —— RNG：gohe 反击 875 固定（`damage_min/最大` 实测 875/875），VCMI 走 `getActualDamage` 在 [875,875] 区间内定值；175 的差来自 VCMI 第 1 回合 `Halberdier->Angel` 的 161 伤害 vs VCMI 侧的随机伤害量 [推断，需事件级日志]）。第 2 回合 gohe A 方 10 Archangel 全灭 B；VCMI 同样第 2 回合结束（`phase:"end"` round 2，A 存活 10，HP 1978）。

`angel`（10 Archangel vs 100 Halberdier）：gohe `A/1/10+0`；VCMI `A/1/10+0`；双方第 1 回合全灭 B（Archangel 攻 30 vs 防 5 → `attack_total=2.25`，`base 500` → 1125，cap 到 `100*10/10`? no cap → gohe `damage_min=1125` [实测]；VCMI 同样 1 回合）。

### 8.7 复跑分布（同 seed 424242 的重复运行）[实测]

`repeats.txt`（5 次 × 每个场景 × trace/plain）：**VCMI 同 seed 不稳定**：

| 场景 | trace harness（5 次） | plain harness（5 次） |
|---|---|---|
| `angel` | A/1/10 稳定 ×5 | A/1/10 稳定 ×5 |
| `archer` | A/5/26 ×3, A/5/23 ×1, A/6/20 ×1 | A/5/26 ×4, A/5/28 ×1 |
| `complex` | A/5/253 ×4, A/10/26 ×1 | B/5/0+103 稳定 ×5 |
| `dragon` | A/4/5 ×4, A/5/4 ×1 | A/4/5 ×4, A/4/7 ×1 |
| `hero` | A/4/63 ×4, A/4/65 ×1 | A/7/24 稳定 ×5 |
| `pike` | A/7/24 稳定 ×5 | A/7/24 ×3, A/7/29 ×1, A/6/34 ×1 |

再测（`repeats_noaslr.txt`，`setarch -R` 关闭 ASLR，5 次）：`angel`/`archer`/`dragon`/`hero`/`pike` 各自 5 次完全一致，`complex` 出现 `A/5/253 ×1, A/6/266 ×4`。→ **ASLR 不能消除非确定性**（[实测]），说明非确定性来自运行期状态（时间/线程 hash/RNG 序列），不是地址随机。另有一次 `sleep 1.1s` 间隔的 8 次 `dragon` 复跑：`A/4/5 ×3, A/4/7 ×1, A/5/4 ×1, B/5/3 ×2` —— 时间间隔也改结果（[实测]）。
→ **结论**：VCMI 1.7.5 + 本 harness 的「同 seed 复现」不是逐位确定的；对照时只能比**分布/共识**（多跑取众数），不能比单次数字的精确相等。[待定] D6。

### 8.8 差异归因汇总（可测项）

| # | 差异类 | 实测表现（本表） | 根因 | 归类 |
|---|---|---|---|---|
| A1 | 逐击随机伤害 vs 平均 | 从第 1 回合起所有场景存活/血量都有 5~40% 级差（如 complex 第 1 回合 B 583 vs 398 = 31.7%） | §5.4：VCMI 逐击 `min(10,qty)` 次掷骰；gohe 平均 | 公式口径差（VC: 由 `seed` 切换） |
| A2 | AI 深度 | 走位/目标选择不同（complex VCMI 首回合 Swordman 贴到 55，gohe 158 [旧证据]） | VCMI CBattleAI 1-ply + 2 回合模拟（`BattleAI.cpp:125-127`），gohe 1-ply greedy | 策略层（VC: 可替换策略，非公式） |
| A3 | 英雄技能/神器范围 | `hero` 场景第 3 回合起差（gohe 23 vs VCMI 5）；`complex` plain vs trace 胜负相反 | gohe 只结算 3 项技能+主属性+speed；VCMI 全 28 技能 + 神器全 bonus → 士气/幸运/战术等 | 数据范围差（VC: 按 §2.2 全量或显式声明） |
| A4 | 双格单位开局站位 | complex 开局 A4 171 vs 172、B4 185 vs 184 | VCMI `getAvailableHex`→`getClosestTile` 边缘修正（`CBattleInfoCallback.cpp:1625`） | 站位规则（VC: 采纳 VCMI） |
| A5 | 等待队列次序 | 本表未见触发（各场景 waits 少） | VCMI `WAIT` 段按 initiative 升序（`CBattleInfoCallback.cpp:476`）；gohe 按等待次序 | [待定] D3 |
| A6 | 战场尺寸/障碍/战术阶段 | 本表未涉及（全部 17×11 无 frame/无 tactics） | gohe 支持 `frame`/`width`/障碍；VCMI harness 固定 17×11、无战术阶段 | 范围差（VC: frame 作为扩展） |
| A7 | 施法 | 本表双方均无 cast（VCMI harness `enableSpellsUsage=false`） | §4.7 | [待定] D4 |
| A8 | 同 seed 不稳定 | §8.7 | `CRandomGenerator::getDefault()` 的 thread_local 种子来自 `hash(thread::id)*time()`（`CRandomGenerator.cpp:47-52`）等运行期状态 | [待定] D6 |

## 9. 待定项（open items）

| ID | 题目 | 现状 / 选项 | 影响 / 建议 |
|---|---|---|---|
| **D0** | 「同种子 424242 胜负一致」是否作为验收口径 | **实测反例**：7 场景 2 个胜负翻转（pike：gohe B 胜 / VCMI A 胜；dragon：gohe B 胜 / VCMI A 胜）；README 原话「同种子 424242 胜负一致」不成立（除非换场景/换 harness/多跑取众数） | 建议 T3 验收改为**场景集级**口径：winner 一致率 ≥ 90% + rounds ±2 ≥ 95%（口径来自 259 格 oracle `battlesim-demo.md` §4；复算命令见 §10）；「逐回合数值一致」不作验收 |
| **D1** | 场景 JSON 未知字段：忽略（gohe 现状）还是拒绝（VC 建议） | gohe `ParseSpec` 忽略（[实测]） | 建议 VC **拒绝**（fail loud）——但为了读取 gohe testdata 需保留可选字段白名单；冲突时以「白名单 + 未知拒绝」 |
| **D2** | 双格单位开局边缘修正是否进 VC | VCMI 实测修正（172/184）；gohe 不修（171/185） | 建议**进 VC**（对齐黑盒）；代价：gohe 对照差 1 格，需在表中注明 |
| **D3** | 等待队列次序 & 同速出手优先 | VCMI：`CMP_stack` 第 0 回合攻方优先，其余按 `sideThatLastMoved` 交替；WAIT 段 initiative 升序。gohe：固定 A 先、WAIT 按等待次序 | 需用专门小场景实测（如 2 个同速栈互等）再裁；本版 VC 先照 gohe |
| **D4** | `cast` 的完整契约（伤害法术、buff 持续 N_TURNS、抗魔） | 本版只定「每回合 1 次/方、mana、开局 7 法术复用」 | 需 VCMI harness 开 `enableSpellsUsage=true` + 带 spellbook 英雄做黑盒对照 |
| **D5** | slayer 的 `SlayerLevelPower` 全 0 | gohe `damage.go:396`；VCMI `getActorAttackSlayer`（`DamageCalculator.cpp:156-186`）取 `getLevelPower(spLevel)` | 需查 `config/spells/timed.json:1058-1110` 的 slayer power 并修正 |
| **D6** | VCMI 同 seed 不稳定的根因 + VC 的 PRNG 契约 | §8.7：同 seed 多次跑不同；ASLR 关闭不消 | 建议 VC 的 `seed` 只承诺**分布一致**（伤害掷骰 `min(10,qty)` × `[dmin,dmax]`），不承诺与 VCMI 逐位一致；去 VCMI 侧定位根因另立任务 |
| **D7** | 宝物次级 bonus（MORALE/LUCK/法术）是否纳入 | gohe `ArtifactCatalog` 只有主属性+speed | 与 §5.5 一起裁：若启用士气/幸运，神器必须给 MORALE/LUCK bonus，否则 hero 场景仍不一致 |
| **D8** | 未建模的生物特技（first strike、fire shield、吸血、龙息、death blow、双击概率、抗魔） | gohe 不建模；VCMI 有 | 按「黑盒对照出现差异才加」的顺序逐一立项；本版列为 non-goal |
| **D9** | `dragon` 场景第 1 回合 Titan 是否射击（VCMI B=12 vs gohe 13） | [推断] 是 AI 走位 + RNG；未逐事件对 | 需要 VCMI trace 的事件级日志（目前只有 SNAP）才能裁 |
| **D10** | `max_rounds` 在 VCMI 侧无对应 | VCMI 不设上限 | VC 保留 `max_rounds`（防死循环），输出 `draw`+`reason:"max_rounds"` |

## 10. 复算命令（全部可照跑）

**一次性重生成全部证据（6 场景 × gohe + VCMI trace/plain）**：

```bash
bash /home/nick/.gopi/sessions/01a2c4a0-7f89-7b19-9265-4a30c60e02d1/run_all.sh \
     /home/nick/.gopi/sessions/01a2c4a0-7f89-7b19-9265-4a30c60e02d1/t2-evidence
```

（`run_all.sh`：`go build -o $OUT/h3sim ./cmd/h3sim`（在 `/home/nick/work/gohe` 只读构建到 `$OUT`）→ 写 6 个场景 JSON → gohe `--trace` → VCMI trace harness + plain harness `--seed 424242`。输出末段打印各场景 `winner rounds aliveA aliveB`。）

**单个场景复跑（gohe + VCMI）**：

```bash
EV=/home/nick/.gopi/sessions/01a2c4a0-7f89-7b19-9265-4a30c60e02d1/t2-evidence
$EV/h3sim run --scenario $EV/scen_pike.json --trace --log /tmp/go_pike.jsonl
cd /tmp/vcmi_qb/build/bin && \
  VCMI_QB_TRACE=1 XDG_DATA_HOME=/tmp/vcmi_qb/run XDG_CONFIG_HOME=/tmp/vcmi_qb/run/cfg \
  SDL_AUDIODRIVER=dummy LD_LIBRARY_PATH=/tmp/vcmi_qb/build/bin timeout 200 \
  /home/nick/.gopi/sessions/01a2bb7a-ff5a-741b-992c-18419f137171/harness/quickbattle_trace $EV/scen_pike.json \
  --seed 424242 2>/tmp/vcmi_pike.err | tail -1
grep '^SNAP' /tmp/vcmi_pike.err | cut -c1-160
```

**逐回合对齐表（§8.2~8.6 的表格数字）**：

```bash
python3 - <<'PY'
import json
E="/home/nick/.gopi/sessions/01a2c4a0-7f89-7b19-9265-4a30c60e02d1/t2-evidence"
def vcmi_after(p):
    d={}; end=None
    for line in open(p):
        if line.startswith("SNAP "):
            s=json.loads(line[5:])
            if s["phase"]=="start" and s["round"]>=2: d[s["round"]-1]=(s["aliveA"],s["aliveB"],s["hpA"],s["hpB"])
            if s["phase"]=="end": end=(s["round"],s["aliveA"],s["aliveB"],s["hpA"],s["hpB"])
    if end: d[end[0]]=(end[1],end[2],end[3],end[4])
    return d
def go_after(p):
    d={}
    for line in open(p):
        e=json.loads(line)
        if e.get("type")=="snapshot" and e["round"]>0:
            d[e["round"]]=(e["snap_alive_a"],e["snap_alive_b"],e["total_hp_a"],e["total_hp_b"])
    return d
for s in ("complex","pike","dragon","archer","hero","halberd","angel"):
    V=vcmi_after(f"{E}/vcmi_{s}_trace.err"); G=go_after(f"{E}/go_{s}.jsonl")
    print("==",s)
    for n in sorted(set(V)|set(G)): print(n,"G",G.get(n),"V",V.get(n))
PY
```

**同 seed 复跑分布（§8.7）**：

```bash
bash /home/nick/.gopi/sessions/01a2c4a0-7f89-7b19-9265-4a30c60e02d1/t2-evidence/repeats.sh \
     /home/nick/.gopi/sessions/01a2c4a0-7f89-7b19-9265-4a30c60e02d1/t2-evidence 5
bash /home/nick/.gopi/sessions/01a2c4a0-7f89-7b19-9265-4a30c60e02d1/t2-evidence/repeats_aslr.sh \
     /home/nick/.gopi/sessions/01a2c4a0-7f89-7b19-9265-4a30c60e02d1/t2-evidence 5
```

**公式/常量核对（§5）**：

```bash
grep -n "attackPointDamageFactor\|defensePointDamageFactor" /tmp/vcmi_qb/vcmi-1.7.5-src/config/gameConfig.json
grep -n "BATTLE_SHOOTING_PENALTY_DISTANCE" /tmp/vcmi_qb/vcmi-1.7.5-src/lib/constants/NumericConstants.h
grep -n "getActualDamage" -A 16 /tmp/vcmi_qb/vcmi-1.7.5-src/lib/battle/BattleInfo.cpp
sed -n 493,520p /home/nick/work/gohe/internal/battlesim/damage/damage.go    # 因子顺序（gohe 侧）
```

**gohe 未被修改的证明**：

```bash
git -C /home/nick/work/gohe status --porcelain   # 期望输出为空
git -C /home/nick/work/gohe rev-parse HEAD       # 886a655b44c6d5e13c70649f7b18685e3c3c5148
```

## 11. 本仓改动与证据清单

- 本仓（VC clone ground）：`devdoc/quickbattle-spec.md`（本文件）。无实现代码、无 gohe 改动、无 VCMI 源码。
- 证据（会话目录，不入仓）：`run_all.sh`、`repeats.sh`、`repeats_aslr.sh`；`t2-evidence/{scen_*.json, go_*.jsonl, go_*.out.json, vcmi_*_trace.err, vcmi_*_trace.out.json, vcmi_*_plain.out.json, repeats.txt, repeats_noaslr.txt, tables.md}`。



## 11. nick 2026-12-30 视窗与编队裁定（覆盖本规格的视窗/排布部分）

> 本节为 nick 最新设计裁定，优先级高于前文任何视窗/排布假设；T3/T4 按此执行。

1. **统一视窗**：不再单独开战术视窗。战略地图的视窗同时承担战略与战术显示，任意平滑滑动，窗口大小即战术大小（战略窗口 = 战术窗口）。
2. **英雄与编队格数**：英雄占 1 格 + 7 兵；大单位占 2 格 → 极限 15 格；小单位占 1 格 → 极限 8 格。
3. **位置与队形**：排布按战略地图空位；行军队形决定行进与战斗位置；相邻 / swap 对调作为后续能力（放得下为前提）。
4. **交付节奏**：先做起来、先做出一个能够看得到的 Demo，再评估。T3 提供最小可复算战斗核心；T4 在统一视窗中给出可见 Demo，优先于全量功能。
