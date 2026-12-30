# VC T3 对照报告：VC 确定性核心 vs gohe 基线 vs VCMI 1.7.5（种子 424242）

> 生成命令：`go run ./cmd/vcqb-compare -root . -out devdoc/t3-comparison.md`（数字全部由本命令重算）。
> VC 侧为确定性模式（seed=0，逐击 `(min+max)/2`），与 gohe 基线逐场景逐栈比对；VCMI 1.7.5 的数字是 T2 实测（devdoc/quickbattle-spec.md §8，同种子 424242，自身同种子也不稳定，§8.7）。

## 1. 逐场景结果表（winner / rounds / aliveA+aliveB）

| 场景 | VC seed=0 | gohe 基线 | 一致? | VCMI 1.7.5 trace | VCMI plain |
|---|---|---|---|---|---|
| angel | A/1/10+0 | A/1/10+0 | ✅ | A/1/10+0 | A/1/10+0 |
| archer | A/5/28+0 | A/5/28+0 | ✅ | A/5/26+0 | A/5/26+0 |
| complex | A/7/88+0 (默认) / A/6/228+0 (no_edge_fix) | A/6/228+0 | ✅(no_edge_fix) / 1 格差(默认) | A/5/253+0 | B/5/0+103 |
| dragon | B/7/0+1 | B/7/0+1 | ✅ | A/4/7+0 | A/4/5+0 |
| halberd | A/2/10+0 | A/2/10+0 | ✅ | A/2/10+0 | A/2/10+0 |
| hero | A/4/61+0 | A/4/61+0 | ✅ | A/4/66+0 | A/7/24+0 |
| pike | B/8/0+20 | B/8/0+20 | ✅ | A/7/24+0 | A/7/24+0 |
| spell | A/6/53+0 | （T2 无基线） | n/a | （T2 未测） | （T2 未测） |

**VC seed=0（gohe 兼容模式 no_edge_fix）与 gohe 基线 7/7 一致**（逐栈 qty/hp/pos 也在 `internal/qb/baseline_test.go` 里断言）；默认 EdgeFix 下 complex 与 gohe 相差 1 格开场站位（对齐 VCMI，见 §3 A4）。

注：`complex` 的 gohe 基线用 `no_edge_fix:true`（gohe 不做双格边缘修正，A4=171/B4=185）；VC 默认 `EdgeFix=true` 对齐 VCMI（A4=172/B4=184），见 §3。`spell` 场景 T2 只测了 gohe（A/6/53+0），VC 逐字一致；VCMI harness 不读 `spellsA`，不参与对照。

## 2. 逐回合总血/存活对照（VC vs gohe 基线，complex / pike）

### complex

| 回合后 | VC 存活 A/B | VC 总血 A/B | gohe 存活 A/B | gohe 总血 A/B |
|---|---|---|---|---|
| 1 | 633/583 | 20846/16503 | 633/583 | 20846/16503 |
| 2 | 455/464 | 17276/12342 | 455/464 | 17276/12342 |
| 3 | 291/154 | 15394/6553 | 291/154 | 15394/6553 |
| 4 | 246/94 | 13627/3220 | 246/94 | 13627/3220 |
| 5 | 230/75 | 13057/846 | 230/75 | 13057/846 |
| 6 | 228/0 | 13015/0 | 228/0 | 13015/0 |

### pike

| 回合后 | VC 存活 A/B | VC 总血 A/B | gohe 存活 A/B | gohe 总血 A/B |
|---|---|---|---|---|
| 1 | 100/100 | 1000/1000 | 100/100 | 1000/1000 |
| 2 | 81/85 | 806/843 | 81/85 | 806/843 |
| 3 | 54/59 | 538/582 | 54/59 | 538/582 |
| 4 | 36/41 | 352/408 | 36/41 | 352/408 |
| 5 | 22/30 | 220/296 | 22/30 | 220/296 |
| 6 | 12/24 | 120/231 | 12/24 | 120/231 |
| 7 | 4/21 | 40/201 | 4/21 | 40/201 |
| 8 | 0/20 | 0/194 | 0/20 | 0/194 |

## 3. 与 VCMI 1.7.5 的差异归因（逐项）

| # | 差异类 | 实测表现 | T3 归因 / VC 处置 |
|---|---|---|---|
| A1 | 逐击随机伤害 vs 平均 | 所有场景第 1 回合起 5~40% 级差（complex 第 1 回合 B 583 vs 398） | VCMI `getActualDamage` 逐击 `n=min(10,qty)` 次 `[dmin,dmax]` 均匀掷骰取整；gohe/VC seed=0 用 `(min+max)/2`。VC seed!=0 实现同一掷骰形状（SplitMix64，分布一致、不承诺与 VCMI 逐位一致，D6） |
| A2 | AI 深度 | 走位/目标选择不同（complex 首回合 VCMI 贴位不同） | VCMI CBattleAI 1-ply + 2 回合模拟；VC 默认 GreedyPolicy 复刻 gohe 1-ply greedy（可替换 Policy 接口） |
| A3 | 英雄技能/神器范围 | hero 场景第 3 回合起差（gohe 23 vs VCMI 5）；complex plain vs trace 胜负相反 | gohe/VC 只结算主角三技能 offence/archery/armorer + 主属性 + speed；VCMI 全 28 技能 + 神器全 bonus（leadership/luck → 士气幸运掷骰）。VC 与 gohe 同口径以保住确定性基线 |
| A4 | 双格单位开局站位 | complex 开局 gohe A4=171/B4=185 vs VCMI A4=172/B4=184 | VCMI `getAvailableHex→getClosestTile` 边缘修正；VC 默认 EdgeFix=true 对齐 VCMI，`no_edge_fix:true` 回到 gohe 基线（testdata/complex 基线即该模式） |
| A5 | 等待队列次序 | 本场景集未触发 | gohe/VC：等待者按等待次序进入本轮末尾；VCMI：WAIT 段 initiative 升序（D3） |
| A6 | 战场尺寸/障碍/战术阶段 | 本场景集未涉及 | VC 支持 width/height 自定义（非 17×11 用 scaledLayouts）与 obstacles；VCMI harness 固定 17×11 |
| A7 | 施法 cast | VCMI harness enableSpellsUsage=false，双方均无 cast | VC 定义了 cast 行动契约（每回合 1 次/方、固定 mana、7 法术复用 SpellBonus）并用脚本 CastRules + 单测验证；不与 VCMI 对照（D4） |
| A8 | 同 seed 不稳定 | VCMI 同 seed 5 次复跑结果不同（§8.7） | VC 自身完全确定（同 seed 同结果，TestRandomSeedReproducible）；VCMI 侧根因未定（D6） |
| A9 | 胜负翻转（pike/dragon） | pike: gohe B 胜 / VCMI A 胜；dragon: gohe B 胜 / VCMI A 胜 | A1+A2 级联，不是公式差异：同场景公式因子逐项一致（§5.3 算例 1/2 用 gohe 日志实测值逐位复现） |

## 4. VC 公式逐位核对（可手算算例）

- `pike` 第 2 回合 `Pikeman->Pikeman`：`dmin=97 dmax=292 avg=194`（`defense_total=0.975`，`floor(100*0.975)=97`, `floor(300*0.975)=292`）——单测 `TestFormulaPikeCase`。
- `halberd` 第 1 回合 `Halberdier->Angel`：`129..194 avg=161`（IEEE754：`200*0.6499999999999999=129.99999999999997→129`）；反击 `Angel->Halberdier`：`875`——单测 `TestFormulaHalberdCase`。
- 11+11 因子名与顺序：`TestFactorNamesAndOrder` 钉死；`hate_creature=0.5`（Titan↔Black Dragon）`TestHateFactor`；远程距离惩罚 10 格 / 射手近战 0.5：`TestRangePenalties`。
- 随机模式掷骰次数 `n=min(10,qty)`、等区间不掷骰、越界检查：`TestRandomModeDice`。

## 5. 8/15 格编队与战略空位映射（nick 2026-12-30 裁定）

- 编队容器 `qb.Formation`：英雄 1 格 + 7 栈；小单位 1 格 → 8 格上限，双格单位 2 格 → 15 格上限；超限返回 `ErrFormationFull`（`testdata/formation` 单测 `TestFormationEnvelope`）。
- 行军队形 `"col"` / `"row"` 决定按列/按行填充顺序（`TestFormationMarchOrder`）；战略空位 -> 战斗格映射 `BattleHexFromStrategic`（`TestStrategicCellToBattleHex`）。
- 相邻 swap 接口 `Formation.Swap(a,b)`：必须相邻且占地数相同时才交换，否则 `ErrSwapNotAdjacent` / `ErrSwapOccluded`，编队不变（`TestSwapAdjacent`）。

## 6. 复算命令

```bash
cd <VC repo root>   # 本 run 的 clone ground: /home/nick/workspace/01a2c547-c49a-7891-9ee4-f8250dadd9c5
go test ./... -count=1
go run ./cmd/vcqb-compare -root . -out devdoc/t3-comparison.md
go run ./cmd/vcqb testdata/scenarios/scen_pike.json        # 逐步战报
go run ./cmd/vcqb -json testdata/scenarios/scen_pike.json  # 结果 JSON
```
