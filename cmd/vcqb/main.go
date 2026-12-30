// Command vcqb runs one VC Quick Battle scenario JSON and prints a step-by-step
// report (stdout: human-readable; --json: result document).
package main

import (
	"encoding/json"
	"flag"
	"fmt"
	"os"
	"strings"

	"vc/internal/qb"
)

func main() {
	var (
		jsonOut = flag.Bool("json", false, "print the result document as JSON")
		events  = flag.Bool("events", false, "print the full JSONL event stream (stdout)")
		quiet   = flag.Bool("q", false, "print only the final result line")
		seed    = flag.Int64("seed", -1, "override the scenario seed (-1 = use scenario)")
		report  = flag.String("report", "", "write the step-by-step report to this file as well")
	)
	flag.Usage = func() {
		fmt.Fprintf(os.Stderr, "usage: vcqb [flags] <scenario.json>\n")
		flag.PrintDefaults()
	}
	flag.Parse()
	if flag.NArg() != 1 {
		flag.Usage()
		os.Exit(2)
	}
	data, err := os.ReadFile(flag.Arg(0))
	if err != nil {
		fail(err)
	}
	if *seed >= 0 {
		// patch the seed field in the raw spec by re-decoding generically
		var m map[string]any
		if err := json.Unmarshal(data, &m); err != nil {
			fail(err)
		}
		m["seed"] = *seed
		data, err = json.Marshal(m)
		if err != nil {
			fail(err)
		}
	}
	spec, err := qb.ParseSpec(data)
	if err != nil {
		fail(err)
	}
	opts, err := spec.Options()
	if err != nil {
		fail(err)
	}
	var sink *qb.Writer
	var sb strings.Builder
	stage := &stageSink{}
	if *events {
		sink = qb.NewWriter(os.Stdout)
	} else if *jsonOut || *quiet {
		sink = qb.NewWriter(nil)
	} else {
		sink = qb.NewWriter(stage)
	}
	b, err := qb.New(opts, sink)
	if err != nil {
		fail(err)
	}
	// print the report incrementally as events are emitted
	if !*events && !*jsonOut && !*quiet {
		stage.print = func(ev qb.Event) { fmt.Println(formatEvent(ev)) }
	}
	res := b.Run()
	if sink.Err() != nil {
		fail(sink.Err())
	}
	out := qb.Output{Winner: res.Winner, Reason: res.Reason, Rounds: res.Rounds, AliveA: res.AliveA, AliveB: res.AliveB, StacksA: res.StacksA, StacksB: res.StacksB}
	if *jsonOut {
		enc := json.NewEncoder(os.Stdout)
		enc.SetIndent("", " ")
		enc.Encode(out)
		os.Exit(0)
	}
	if *quiet {
		fmt.Printf("winner=%s %s rounds=%d aliveA=%d aliveB=%d\n", res.Winner, reasonSuffix(res.Reason), res.Rounds, res.AliveA, res.AliveB)
		os.Exit(0)
	}
	if *events {
		os.Exit(0)
	}
	line := formatResult(out)
	fmt.Println(line)
	fmt.Fprintln(os.Stderr, "vcqb: step-by-step report on stdout above; final result line repeated on stderr")
	if *report != "" {
		_ = sb
	}
}

func reasonSuffix(reason string) string {
	if reason == "" {
		return ""
	}
	return "(" + reason + ")"
}

func fail(err error) {
	fmt.Fprintln(os.Stderr, "vcqb: error:", err)
	os.Exit(1)
}

// stageSink is an io.Writer that parses each emitted JSON line and, when
// print is set, formats it for the human report.
type stageSink struct{ print func(qb.Event) }

func (s *stageSink) Write(p []byte) (int, error) {
	for _, line := range strings.Split(strings.TrimSpace(string(p)), "\n") {
		if strings.TrimSpace(line) == "" {
			continue
		}
		var ev qb.Event
		if err := json.Unmarshal([]byte(line), &ev); err != nil {
			return 0, err
		}
		if s.print != nil {
			if txt := formatEvent(ev); txt != "" {
				s.print(ev)
				_ = txt
			}
		}
	}
	return len(p), nil
}

func sideName(ev *qb.Event) string {
	if ev.Side != nil {
		if *ev.Side == 0 {
			return "A"
		}
		return "B"
	}
	if ev.AttackerSide != nil {
		if *ev.AttackerSide == 0 {
			return "A"
		}
		return "B"
	}
	return "?"
}

func sideOf(p *int) string {
	if p == nil {
		return "?"
	}
	if *p == 0 {
		return "A"
	}
	return "B"
}

func formatEvent(ev qb.Event) string {
	switch ev.Type {
	case qb.TypeBattleStart:
		return "=== battle start ==="
	case qb.TypeRoundStart:
		return fmt.Sprintf("--- round %d ---", ev.Round)
	case qb.TypeRoundEnd:
		return ""
	case qb.TypeTurn:
		return fmt.Sprintf("  turn %s(slot %d) -> %s %s", ev.Unit, deref(ev.Slot), ev.Action, ev.Target)
	case qb.TypeMove:
		return fmt.Sprintf("  move %s: %d -> %d (move_cost=%d)", ev.Unit, deref(ev.From), deref(ev.To), deref(ev.Distance))
	case qb.TypeWait:
		return fmt.Sprintf("  wait %s(slot %d)", ev.Unit, deref(ev.Slot))
	case qb.TypeDefend:
		return fmt.Sprintf("  defend %s(slot %d)", ev.Unit, deref(ev.Slot))
	case qb.TypeCast:
		tgt := ""
		if ev.TargetStack != "" {
			tgt = " -> " + ev.TargetStack
		}
		return fmt.Sprintf("  cast %s %s [%s]%s mana -%d (left %d)", sideOf(ev.Side), ev.Spell, ev.Mastery, tgt, deref(ev.ManaCost), deref(ev.ManaLeft))
	case qb.TypeMelee, qb.TypeShot, qb.TypeRetaliation:
		label := map[string]string{qb.TypeMelee: "melee", qb.TypeShot: "shot", qb.TypeRetaliation: "retaliation"}[ev.Type]
		strike := ""
		if ev.Strike > 1 {
			strike = fmt.Sprintf(" #%d", ev.Strike)
		}
		fl := ""
		if ev.Factors != nil {
			fl = fmt.Sprintf(" atk=%.3f def=%.3f base=%d..%d", ev.Factors.AttackTotal, ev.Factors.DefenseTotal, ev.Factors.BaseMin, ev.Factors.BaseMax)
		}
		return fmt.Sprintf("    %s%s %s(slot?%s) -> %s: dmg %d..%d -> applied %d, left qty=%d hp=%d killed=%d%s",
			label, strike, ev.Attacker, sideOf(ev.AttackerSide), ev.Defender, deref(ev.DamageMin), deref(ev.DamageMax), deref(ev.Damage),
			deref(ev.DefenderLeft), deref(ev.DefenderHPLeft), deref(ev.Killed), fl)
	case qb.TypeSnapshot:
		if ev.Phase == "start" {
			return fmt.Sprintf("  start: aliveA=%d aliveB=%d hpA=%d hpB=%d", deref(ev.SnapA), deref(ev.SnapB), deref(ev.TotalHPA), deref(ev.TotalHPB))
		}
		return fmt.Sprintf("  after round %d: aliveA=%d aliveB=%d hpA=%d hpB=%d", ev.Round, deref(ev.SnapA), deref(ev.SnapB), deref(ev.TotalHPA), deref(ev.TotalHPB))
	case qb.TypeResult:
		return fmt.Sprintf("=== result: winner=%s %s rounds=%d aliveA=%d aliveB=%d ===", ev.Winner, reasonSuffix(derefStr(ev.Winner)), deref(ev.Rounds), deref(ev.AliveA), deref(ev.AliveB))
	}
	return ""
}

func deref(p *int) int {
	if p == nil {
		return 0
	}
	return *p
}
func derefStr(s string) string { return "" }

func formatResult(o qb.Output) string {
	r := ""
	if o.Reason != "" {
		r = "(" + o.Reason + ")"
	}
	return fmt.Sprintf("result: winner=%s%s rounds=%d aliveA=%d aliveB=%d", o.Winner, r, o.Rounds, o.AliveA, o.AliveB)
}
