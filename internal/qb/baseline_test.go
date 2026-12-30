package qb

import (
	"encoding/json"
	"os"
	"path/filepath"
	"testing"
)

func readScenario(t *testing.T, name string) []byte {
	t.Helper()
	b, err := os.ReadFile(filepath.Join("..", "..", "testdata", "scenarios", "scen_"+name+".json"))
	if err != nil {
		t.Fatal(err)
	}
	return b
}

type baseline struct {
	Winner  string         `json:"winner"`
	Rounds  int            `json:"rounds"`
	AliveA  int            `json:"aliveA"`
	AliveB  int            `json:"aliveB"`
	StacksA []StackSummary `json:"stacksA"`
	StacksB []StackSummary `json:"stacksB"`
}

// TestDeterministicGoheBaseline: seed=0 (deterministic, average damage) must
// reproduce the gohe deterministic baseline for every scenario in the T2 set.
// complex is run with no_edge_fix (the gohe baseline does not apply the VCMI
// double-wide edge correction — VC spec §3.1 D2 / §7.3); with EdgeFix on VC
// instead matches VCMI's opening (A4=172, B4=184).
func TestDeterministicGoheBaseline(t *testing.T) {
	scenarios := []string{"angel", "archer", "complex", "dragon", "halberd", "hero", "pike"}
	for _, name := range scenarios {
		t.Run(name, func(t *testing.T) {
			data := readScenario(t, name)
			if name == "complex" {
				var m map[string]any
				if err := json.Unmarshal(data, &m); err != nil {
					t.Fatal(err)
				}
				m["no_edge_fix"] = true
				data, _ = json.Marshal(m)
			}
			out, _, err := Run(data, nil)
			if err != nil {
				t.Fatal(err)
			}
			raw, err := os.ReadFile(filepath.Join("..", "..", "testdata", "gohe-baseline", name+".json"))
			if err != nil {
				t.Fatal(err)
			}
			var want baseline
			if err := json.Unmarshal(raw, &want); err != nil {
				t.Fatal(err)
			}
			if out.Winner != want.Winner || out.Rounds != want.Rounds || out.AliveA != want.AliveA || out.AliveB != want.AliveB {
				t.Fatalf("mismatch: got %s/%d/%d+%d want %s/%d/%d+%d", out.Winner, out.Rounds, out.AliveA, out.AliveB,
					want.Winner, want.Rounds, want.AliveA, want.AliveB)
			}
			for i := range want.StacksA {
				if out.StacksA[i] != want.StacksA[i] {
					t.Fatalf("stacksA[%d]: got %+v want %+v", i, out.StacksA[i], want.StacksA[i])
				}
			}
			for i := range want.StacksB {
				if out.StacksB[i] != want.StacksB[i] {
					t.Fatalf("stacksB[%d]: got %+v want %+v", i, out.StacksB[i], want.StacksB[i])
				}
			}
		})
	}
}

// TestEdgeFixOpening: with the default EdgeFix the complex opening matches
// VCMI 1.7.5 (A4=172, B4=184 instead of gohe's 171/185).
func TestEdgeFixOpening(t *testing.T) {
	spec, err := ParseSpec(readScenario(t, "complex"))
	if err != nil {
		t.Fatal(err)
	}
	opts, err := spec.Options()
	if err != nil {
		t.Fatal(err)
	}
	if !opts.EdgeFix {
		t.Fatal("EdgeFix must default to true")
	}
	b, err := New(opts, nil)
	if err != nil {
		t.Fatal(err)
	}
	gotA := []int{}
	gotB := []int{}
	for _, s := range b.Stacks {
		if s.Side == SideA {
			gotA = append(gotA, int(s.Position))
		} else {
			gotB = append(gotB, int(s.Position))
		}
	}
	wantA := []int{1, 35, 86, 137, 172}
	wantB := []int{15, 49, 100, 151, 184}
	for i := range wantA {
		if gotA[i] != wantA[i] {
			t.Fatalf("A positions got %v want %v", gotA, wantA)
		}
	}
	for i := range wantB {
		if gotB[i] != wantB[i] {
			t.Fatalf("B positions got %v want %v", gotB, wantB)
		}
	}
	// gohe baseline opening (EdgeFix off)
	opts.EdgeFix = false
	b2, err := New(opts, nil)
	if err != nil {
		t.Fatal(err)
	}
	if b2.Stacks[4].Position != 171 {
		t.Fatalf("no-fix A4 got %d want 171", b2.Stacks[4].Position)
	}
	if b2.Stacks[9].Position != 185 {
		t.Fatalf("no-fix B4 got %d want 185", b2.Stacks[9].Position)
	}
}
