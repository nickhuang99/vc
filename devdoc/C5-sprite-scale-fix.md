<!-- doc-class: historical -->
# 「生物比英雄大数倍」640×384 图 — 根因判定与修复（2027-01-01）

> 起因：nick 指出 `/home/nick/diabloforum/host/2027-01-01/projects/VCMI/img/vc-battle-640x384.png`
> （原 `/tmp/vc_s1_f0.png`）里生物贴图比英雄大数倍，要求定位是 VCMI headless quick-battle
> 渲染缩放问题还是截图分辨率问题。本文件给出实测取证、根因、修复与正确出图命令。

## 0. 结论（一句话）

**这张 640×384 图不是 VCMI quick-battle 截图，而是本仓 Go 渲染器 `cmd/vcdemo` 用
`--scale 1` 输出的帧**（逐像素复现，差异 0）；根因是 **Go 渲染器把整张 DEF 画布按全局
`SpriteScale` 缩放、按「全画布 bottom-centre」锚定，没有按格适配**（C++ 侧 C3/C4 已修，
Go 侧一直没跟上）。已把 Go 侧改成与 C++ 相同的「按格适配 + 有效像素中心对齐格心」，
重出 45 帧并断言 315/315 可见精灵 `centre_in`。

- 不是 VCMI 自身渲染 bug：VCMI harness 二进制（`/tmp/vcqb-mercy` 与
  `/home/nick/.gopi/sessions/01a2bb7a-ff5a-741b-992c-18419f137171/harness/quickbattle_trace`）是静态链接、`ldd` 报 not a dynamic executable、
  `strings | grep -c SDL_SaveBMP` = 0、harness 源码 542 行 `grep -ci sdl` = 0 ——
  VCMI headless quick-battle 根本不渲染画面，也不存在「VCMI 截图」这个通道。
- 也不是「截图分辨率问题」：640×384 = 20×12 格 × 32px，就是统一视窗（战略=战术）的
  设计尺寸；图里的黄框（hero 格）实测 32×32 方形（exact 色 `255,230,0` 共 124 px，
  包围盒 `(320,192)-(351,223)`），所有 sprite 都是**等比**缩放（`drawFrameScaled`
  `scaleX == scaleY`），不存在非等比拉伸 —— 「横向拉宽」是 vision 的误判。

## 1. 取证：这张图的像素来源（可复算）

| 文件 | 尺寸 | md5 |
|---|---|---|
| host `img/vc-battle-640x384.png` | 640×384 | `da5e50aea2a60bbaaf711dbf668ad30d` |
| `/tmp/vc_s1_f0.png` | 640×384 | `da5e50aea2a60bbaaf711dbf668ad30d`（与 host 逐像素相同） |
| `/tmp/vc_s1/frame-0000.png`（manifest scene=`unified-viewport-demo-seed-424242`） | 640×384 | `1061ee9c3d1fcdc93ae4659332cfaa1e` |

逐像素复现（差异 bbox = None，即 0 像素差）：

```bash
cd <本仓>
LOD="/home/nick/.wine32-h3m-gate89/drive_c/GOG Games/HoMM 3 Complete/Data"
git show c97faa9:scenes/unified-viewport-424242.json > /tmp/preC4-scene.json   # C4 之前的 scene（Crusaders/Pegasi/Mages 的 big 还是旧的相反值）
python3 -c "import json;p='/tmp/preC4-scene.json';d=json.load(open(p));
[s.__setitem__('creature','') for s in d['stacks']];json.dump(d,open(p,'w'))"
go run ./cmd/vcdemo demo --lod "$LOD" --scene /tmp/preC4-scene.json --out /tmp/prec4-out --frames 1 --scale 1
# /tmp/prec4-out/frame-0000.png 与 host 图逐像素 diff = None（640×384，scale=1，C4 前 scene）
```

（`--scale 1` 时英雄 = 原图 ~23×58 px 有效像素，兵 = 原图 full-canvas 1:1：
Crusaders 84×92、Pegasi 88×90、Griffins 78×91、Archers 40×78 —— 兵高 78~91 px 是
英雄 58 px 的 1.34~1.59 倍，兵宽 40~98 = 英雄 23 的 1.7~4.3 倍，像素面积 ~13 倍
（4639/688，`measure-scale1.json`）。这就是 nick 看到的「生物比英雄大数倍」。）

来源确认（VCMI 侧无渲染通道，实测）：

```bash
ldd /tmp/vcqb-mercy            # → "not a dynamic executable"（静态链接，无 SDL）
strings /tmp/vcqb-mercy | grep -c -i "SDL_SaveBMP"   # → 0
grep -c -i sdl /home/nick/.gopi/sessions/01a2bb7a-ff5a-741b-992c-18419f137171/harness/vcmi-1.7.5-quickbattle.cpp  # → 0
```

⇒ 图名「VCMI quick battle 帧 / vc-battle-640x384」是历史误标：实际是 VC 自家统一视窗
渲染器（`vcdemo`）的输出帧。

## 2. 根因（代码级）

`internal/render/render.go`（修复前，`ac23776`）：

- `drawStackSprite(... scale float64)` 把**整张全画布** `fr.FullW × fr.FullH` 乘以
  `SpriteScale`（默认 `vcdemo --scale` = 0.25；出问题那次用了 1.0），
  锚点是**全画布 bottom-centre**（`tx - w/2, ty - h`），完全不看该兵的有效像素框、
  也不看它占 1 格还是 2 格。
- 英雄也是全画布乘同一个 scale 后 bottom-centre 锚定 —— 但英雄 DEF
  （`AH00_.def`）的有效像素只有 23×58，兵的有效像素 88×90~98×103，同一个缩放因子
  下兵天然比英雄大 1.5~4 倍。
- `drawOverlay` 画的是**在精灵之上**的 2px 整框（会盖住 sprite 像素）。

C++ 侧 C3/C4（`cpp/src/vcres_viewport.cpp`）已经改对了：
`vpUnitScale`（小兵有效高=1 格 32px，大兵=1.5 格 48px，宽度 ≤ 占地宽，等比，下限 60% 格高）
+ `vpHeroScale`（有效高 ≥ 80% 格高 且 ≥ 26px，宽 ≤ 1.5 格）+ 「frame 框有效像素中心
对齐格心 anchor」+ 1px 角括号画在精灵之下 + 每帧落格断言。Go 侧没有同步，于是
「出问题的图」留在旧实现上。

## 3. 修复（本 commit，Go 侧对齐 C++ C4 语义）

改动（`internal/render/render.go` + `cmd/vcdemo/main.go` + `internal/render/render_test.go`）：

1. `opaqueBox(fr)` — 帧内非透明（index != 0）像素紧包围盒。
2. `unitFit(cellPx, big, effW, effH)` — 等比适配：小兵有效高 ≤ 1 格 32px、大兵 ≤ 1.5 格
   48px；宽度 ≤ 占地宽（1 格 32 / 大兵 2 格 64）；下限 60% 格高。与 C++ `vpUnitScale` 同公式。
3. `heroFit(cellPx, effW, effH)` — 英雄有效高 ≥ 80% 格高（≤32px 格时 ≥26px），
   宽 ≤ 1.5 格。与 C++ `vpHeroScale` 同公式。
4. `blitFrameCentred(...)` — 只画 frame 像素矩形（不是全画布），中心对齐目标格心，
   全画布边距不再移动锚点（旧实现用全画布 bottom-centre）。
5. `drawOverlay` 改为 1px 四角括号、**画在精灵之前（之下）**，镜像 C++ `drawBracket`；
   框不再覆盖 sprite 像素。
6. `Options.Placements` + `cmd/vcdemo` 每帧落格断言：每个可见 sprite 的
   `centre_in`（有效像素中心落在自己格内）+ hero 有效高 ≥ 26px；不满足 → 非 0 退出。

实测（同一命令重出，45 帧，输出落 evidence 目录）：

```bash
cd <本仓>
LOD="/home/nick/.wine32-h3m-gate89/drive_c/GOG Games/HoMM 3 Complete/Data"
EV=/home/nick/.gopi/sessions/01a2d165-95a9-755a-a8ed-e1191cb3af2f/evidence-fix-go3
go run ./cmd/vcdemo demo --lod "$LOD" --scene scenes/unified-viewport-424242.json \
  --out "$EV" --frames 45 --gif "$EV/unified-viewport.gif" --gif-every 3
```

实测输出：

```
rendered 45 frames -> /home/nick/.gopi/sessions/01a2d165-95a9-755a-a8ed-e1191cb3af2f/evidence-fix-go3
manifest sha256: 94ccb7fa9b7ddc79ca95b936ad357d497dcc43da787e133ea6d4659317e79861
viewport: 640x384 px (20x12 tiles of 32 px), strategic cells=11 (hero 1 + stacks 7)
placement assert: 315/315 centre_in (visible sprites), frames=45, frame_failures=0
```

修复后首帧（frame-0000）的比例：英雄有效 9×26 px；兵有效 31×26 / 45×48 / 14×32 /
32×32 / 16×32 / 47×48 / 41×48（小兵高 26~32 = 1 格内，大兵高 48 = 1.5 格），
兵高 = 英雄 1.0~1.85 倍，面积比从 ~13 倍降到 ~1~4 倍（见 `manifest.json` 的
`frames[0].sprites`）。

回归测试：`go test ./internal/render/` 新增
`TestOpaqueBoxAndFits`（小兵/大兵/英雄适配公式、宽不受非等比拉宽）与
`TestBlitScaledFrameCentred`（frame 框中心对齐目标格心、等比）。`go test ./...` 全绿。

## 4. 正确出图方式（无需 VCMI；本仓一条命令）

```bash
cd <本仓>
LOD="/home/nick/.wine32-h3m-gate89/drive_c/GOG Games/HoMM 3 Complete/Data"
go run ./cmd/vcdemo demo --lod "$LOD" \
  --scene scenes/unified-viewport-424242.json \
  --out <输出目录> --frames 45 \
  --gif <输出目录>/unified-viewport.gif --gif-every 3
# 期望尾部: placement assert: ... centre_in ..., frame_failures=0
```

- 不要再传 `--scale 1`：现在 `--scale` 是「按格适配比例的乘数」，默认 1.0（=按格适配）。
- VCMI headless quick-battle 没有画面截图通道（无 SDL、无 SaveBMP），「VCMI 截图」不是
  可用的出图方式；统一视窗图的唯一来源是本仓渲染器（`demo/`、`demo-cpp/`）。

## 5. host 页 demo 主图的状态（如实记录）

- `/home/nick/diabloforum/host/2027-01-01/projects/VCMI/index.html` 仍挂着
  `img/vc-battle-640x384.png`，其 figcaption 原文写「VCMI quick battle 帧 640×384
  （2026-12-30）：nick 指出的比例问题——生物贴图比英雄大数倍，待修」；图是旧 `--scale 1`
  Go 帧，**已在文档里标为「修复前、不再作 demo 主图」**（host 目录只读参照，本 run 未写入）。
- 修复后正确图：`/home/nick/.gopi/sessions/01a2d165-95a9-755a-a8ed-e1191cb3af2f/evidence-fix-go3/frame-0000.png`
  （以及本仓 `demo/` 4 关键帧 + `unified-viewport.gif` 已同步重出）。
- 另外 `/home/nick/diabloforum/host/2027-01-01/focus-demo-20270101.html` 的
  `demo/vcmi.png` 也是旧 `--scale 1` 帧（md5 `4cd3f4cd5c91ab0600a6a85b6b043c3b`），
  同样应换图。

## 6. 文件

- 修改：`internal/render/render.go`、`internal/render/render_test.go`、`cmd/vcdemo/main.go`
- 重出：`demo/frame-0000.png`、`demo/frame-0012.png`、`demo/frame-0024.png`、
  `demo/frame-0044.png`、`demo/manifest.json`、`demo/unified-viewport.gif`
- 新增：本文件 `devdoc/C5-sprite-scale-fix.md`
- evidence：`/home/nick/.gopi/sessions/01a2d165-95a9-755a-a8ed-e1191cb3af2f/evidence-fix-go3/`
  （45 帧 + manifest.json + unified-viewport.gif）、`repro-head/s1/frame-0000.png`（复现）、
  `measure-scale1.json`、`measure-standing.json`、`screenshot-measure.json`
