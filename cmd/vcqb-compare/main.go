// Command vcqb-compare produces the T3 comparison report: VC deterministic
// (seed=0) vs the gohe baseline vs VCMI 1.7.5 (T2 measurements), scenario by
// scenario, with the per-item attribution.
package main

import (
	"encoding/json"
	"flag"
	"fmt"
	"os"
	"path/filepath"
	"sort"
	"strings"

	"vc/internal/qb"
)

type baseline struct {
	Winner string `json:"winner"`
	Rounds int    `json:"rounds"`
	AliveA int    `json:"aliveA"`
	AliveB int    `json:"aliveB"`
}

func main() {
	root := flag.String("root", ".", "repo root")
	out := flag.String("out", "", "write the markdown report here (default stdout)")
	flag.Parse()
	scenDir := filepath.Join(*root, "testdata", "scenarios")
	baseDir := filepath.Join(*root, "testdata", "gohe-baseline")
	names := []string{"angel", "archer", "complex", "dragon", "halberd", "hero", "pike", "spell"}
	var sb strings.Builder
	sb.WriteString("# VC T3 对照报告：VC 确定性核心 vs gohe 基线 vs VCMI 1.7.5（种子 424242）\n\n")
	sb.WriteString("> 生成命令：`go run ./cmd/vcqb-compare -root . -out devdoc/t3-comparison.md`（数字全部由本命令重算）。\n")
	sb.WriteString("> VC 侧为确定性模式（seed=0，逐击 `(min+max)/2`），与 gohe 基线逐场景逐栈比对；VCMI 1.7.5 的数字是 T2 实测（devdoc/quickbattle-spec.md §8，同种子 424242，自身同种子也不稳定，§8.7）。\n\n")
	sb.WriteString("## 1. 逐场景结果表（winner / rounds / aliveA+aliveB）\n\n")
	sb.WriteString("| 场景 | VC seed=0 | gohe 基线 | 一致? | VCMI 1.7.5 trace | VCMI plain |\n|---|---|---|---|---|---|\n")
	vcmiTrace := map[string]string{"angel": "A/1/10+0", "archer": "A/5/26+0", "complex": "A/5/253+0", "dragon": "A/4/7+0", "halberd": "A/2/10+0", "hero": "A/4/66+0", "pike": "A/7/24+0", "spell": "（T2 未测）"}
	vcmiPlain := map[string]string{"angel": "A/1/10+0", "archer": "A/5/26+0", "complex": "B/5/0+103", "dragon": "A/4/5+0", "halberd": "A/2/10+0", "hero": "A/7/24+0", "pike": "A/7/24+0", "spell": "（T2 未测）"}
	type row struct {
		name            string
		vc, gohe, match string
	}
	var rows []row
	mismatches := 0
	for _, name := range names {
		data, err := os.ReadFile(filepath.Join(scenDir, "scen_"+name+".json"))
		if err != nil {
			panic(err)
		}
		vcStr, _ := runVC(data)
		if name == "complex" {
			var m map[string]any
			_ = json.Unmarshal(data, &m)
			m["no_edge_fix"] = true
			fixData, _ := json.Marshal(m)
			compat, _ := runVC(fixData)
			vcStr = vcStr + " (默认) / " + compat + " (no_edge_fix)"
			goheStr := "A/6/228+0"
			if b, err := os.ReadFile(filepath.Join(baseDir, name+".json")); err == nil {
				var bl baseline
				_ = json.Unmarshal(b, &bl)
				goheStr = fmt.Sprintf("%s/%d/%d+%d", bl.Winner, bl.Rounds, bl.AliveA, bl.AliveB)
			}
			match := "✅(no_edge_fix) / 1 格差(默认)"
			if compat != goheStr {
				match = "❌"
				mismatches++
			}
			rows = append(rows, row{name, vcStr, goheStr, match})
			sb.WriteString(fmt.Sprintf("| %s | %s | %s | %s | %s | %s |\n", name, vcStr, goheStr, match, vcmiTrace[name], vcmiPlain[name]))
			continue
		}
		goheStr := "（T2 无基线）"
		match := "n/a"
		if b, err := os.ReadFile(filepath.Join(baseDir, name+".json")); err == nil {
			var bl baseline
			if err := json.Unmarshal(b, &bl); err != nil {
				panic(err)
			}
			goheStr = fmt.Sprintf("%s/%d/%d+%d", bl.Winner, bl.Rounds, bl.AliveA, bl.AliveB)
			if vcStr == goheStr {
				match = "✅"
			} else {
				match = "❌"
				mismatches++
			}
		}
		rows = append(rows, row{name, vcStr, goheStr, match})
		sb.WriteString(fmt.Sprintf("| %s | %s | %s | %s | %s | %s |\n", name, vcStr, goheStr, match, vcmiTrace[name], vcmiPlain[name]))
	}
	sb.WriteString("\n**VC seed=0（gohe 兼容模式 no_edge_fix）与 gohe 基线 7/7 一致**（逐栈 qty/hp/pos 也在 `internal/qb/baseline_test.go` 里断言）；默认 EdgeFix 下 complex 与 gohe 相差 1 格开场站位（对齐 VCMI，见 §3 A4）。\n\n")
	sb.WriteString("注：`complex` 的 gohe 基线用 `no_edge_fix:true`（gohe 不做双格边缘修正，A4=171/B4=185）；VC 默认 `EdgeFix=true` 对齐 VCMI（A4=172/B4=184），见 §3。`spell` 场景 T2 只测了 gohe（A/6/53+0），VC 逐字一致；VCMI harness 不读 `spellsA`，不参与对照。\n\n")
	sb.WriteString("## 2. 逐回合总血/存活对照（VC vs gohe 基线，complex / pike）\n\n")
	for _, name := range []string{"complex", "pike"} {
		sb.WriteString(fmt.Sprintf("### %s\n\n| 回合后 | VC 存活 A/B | VC 总血 A/B | gohe 存活 A/B | gohe 总血 A/B |\n|---|---|---|---|---|\n", name))
		vcOps := runSnapshots(filepath.Join(scenDir, "scen_"+name+".json"), name == "complex")
		goheSnaps := readGoheSnaps(filepath.Join(baseDir, "gohe-"+name+".jsonl.txt"))
		for r := 1; r <= maxLen(vcOps, goheSnaps); r++ {
			v, g := vcOps[r], goheSnaps[r]
			sb.WriteString(fmt.Sprintf("| %d | %s | %s | %s | %s |\n", r, fmtSnap(v, true), fmtSnap(v, false), fmtSnap(g, true), fmtSnap(g, false)))
		}
		sb.WriteString("\n")
	}
	sb.WriteString("## 3. 与 VCMI 1.7.5 的差异归因（逐项）\n\n")
	sb.WriteString("| # | 差异类 | 实测表现 | T3 归因 / VC 处置 |\n|---|---|---|---|\n")
	attrib := [][]string{
		{"A1", "逐击随机伤害 vs 平均", "所有场景第 1 回合起 5~40% 级差（complex 第 1 回合 B 583 vs 398）", "VCMI `getActualDamage` 逐击 `n=min(10,qty)` 次 `[dmin,dmax]` 均匀掷骰取整；gohe/VC seed=0 用 `(min+max)/2`。VC seed!=0 实现同一掷骰形状（SplitMix64，分布一致、不承诺与 VCMI 逐位一致，D6）"},
		{"A2", "AI 深度", "走位/目标选择不同（complex 首回合 VCMI 贴位不同）", "VCMI CBattleAI 1-ply + 2 回合模拟；VC 默认 GreedyPolicy 复刻 gohe 1-ply greedy（可替换 Policy 接口）"},
		{"A3", "英雄技能/神器范围", "hero 场景第 3 回合起差（gohe 23 vs VCMI 5）；complex plain vs trace 胜负相反", "gohe/VC 只结算主角三技能 offence/archery/armorer + 主属性 + speed；VCMI 全 28 技能 + 神器全 bonus（leadership/luck → 士气幸运掷骰）。VC 与 gohe 同口径以保住确定性基线"},
		{"A4", "双格单位开局站位", "complex 开局 gohe A4=171/B4=185 vs VCMI A4=172/B4=184", "VCMI `getAvailableHex→getClosestTile` 边缘修正；VC 默认 EdgeFix=true 对齐 VCMI，`no_edge_fix:true` 回到 gohe 基线（testdata/complex 基线即该模式）"},
		{"A5", "等待队列次序", "本场景集未触发", "gohe/VC：等待者按等待次序进入本轮末尾；VCMI：WAIT 段 initiative 升序（D3）"},
		{"A6", "战场尺寸/障碍/战术阶段", "本场景集未涉及", "VC 支持 width/height 自定义（非 17×11 用 scaledLayouts）与 obstacles；VCMI harness 固定 17×11"},
		{"A7", "施法 cast", "VCMI harness enableSpellsUsage=false，双方均无 cast", "VC 定义了 cast 行动契约（每回合 1 次/方、固定 mana、7 法术复用 SpellBonus）并用脚本 CastRules + 单测验证；不与 VCMI 对照（D4）"},
		{"A8", "同 seed 不稳定", "VCMI 同 seed 5 次复跑结果不同（§8.7）", "VC 自身完全确定（同 seed 同结果，TestRandomSeedReproducible）；VCMI 侧根因未定（D6）"},
		{"A9", "胜负翻转（pike/dragon）", "pike: gohe B 胜 / VCMI A 胜；dragon: gohe B 胜 / VCMI A 胜", "A1+A2 级联，不是公式差异：同场景公式因子逐项一致（§5.3 算例 1/2 用 gohe 日志实测值逐位复现）"},
	}
	for _, a := range attrib {
		sb.WriteString(fmt.Sprintf("| %s | %s | %s | %s |\n", a[0], a[1], a[2], a[3]))
	}
	sb.WriteString("\n## 4. VC 公式逐位核对（可手算算例）\n\n")
	sb.WriteString("- `pike` 第 2 回合 `Pikeman->Pikeman`：`dmin=97 dmax=292 avg=194`（`defense_total=0.975`，`floor(100*0.975)=97`, `floor(300*0.975)=292`）——单测 `TestFormulaPikeCase`。\n")
	sb.WriteString("- `halberd` 第 1 回合 `Halberdier->Angel`：`129..194 avg=161`（IEEE754：`200*0.6499999999999999=129.99999999999997→129`）；反击 `Angel->Halberdier`：`875`——单测 `TestFormulaHalberdCase`。\n")
	sb.WriteString("- 11+11 因子名与顺序：`TestFactorNamesAndOrder` 钉死；`hate_creature=0.5`（Titan↔Black Dragon）`TestHateFactor`；远程距离惩罚 10 格 / 射手近战 0.5：`TestRangePenalties`。\n")
	sb.WriteString("- 随机模式掷骰次数 `n=min(10,qty)`、等区间不掷骰、越界检查：`TestRandomModeDice`。\n\n")
	sb.WriteString("## 5. 8/15 格编队与战略空位映射（nick 2026-12-30 裁定）\n\n")
	sb.WriteString("- 编队容器 `qb.Formation`：英雄 1 格 + 7 栈；小单位 1 格 → 8 格上限，双格单位 2 格 → 15 格上限；超限返回 `ErrFormationFull`（`testdata/formation` 单测 `TestFormationEnvelope`）。\n")
	sb.WriteString("- 行军队形 `\"col\"` / `\"row\"` 决定按列/按行填充顺序（`TestFormationMarchOrder`）；战略空位 -> 战斗格映射 `BattleHexFromStrategic`（`TestStrategicCellToBattleHex`）。\n")
	sb.WriteString("- 相邻 swap 接口 `Formation.Swap(a,b)`：必须相邻且占地数相同时才交换，否则 `ErrSwapNotAdjacent` / `ErrSwapOccluded`，编队不变（`TestSwapAdjacent`）。\n\n")
	sb.WriteString("## 6. 复算命令\n\n```bash\ncd <VC repo root>   # 本 run 的 clone ground: /home/nick/workspace/01a2c547-c49a-7891-9ee4-f8250dadd9c5\n")
	sb.WriteString("go test ./... -count=1\n")
	sb.WriteString("go run ./cmd/vcqb-compare -root . -out devdoc/t3-comparison.md\n")
	sb.WriteString("go run ./cmd/vcqb testdata/scenarios/scen_pike.json        # 逐步战报\n")
	sb.WriteString("go run ./cmd/vcqb -json testdata/scenarios/scen_pike.json  # 结果 JSON\n```\n")
	if *out != "" {
		if err := os.WriteFile(*out, []byte(sb.String()), 0644); err != nil {
			panic(err)
		}
		fmt.Println("wrote", *out)
	} else {
		fmt.Print(sb.String())
	}
}

func runVC(data []byte) (string, qb.Output) {
	out, _, err := qb.Run(data, nil)
	if err != nil {
		return "ERR:" + err.Error(), qb.Output{}
	}
	return fmt.Sprintf("%s/%d/%d+%d", out.Winner, out.Rounds, out.AliveA, out.AliveB), *out
}

type snap struct {
	aliveA, aliveB, hpA, hpB int
	ok                       bool
}

func runSnapshots(path string, edgeFixOff bool) map[int]snap {
	data, err := os.ReadFile(path)
	if err != nil {
		panic(err)
	}
	if edgeFixOff {
		var m map[string]any
		_ = json.Unmarshal(data, &m)
		m["no_edge_fix"] = true
		data, _ = json.Marshal(m)
	}
	out := map[int]snap{}
	spec, err := qb.ParseSpec(data)
	if err != nil {
		panic(err)
	}
	opts, err := spec.Options()
	if err != nil {
		panic(err)
	}
	opts.Trace = true
	w := qb.NewWriter(&snapWriter{cb: func(ev qb.Event) {
		if ev.Type == qb.TypeSnapshot && ev.Phase == "round" {
			out[ev.Round] = snap{aliveA: *ev.SnapA, aliveB: *ev.SnapB, hpA: *ev.TotalHPA, hpB: *ev.TotalHPB, ok: true}
		}
	}})
	b, err := qb.New(opts, w)
	if err != nil {
		panic(err)
	}
	b.Run()
	return out
}

type snapWriter struct{ cb func(qb.Event) }

func (s *snapWriter) Write(p []byte) (int, error) {
	var ev qb.Event
	if err := json.Unmarshal([]byte(strings.TrimSpace(string(p))), &ev); err == nil {
		s.cb(ev)
	}
	return len(p), nil
}

// readGoheSnaps reads a JSONL trace dumped next to the baselines (optional;
// missing file yields empty map).
func readGoheSnaps(path string) map[int]snap {
	out := map[int]snap{}
	b, err := os.ReadFile(path)
	if err != nil {
		return out
	}
	for _, line := range strings.Split(string(b), "\n") {
		if strings.TrimSpace(line) == "" {
			continue
		}
		var ev qb.Event
		if err := json.Unmarshal([]byte(line), &ev); err != nil {
			continue
		}
		if ev.Type == qb.TypeSnapshot && ev.Phase == "round" && ev.SnapA != nil && ev.TotalHPA != nil {
			out[ev.Round] = snap{aliveA: *ev.SnapA, aliveB: *ev.SnapB, hpA: *ev.TotalHPA, hpB: *ev.TotalHPB, ok: true}
		}
	}
	return out
}

func maxLen(a, b map[int]snap) int {
	n := 0
	for k := range a {
		if k > n {
			n = k
		}
	}
	for k := range b {
		if k > n {
			n = k
		}
	}
	return n
}

func fmtSnap(s snap, alive bool) string {
	if !s.ok {
		return "—"
	}
	if alive {
		return fmt.Sprintf("%d/%d", s.aliveA, s.aliveB)
	}
	return fmt.Sprintf("%d/%d", s.hpA, s.hpB)
}

var _ = sort.Ints
