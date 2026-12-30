// Command vcres-manifest decodes the original H3 LOD archives with Go's
// internal/h3res decoders and prints one hash line per sample. The C++ port
// (cpp/src/vcres_manifest.cpp) prints the same lines; `cpp/run.sh test` diffs
// the two outputs byte for byte.
//
// Usage: vcres-manifest --lod DIR
package main

import (
	"crypto/sha256"
	"encoding/hex"
	"flag"
	"fmt"
	"os"
	"path/filepath"
	"sort"
	"strings"

	"vc/internal/h3res/def"
	"vc/internal/h3res/lod"
	"vc/internal/h3res/pal"
	"vc/internal/h3res/pcx"
)

func hexOf(b []byte) string {
	s := sha256.Sum256(b)
	return hex.EncodeToString(s[:16]) // 128-bit prefix of SHA-256
}

func lower(s string) string { return strings.ToLower(s) }

// defRGBAAlphaHash hashes the (alpha, r, g, b) bytes of the fullW x fullH RGBA
// canvas for one frame using the documented T4 transparency rule.
func defRGBAHash(d *def.File, fi def.FrameInfo, fr *def.Frame, w, h int) string {
	fw := fi.FullW
	fh := fi.FullH
	if fw <= 0 {
		fw = fi.W
	}
	if fh <= 0 {
		fh = fi.H
	}
	buf := make([]byte, fw*fh*4)
	for y := 0; y < fr.H; y++ {
		dy := fr.Top + y
		if dy < 0 || dy >= fh {
			continue
		}
		for x := 0; x < fr.W; x++ {
			dx := fr.Left + x
			if dx < 0 || dx >= fw {
				continue
			}
			idx := fr.Pixels[y*fr.W+x]
			var a byte = 255
			switch idx {
			case 0:
				a = 0
			case 1:
				a = 64
			case 4:
				a = 128
			}
			if a == 0 {
				continue
			}
			p := d.Palette[idx]
			o := (dy*fw + dx) * 4
			buf[o] = p[0]
			buf[o+1] = p[1]
			buf[o+2] = p[2]
			buf[o+3] = a
		}
	}
	return hexOf(buf)
}

func main() {
	lodDir := flag.String("lod", "", "directory holding H3sprite.lod / H3bitmap.lod")
	flag.Parse()
	if *lodDir == "" {
		fmt.Fprintln(os.Stderr, "vcres-manifest: --lod is required")
		os.Exit(2)
	}
	sp, err := lod.Open(filepath.Join(*lodDir, "H3sprite.lod"))
	if err != nil {
		fmt.Fprintln(os.Stderr, "vcres-manifest:", err)
		os.Exit(1)
	}
	bm, err := lod.Open(filepath.Join(*lodDir, "H3bitmap.lod"))
	if err != nil {
		fmt.Fprintln(os.Stderr, "vcres-manifest:", err)
		os.Exit(1)
	}

	var lines []string
	defEntries, frameTotal := 0, 0
	pcxEntries, palEntries := 0, 0
	for _, e := range sp.Entries() {
		raw, err := sp.ReadEntry(e)
		if err != nil {
			lines = append(lines, fmt.Sprintf("ERR %s %v", e.Name, err))
			continue
		}
		if !strings.HasSuffix(lower(e.Name), ".def") {
			lines = append(lines, fmt.Sprintf("LODSP %s %d %s", lower(e.Name), len(raw), hexOf(raw)))
			continue
		}
		d, err := def.Parse(raw)
		if err != nil {
			lines = append(lines, fmt.Sprintf("ERR %s %v", e.Name, err))
			continue
		}
		defEntries++
		var nameBuf []byte
		for _, g := range d.Groups {
			for _, nm := range g.Names {
				nameBuf = append(nameBuf, nm...)
				nameBuf = append(nameBuf, 0)
			}
		}
		lines = append(lines, fmt.Sprintf("DEF %s type=%d %dx%d groups=%d pal=%s names=%s",
			lower(e.Name), d.Type, d.Width, d.Height, len(d.Groups), hexOf(palBytes(d)), hexOf(nameBuf)))
		for _, g := range d.Groups {
			for i := range g.Offsets {
				fi, err := d.FrameInfoAt(g.ID, i)
				if err != nil {
					lines = append(lines, fmt.Sprintf("ERR %s g%d f%d %v", e.Name, g.ID, i, err))
					continue
				}
				fr, err := d.DecodeFrame(g.ID, i)
				if err != nil {
					lines = append(lines, fmt.Sprintf("ERR %s g%d f%d %v", e.Name, g.ID, i, err))
					continue
				}
				frameTotal++
				lines = append(lines, fmt.Sprintf("DEFFRAME %s g=%d i=%d fmt=%d full=%dx%d w=%d h=%d l=%d t=%d px=%s rgba=%s",
					lower(e.Name), g.ID, i, fi.Format, fi.FullW, fi.FullH, fr.W, fr.H, fr.Left, fr.Top,
					hexOf(fr.Pixels), defRGBAHash(d, fi, fr, fr.W, fr.H)))
			}
		}
	}
	for _, e := range bm.Entries() {
		raw, err := bm.ReadEntry(e)
		if err != nil {
			lines = append(lines, fmt.Sprintf("ERR %s %v", e.Name, err))
			continue
		}
		l := lower(e.Name)
		if strings.HasSuffix(l, ".pcx") {
			im, err := pcx.Parse(raw)
			if err != nil {
				lines = append(lines, fmt.Sprintf("ERR %s %v", e.Name, err))
				continue
			}
			pcxEntries++
			var rest []byte
			if im.BPP == 8 {
				for i := 0; i < 256; i++ {
					rest = append(rest, im.Palette[i][0], im.Palette[i][1], im.Palette[i][2])
				}
				rgba := im.RGBA(true)
				lines = append(lines, fmt.Sprintf("PCX %s bpp=%d %dx%d px=%s pal=%s rgba=%s",
					l, im.BPP, im.W, im.H, hexOf(im.Pix), hexOf(rest), hexOf(rgba.Pix)))
			} else {
				rgba := im.RGBA(true)
				lines = append(lines, fmt.Sprintf("PCX %s bpp=%d %dx%d px=%s pal=%s rgba=%s",
					l, im.BPP, im.W, im.H, hexOf(im.Pix), "-", hexOf(rgba.Pix)))
			}
			continue
		}
		if strings.HasSuffix(l, ".pal") {
			p, err := pal.ParseRIFF(raw)
			if err != nil {
				lines = append(lines, fmt.Sprintf("ERR %s %v", e.Name, err))
				continue
			}
			palEntries++
			var rest []byte
			for i := 0; i < 256; i++ {
				rest = append(rest, p[i][0], p[i][1], p[i][2])
			}
			lines = append(lines, fmt.Sprintf("PAL %s pal=%s", l, hexOf(rest)))
			continue
		}
		lines = append(lines, fmt.Sprintf("LODBM %s %d %s", l, len(raw), hexOf(raw)))
	}
	sort.Strings(lines)
	out := strings.Join(lines, "\n") + "\n"
	fmt.Printf("summary def_entries=%d def_frames=%d pcx_entries=%d pal_entries=%d lines=%d\n",
		defEntries, frameTotal, pcxEntries, palEntries, len(lines))
	fmt.Print(out)
}

func palBytes(d *def.File) []byte {
	b := make([]byte, 0, 256*3)
	for i := 0; i < 256; i++ {
		b = append(b, d.Palette[i][0], d.Palette[i][1], d.Palette[i][2])
	}
	return b
}
