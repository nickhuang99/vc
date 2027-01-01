<!-- doc-class: historical -->
# VC C3：C++ 统一视窗 Demo（clean-room C++17，零依赖）

> 任务行 `01a2c6c6-dba1-7a18-94de-554c6f8b29ed`（VC C3）。基线 `d2442ca`（C2 之上）。
> 只新增 `cpp/` 下的 C++ 编译单元与 `scenes/unified-viewport-cpp-c3-424242.json`、`demo-cpp/`；
> Go 侧 `internal/qb`、`internal/h3res`、`internal/render`、`cmd/vcdemo` 一行未改（`go test ./...` 全绿）。

## 1. 结果一句话

用 C++ h3res 解码器（C2 已有）+ 新写的 C++ 统一视窗渲染器（`cpp/src/vcres_viewport.cpp`）渲染
统一视窗 Demo：战略窗口 = 战术窗口（20×12 格 × 32px = 640×384 px），整型 smoothstep 平滑 pan，
英雄 1 格 + 7 兵（4 大 2 格 + 3 小 1 格 = 12/15 格），按战略地图空位排布；**兵 sprite 按 frame 框
(Left,Top,W,H) 的有效像素中心对齐自己高亮格中心**（禁 full-canvas bottom-centre 锚点），
**英雄原生比例缩放到有效高度 26 px（= 格高 32px 的 81.25%；≤32px 格则 ≥26px）**；
落格断言 45 帧 × 8 单位 = **360/360 centreIn=true**；输出 45 PNG 帧 + manifest（坐标 + sha256）+
GIF；两次重跑 manifest 逐字节一致；dual-compile 台账追加 6 行（2 单元 × 3 std）全 MATCH，
已知 3 条 `__cplusplus` DIFF_RUN 保留。

## 2. 本次新增/改动文件

| 路径 | 内容 |
|---|---|
| `cpp/include/vcres/viewport.hpp` | C++ 统一视窗 API：VpScene/VpStack/VpHero/VpEvent、RgbImage、VpAssets（LOD 读取 + DEF 解析缓存）、VpViewport、Placement、VpFrame、VpRenderOptions、vpPanPx / vpHeroScale / vpUnitScale / vpRender / vpCheckPlacements / vpWritePNG / vpWriteGIF / vpDefaultEvents |
| `cpp/src/vcres_viewport.cpp` | 场景 JSON 解析（复用 `vcqb/json.hpp`）+ 与 Go `internal/scene` 同口径校验；LOD 读取 DEF 并缓存 + PAL（`H3bitmap.lod` 的 `game.pal` RIFF PAL）+ PCX（`ADOPBPNL.PCX` 336×49 8bpp 解码校验）读出并登记进 manifest；地形 tile 绘制；英雄/兵 sprite 的整数比例缩放 + **frame 框有效像素中心对齐格心**；PNG 写出（clean-room fixed-Huffman deflate + CRC32 + adler32）；GIF 写出（6×6×6 调色板 + 标准 LZW 可变宽度码）；vpDefaultEvents 镜像 Go `battle.DefaultEvents` |
| `cpp/src/vcres_viewport_main.cpp` | CLI：`vcres_viewport --lod DIR --scene FILE --out DIR [--frames N] [--gif PATH] [--assert-report PATH] [--manifest PATH] [--no-pan] [--no-overlay]`；输出 PNG 帧 + manifest.json（每帧镜头坐标 + 每帧 sha256 + 总 digest）+ 落格断言报告；不满足断言 exit 1 |
| `cpp/dual/vcres_viewport_main.cpp` | dual-compile driver（不依赖原版 LOD）：场景解析/校验、smoothstep pan、hero/unit 比例、PNG/GIF 写出、默认事件脚本、落格检查 |
| `scenes/unified-viewport-cpp-c3-424242.json` | C3 场景：32×20 战略区域，hero (15,10)，7 兵在战略空位：(16,10) 大 / (15,9) 小 / (15,11) 小 / (16,8) 大 / (17,9) 小 / (13,10) 大 / (16,11) 大 = 12 格；view 20×12、tile 32 |
| `cpp/run.sh` | 新增 `viewport` 模式（编译 + 渲染 + 两次重跑 manifest 比对）；`test`/`all` 纳入；`ledger` 追加 2 单元 × 3 std |
| `demo-cpp/` | 交付产物：frame-0000/0012/0024/0044.png（4 关键帧）、demo.gif（45 帧动画）、manifest.json、assert.txt |
| `devdoc/dual-compile-ledger.tsv` | 追加 6 行（`cpp/dual/vcres_viewport_main.cpp`、`cpp/src/vcres_viewport_main.cpp` × c++17/20/23），全 MATCH；3 条已知 `__cplusplus` DIFF_RUN 保留 |

## 3. 两条硬断言与实现

### ① frame 框有效像素中心对齐自己高亮格中心（禁 full-canvas bottom-centre）

- 解码帧 `DefFrameInfo` 给出 frame 像素矩形 (Left,Top,W,H)；`effBBox` 取该帧内**非透明（palette index != 0）
  像素的紧包围盒** `[x0,x1) × [y0,y1)`，其中心 `2*centre = (x0+x1, y0+y1)`（整数，无浮点）。
- 目标格矩形（小兵 1 格 `[X*T, X*T+T)`；大兵 2 格 `[X*T, (X+2)*T)`；英雄 1 格），其中心
  `2*cellCentre = (cX0+cX1, cY0+cY1)`。
- 绘制帧矩形左上角 `dstX = (2*cellCentreX*den − 2*effCentreX*num) / (2*den)`，即帧的有效像素中心
  **精确**（整数舍入 < 1px）落在格心。**全画布 bottom-centre 锚点已彻底不用**。
- 比例（全整型，g++ 与 ftlc 逐字节一致）：
  - 兵：`vpUnitScale(cellPx=32, big, effW, effH)` — 有效高度 = 32px（小）/ 48px（大 1.5 格），
    宽度受占地宽约束（小 32 / 大 64），下限 ≥ 60% 格高。
  - 英雄：`vpHeroScale(32, effW=23, effH=58)` → `26/58`，**有效高度 26px** = 格高 32 的 81.25%
    （硬断言：≥ 格高 80% 且 ≤32px 格时 ≥26px）。

### ② 落格断言（每帧每兵 + 英雄有效像素中心在自己高亮格内）

- `vpRender` 每画一个 sprite 就记录 `Placement{cell 矩形, 画出后的非透明像素 bbox effX0..effX1,
  centreX2/Y2, centreIn}`；`vpCheckPlacements` 额外验证英雄有效高度 ≥ 26px。
- CLI 对**每一帧**断言 `placements == 8`（英雄 1 + 7 兵）且 `centre_in == placements`，否则 exit 1。
- 实测：**45 帧 × 8 = 360/360 centre_in=true，frame_failures=0**（`demo-cpp/assert.txt`）。

首帧（frame-0000.png，镜头 5.0,4.0 tiles）8 个单位的落格证据：

```
<hero hero=1 big=0 cell=[320,192..351,223] eff=[331,195..339,220] effH=26 srcEff=23x58 scale=26/58 centre2=(671,416) centreIn=1>
<Cavaliers hero=0 big=1 cell=[352,128..415,159] eff=[361,120..405,167] effH=48 srcEff=98x103 scale=48/103 centre2=(767,288) centreIn=1>
<Pikemen hero=0 big=0 cell=[320,160..351,191] eff=[320,163..350,188] effH=26 srcEff=88x73 scale=26/73 centre2=(671,352) centreIn=1>
<Pegasi hero=0 big=0 cell=[384,160..415,191] eff=[384,160..414,191] effH=32 srcEff=88x90 scale=32/90 centre2=(799,352) centreIn=1>
<Crusaders hero=0 big=1 cell=[352,192..415,223] eff=[360,184..404,231] effH=48 srcEff=92x93 scale=48/93 centre2=(765,416) centreIn=1>
<Mages hero=0 big=1 cell=[256,192..319,223] eff=[277,184..297,231] effH=48 srcEff=44x103 scale=48/103 centre2=(575,416) centreIn=1>
<Archers hero=0 big=0 cell=[320,224..351,255] eff=[327,224..342,255] effH=32 srcEff=40x78 scale=32/78 centre2=(670,480) centreIn=1>
<Griffins hero=0 big=1 cell=[352,224..415,255] eff=[363,216..403,263] effH=48 srcEff=78x91 scale=48/91 centre2=(767,480) centreIn=1>
```

（centre2 是 2×格心坐标；落在 `[2*cX0, 2*(cX1−1)]` 内即 `centreIn=1`。hero 格心 2×= (671,415)，其 centre2=(671,416) 差 1 = 0.5px 整数舍入。）

## 4. 一条命令复跑 + 帧数 + 确定性

```bash
./cpp/run.sh viewport
```

实测输出（本机）：

```
[cpp/run.sh] g++ -std=c++17 build of the C++ unified-viewport renderer (C3)
[cpp/run.sh] C++ unified-viewport demo (C3): scene unified-viewport-cpp-c3-424242.json, 45 frames
animated gif -> $TMPDIR/vc-c3-demo/demo.gif (45 frames, sha256 f09fa6b75ad57d842836afbfcf7ee900dedfd5b3ed30c0661d9461f589a39fbe)
rendered 45 frames -> $TMPDIR/vc-c3-demo
manifest sha256: 9df05e4cfea935cdd352769c610bf84b81da257b3cf411a08047c1ed31745e7c
viewport: 640x384 px (20x12 tiles of 32 px), strategic cells=12 (hero 1 + stacks 7)
placement assert: 360/360 centre_in, frames=45, per-frame expected=8, frame_failures=0
[cpp/run.sh] viewport demo: manifest byte-identical across two runs (8c749bd1d5e4f2f6c621af0c0e611d8cbc340c442e4728abb8771363690c6283)
[cpp/run.sh] viewport demo: 45 PNG frames, hero+7 stacks centre_in asserted
```

- **帧数**：45（默认 `VC_DEMO_FRAMES=45`，可用环境变量覆盖）。
- **确定性**：同一次 `./cpp/run.sh viewport` 内把 demo 渲染两遍（不同输出目录），`manifest.json`
  `cmp` 逐字节相同；`manifest.json` 的自身 sha256 = `8c749bd1d5e4f2f6c621af0c0e611d8cbc340c442e4728abb8771363690c6283`，
  内含总 digest = `9df05e4cfea935cdd352769c610bf84b81da257b3cf411a08047c1ed31745e7c`。
- **首末帧坐标变化**：frame-0000 view = (5.0000, 4.0000) tiles（英雄居中窗口），frame-0044 view = (0.0000, 0.0000)
  tiles（smoothstep 滑到地图角），中间是整型 smoothstep 子格滑窗。
- 单独跑 CLI（不经 run.sh）：
  ```bash
  g++ -std=c++17 -O2 -Wall -Wextra -Icpp/include \
    cpp/src/vcres_sha256.cpp cpp/src/vcres_inflate.cpp cpp/src/vcres_h3res.cpp \
    cpp/src/vcres_viewport.cpp cpp/src/vcres_viewport_main.cpp -o /tmp/vcres_viewport
  /tmp/vcres_viewport --lod "/home/nick/.wine32-h3m-gate89/drive_c/GOG Games/HoMM 3 Complete/Data" \
    --scene scenes/unified-viewport-cpp-c3-424242.json --out $TMPDIR/vc-c3-demo --frames 45 \
    --gif $TMPDIR/vc-c3-demo/demo.gif --assert-report $TMPDIR/vc-c3-demo/assert.txt
  ```

## 5. vision 复核（首帧 PNG）

`vision_analyze(demo-cpp/frame-0000.png)` 复核结论（2026-12-30）：

- 8 个角色可见（1 英雄 + 7 兵）；英雄在集群最左侧（英雄居中窗口 frame-0000 里英雄在画面横向偏左、纵向居中）。
- 黄色格子线 + 青色格子线**可见**（每格清晰框出）；每个角色位于自己独立格子内，彼此无重叠，无明显越界偏离。
- 修正过程：第一版 vision 报「多角色偏离格子/相互重叠」——根因是兵 sprite 原先按原图 1:1（450×400 画布
  里 88×73 的有效像素 ~ 格高 2 倍）绘制、叠在一起。改为 `vpUnitScale` 按格高（小 1 格/大 1.5 格）缩放后重渲染，
  vision 复核通过。同时修了 nearest-neighbour 采样（改为 dest 像素中心映射，早先是 `(y*h)/dh` 导致英雄
  有效高度只画出 19px，未达 26px 硬断言）。

## 6. dual-compile ledger

`ALLOW_KNOWN_FTLC_DIFF=1 ./cpp/run.sh ledger` 全量重跑：

- 追加 **6 行**（2 个 C3 编译单元 × c++17/c++20/c++23）：
  `cpp/dual/vcres_viewport_main.cpp`、`cpp/src/vcres_viewport_main.cpp`，**全部 MATCH**（g++ 与 ftlc 编译 rc=0、跑输出逐字节一致）。
- 既有行保留重跑；**3 条已知 `__cplusplus` DIFF_RUN**（`cpp/dual/dual_compile_driver.cpp` × 3 std，FTLC 0.5.5
  `-std=c++17/20/23` 恒 `__cplusplus=202302`）保留，不新增 DIFF_RUN。
- 台账总行数见 `devdoc/dual-compile-ledger.tsv`。

## 7. 实测数字汇总

| 项 | 数字 |
|---|---|
| 统一视窗 | 20×12 格 × 32px = 640×384 px（战略=战术同窗口，镜头平移） |
| 编队 | 英雄 1 格 + 7 兵（4 大 2 格 + 3 小 1 格）= 12/15 格 |
| 帧数 | 45 PNG + GIF（45 帧） |
| 落格断言 | 360/360 centre_in=true（45 帧 × 8 单位），frame_failures=0 |
| 英雄有效高度 | 26 px（格高 32px → 81.25%，≥ 80% 且 ≥ 26px） |
| manifest 确定性 | 两次重跑逐字节一致；总 digest `9df05e4cfea935cdd352769c610bf84b81da257b3cf411a08047c1ed31745e7c`，manifest sha256 `8c749bd1d5e4f2f6c621af0c0e611d8cbc340c442e4728abb8771363690c6283` |
| 首末帧坐标 | (5.0000,4.0000) → (0.0000,0.0000) tiles |
| PNG 写出 | clean-room fixed-Huffman deflate + CRC32 + adler32（zlib.decompress 校验通过） |
| GIF 写出 | 6×6×6+灰 256 调色板、标准 LZW（PIL 解码 640×384×45 帧通过） |
| PAL / PCX 读取 | `game.pal` sha256_32 `a6f12ba94642075264d6bf7411b2d2bf`；`ADOPBPNL.PCX` 336×49 8bpp rgba sha256_32 `d250eb42a2c96cb45f1cc884d91181b8`（写入 manifest `pal`/`pcx` 字段） |
| dual-compile | 6 新行全 MATCH；3 条已知 DIFF_RUN 保留 |
| go test ./... | 8 测试包 ok + 4 无测试包（见 §8） |
| C++ 渲染耗时 | 45 帧 4.2s（DEF 解析缓存后；无缓存 ~26s） |

## 8. go test ./...

```
$ go test ./...
ok  	vc/internal/battle	...
ok  	vc/internal/h3res/def	...
ok  	vc/internal/h3res/lod	...
ok  	vc/internal/h3res/pal	...
ok  	vc/internal/h3res/pcx	...
ok  	vc/internal/qb	...
ok  	vc/internal/render	...
ok  	vc/internal/scene	...
?   	vc/cmd/vcdemo	[no test files]
?   	vc/cmd/vcqb	[no test files]
?   	vc/cmd/vcqb-compare	[no test files]
?   	vc/cmd/vcres-manifest	[no test files]
```

## 9. C4 修正（commit 0bcef93 之后，2026-12-30）

C3 交付后核对发现两处缺陷：scene 的 `big` 标志有 3 处与 VCMI doubleWide 真源不符；高亮格框 overlay 画在 sprite 之上，遮住了 sprite 边缘像素。本节修这两处并重跑全部断言。

### 9.1 三处 big 修正（新旧值）

真源：`internal/qb/creatures.json` 的 `double_wide` 字段（VCMI creatures 表，VC 与 gohe 共享同一份快照，sha256 `3a9a35236d45016b43ace701b6bac8170ba89e47f9f91420ea9903edb29839a9`）。交叉核对：本地英雄无敌维基 `https://www.staroceans.com/homm3-kb/pages/<Name>.md` 的 Size 字段（Size 1=格=小，Size 2=2 格=大；实测 Crusader.md Size=1、Pegasus.md Size=2、Mage.md Size=1、Cavalier.md Size=2、Griffin.md Size=2、Pikeman.md Size=1、Archer.md Size=1，与 VCMI 全部一致；两者不一致时以 VCMI doubleWide 为准并注明）。

| stack | creature | double_wide 真源 | 维基 Size | C3 旧 big | C4 新 big |
|---|---|---|---|---|---|
| Crusaders | crusader | **false** | 1 | ~~true~~ | **false** |
| Pegasi | pegasus | **true** | 2 | ~~false~~ | **true** |
| Mages | mage | **false** | 1 | ~~true~~ | **false** |

其余 4 栈不变：Pikemen false、Archers false、Cavaliers true、Griffins true。

两个场景文件同步修正：`scenes/unified-viewport-cpp-c3-424242.json`（C++ 主场景）与 `scenes/unified-viewport-424242.json`（Go T4 场景）。
Pegasi 变 2 格后占 (x,y)+(x+1,y)，故两场景里 Pegasi 的 x 一并右移 1 格以保持不重叠（C++ 场景 (17,9)→占 (17,9)(18,9)；Go 场景 (18,12)→(19,12)）；Crusaders/Mages 变小只释放格子。

编队格数由 12 → **11**（英雄 1 + 大 2 格×3（Cavaliers/Griffins/Pegasi）+ 小 1 格×4（Crusaders/Pikemen/Archers/Mages）= 1+6+4 = 11）。

### 9.2 big 与 doubleWide 真源一致性校验（拒绝渲染 + 回归测试）

- Go 侧 `internal/scene/scene.go`：`Validate()` 末尾调用 `ValidateBigAgainstCreatures()` → `qb.LoadTable()`（嵌入的 creatures.json）→ 每个声明了 `creature` 的 stack `big` 必须等于 `DoubleWide`，不等即返回错误 `scene: stack N (Name): big=… but truth double_wide(key)=…`；未知 creature 亦报错。`TestRejectsBigMismatchAgainstTruth` / `TestRejectsUnknownCreature` / `TestCommittedScenesMatchTruth` 三个回归测试，另有 `TestCrusaderIsSmallPegasusIsBigMageIsSmall` 锁真源三值。
- C++ 侧 `cpp/include/vcres/viewport.hpp` + `cpp/src/vcres_viewport.cpp`：新增 `VpBigTruth`（`vpBigTruthLoad/Parse` 读 creatures.json 的 key/name → double_wide）、`vpSceneCheckBig(sc, truth, &err)`、`vpSetBigTruth()` 钩子；`vpSceneParse` 在 truth 已设时执行该校验，不符返回 `scene: stack N (Name): big=… but truth doubleWide(creature)=…`。
- CLI `cpp/src/vcres_viewport_main.cpp`：新增 `--creatures FILE`（或 `VC_CREATURES` 环境变量，默认由 `cpp/run.sh` 传 `internal/qb/creatures.json`）；truth 未提供且场景含 creature 则拒绝渲染（exit 1）；truth 不符 → `vpSceneLoad` 失败 → exit 1、**不建输出目录**（实测：把 Crusaders 改回 big=true 后运行输出 `vcres_viewport: scene: stack 0 (Crusaders): big=true but truth doubleWide(crusader)=false`，rc=1，输出目录未创建）。
- dual-compile driver `cpp/dual/vcres_viewport_main.cpp`：内联 truth（crusader=false/pegasus=true/mage=false），断言「Crusaders big=true 拒绝、Pegasi big=true 通过、Pegasi big=false 拒绝」并把结果打印为 `truth=1`（g++ 与 ftlc 同输出）。

### 9.3 overlay 新位置：1px 四角 bracket，画在 sprite 之下

- 旧：`drawRect` 2px 完整矩形框，在 sprite 画完之后画（盖在 sprite 之上），实测首帧黄色像素 240 个（2 层 32×32 框：4×32-4 外 + 28 边框），会遮住 sprite 边缘。
- 新：`drawBracket` 1px 四角 bracket（臂长 = 边长的 1/4，夹在 2..8 px），在**地形之后、英雄/兵 sprite 之前**绘制（sprite 覆盖其上的像素）——高亮仍在四角可读，sprite 像素不再被框线盖住。
- 颜色不变：英雄黄 (255,230,0)，兵 青 (0,230,255)。
- 实测（frame-0000.png，RGB 精确值计数）：黄色 **240 → 60** px（4 角 × 15 px，bbox (320,192)-(351,223) = 英雄格）；青色 **2192 → 384** px（7 兵 footprint 的 4 角 bracket，bbox (256,128)-(447,255)）。与 `--no-overlay` 帧逐像素 diff：仅 449 个像素不同（黄 60 + 青 384 + 5 个抗锯齿边界），证明 bracket 只在地形/透明处可见，sprite 像素未被覆盖。
- 透明处理：`blitScaled` 按 `defAlpha(idx)` 判透明（index 0 → alpha 0 → `continue`，不写像素；index 1 → 64、index 4 → 128 为阴影，按比例压暗目标像素），地形按 `idx == 0` 跳过；两处都确认「palette index 0 = 透明」沿用 C2 的 DEF 规则，未改动。

### 9.4 重跑结果（`./cpp/run.sh viewport` + 两次 manifest）

```
[cpp/run.sh] g++ -std=c++17 build of the C++ unified-viewport renderer (C3)
[cpp/run.sh] C++ unified-viewport demo (C3): scene unified-viewport-cpp-c3-424242.json, 45 frames
animated gif -> <out>/demo.gif (45 frames, sha256 288a0032d72bb4d6201cfcb862405c3e0dda807e9ed1059a8606c1caeb01e236)
rendered 45 frames -> <out>
manifest sha256: 37c85d74ce99bb4900ad6b1ad87f49a8ad8ccc180b4f4095b1a375f9a96dfbfb
viewport: 640x384 px (20x12 tiles of 32 px), strategic cells=11 (hero 1 + stacks 7)
placement assert: 360/360 centre_in, frames=45, per-frame expected=8, frame_failures=0
[cpp/run.sh] viewport demo: manifest byte-identical across two runs (78fc7c90301166f29160d6062d534f15be46c808b60155c579c53f547f78be8e)
[cpp/run.sh] viewport demo: 45 PNG frames, hero+7 stacks centre_in asserted
```

- 落格断言按新 cell 数报实际数：**strategic cells=11**（hero 1 + stacks 7；以前 12），45 帧 × 8 = **360/360 centre_in**、frame_failures=0。
- manifest 两次运行逐字节一致，manifest.json sha256 = `78fc7c90301166f29160d6062d534f15be46c808b60155c579c53f547f78be8e`，内含总 digest = `37c85d74ce99bb4900ad6b1ad87f49a8ad8ccc180b4f4095b1a375f9a96dfbfb`。
- 首帧 4 个被改兵的新落格行（assert.txt）：
  - `<Pegasi hero=0 big=1 cell=[384,160..447,191] eff=[392,152..438,199] effH=48 srcEff=88x90 scale=48/90 centre2=(831,352) centreIn=1>`
  - `<Crusaders hero=0 big=0 cell=[352,192..383,223] eff=[352,192..383,223] effH=32 srcEff=92x93 scale=32/93 centre2=(736,416) centreIn=1>`
  - `<Mages hero=0 big=0 cell=[256,192..287,223] eff=[265,192..278,223] effH=32 srcEff=44x103 scale=32/103 centre2=(544,416) centreIn=1>`
  - `<Cavaliers hero=0 big=1 cell=[352,128..415,159] eff=[361,120..405,167] effH=48 srcEff=98x103 scale=48/103 centre2=(767,288) centreIn=1>`
  - `<Griffins hero=0 big=1 cell=[352,224..415,255] eff=[363,216..403,263] effH=48 srcEff=78x91 scale=48/91 centre2=(767,480) centreIn=1>`
  - hero 不变：`<hero hero=1 big=0 cell=[320,192..351,223] eff=[331,195..339,220] effH=26 srcEff=23x58 scale=26/58 centre2=(671,416) centreIn=1>`
- Go 侧 `go run ./cmd/vcdemo demo --scene scenes/unified-viewport-424242.json` 同步重出：strategic cells=11，manifest 总 digest `94ccb7fa9b7ddc79ca95b936ad357d497dcc43da787e133ea6d4659317e79861`（C5 修复后；此前的 `bfa468c0aa9c206e65ebb1cfbd687d207d4ad8b2b6a711ff89dded419116686d` 是旧 Go 全画布缩放实现）。
- dual-compile ledger 新增 C4 行（`cpp/dual/vcres_viewport_main.cpp`、`cpp/src/vcres_viewport_main.cpp` × c++17/20/23）全部 MATCH，见 `devdoc/dual-compile-ledger.tsv`。
- 交付重传：`demo-cpp/`（4 关键帧 + demo.gif + manifest.json + assert.txt）、`demo/`（Go 侧 4 帧 + unified-viewport.gif + manifest.json）已更新；云端 `https://www.staroceans.com/host/2026-12-30/vc-c3-cpp/`（C++ 帧/GIF）与 `vc-demo/`（Go 帧/GIF）重传。
