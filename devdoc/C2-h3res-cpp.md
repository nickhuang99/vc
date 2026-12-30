<!-- doc-class: historical -->
# VC C2：h3res C++ clean-room 版 + makeBFS 寻路语义

> 任务行 `01a2c6a5-32fe-76bb-8b2e-d269168ca07f`（VC C2）。基线 `45eb8c2`（C1 之上）。
> Go 侧 `internal/qb`、`internal/h3res`、`internal/render` 一行未改；只新增 `cmd/vcres-manifest`（对照工具）与 `cpp/` 下 C++ 文件。

## 1. 结果一句话

把 Go `internal/h3res`（LOD/PAC → RIFF PAL → DEF 0/1/2/3 → H3 PCX + 透明约定）逐模块写成
clean-room C++17（只标准库：自写 SHA-256、自写 RFC1950/1951 inflate、自写 DEF/PCX/PAL 解码），
并用 VCMI 1.8.0 `CBattleInfoCallback::makeBFS` / `getFlyingReachability` 的语义补了 C++ 寻路。

实测（原版 Data 目录只读）：

| 项 | 数字 |
|---|---|
| Go/C++ 逐样本哈希清单 | 43245 行逐行相同（sha256 `2ab519d2f499ce5b5a02ae506534d3da14777358a87674d624738993c5c601f8`） |
| DEF 条目 / 帧 | 2565 / 34324（fmt0=665 fmt1=22459 fmt2=187 fmt3=11013，0 失败） |
| PCX 条目 | 4809（8bpp 4651 / 24bpp 158，0 失败） |
| PAL 条目 | 3 |
| makeBFS 对照 | 1500/1500 case 的 187 distances + 187 predecessors 与 VCMI 1.8.0 实测逐字节相同（sha256 `40fcbd5ed7ab1fed0bc6d1a4b2f3a39b14ce16b3438d501fa1031e64e2660b31`） |
| C++ selftest | 84 checks, 0 failed |
| dual-compile ledger | 见 §5（新增 4 个编译单元 × 3 std = 12 行） |
| go test ./... | 9 包 ok（8 原有 + 0 新增测试包；新 cmd 无测试文件） |

## 2. 本次新增文件

| 路径 | 内容 |
|---|---|
| `cpp/include/vcres/sha256.hpp`, `cpp/src/vcres_sha256.cpp` | clean-room SHA-256（FIPS 180-4），清单哈希用 |
| `cpp/include/vcres/inflate.hpp`, `cpp/src/vcres_inflate.cpp` | clean-room zlib(RFC1950)/deflate(RFC1951) 解压（stored/fixed/dynamic，adler32 校验） |
| `cpp/include/vcres/h3res.hpp`, `cpp/src/vcres_h3res.cpp` | LOD/PAC 目录（大小写不敏感查找、zlib 失败回落裸 deflate）、RIFF PAL、DEF（含旧格式特例 fmt1 w>fullW&&h>fullH 基址 -16）、H3 PCX 8/24bpp、透明约定 `defAlpha(0=0,1=64,4=128,else=255)` 与 `pcxRGBA` |
| `cpp/include/vcres/makebfs.hpp`, `cpp/src/vcres_makebfs.cpp` | makeBFS 语义（FIFO +1、accessibleCache 预计算、7 态可及性 + 双宽、阻挡跳过（isInObstacle，忽略 knownAccessible）、`destructibleEnemyTurns` 附加代价、GATE_BRIDGE 特例、飞行几何距离 + predecessor=start） |
| `cpp/src/vcres_manifest.cpp` | C++ 逐样本清单工具（与 Go `cmd/vcres-manifest` 同格式同排序） |
| `cpp/src/vcres_bfs.cpp` | makeBFS 文本协议驱动 + `--gen N` 确定性 case 生成器 |
| `cpp/src/vcres_selftest_main.cpp` | 84 条断言（sha/inflate/lod/pal/pcx/def 4 格式/makeBFS 全部语义） |
| `cpp/dual/vcres_crypto_main.cpp`, `vcres_h3res_main.cpp`, `vcres_makebfs_main.cpp` | 3 个双编译 driver（g++ vs ftlc 输出必须一致） |
| `cmd/vcres-manifest/main.go` | Go 对照工具（只读 decoder，不改任何既有 Go 包） |
| `cpp/run.sh` | 新增 `vcres` 模式；`test`/`all` 里加 vcres build/selftest/manifest diff/makeBFS parity；ledger 加 3 driver + selftest × 3 std |

## 3. 逐样本哈希对照方法

1. Go：`go run ./cmd/vcres-manifest --lod "<原版 Data 目录>"` → 每样本一行，按字典序排序：
   - `DEF <name> type=.. WxH groups=.. pal=<sha256[:32]> names=<sha256[:32]>`
   - `DEFFRAME <name> g=.. i=.. fmt=.. full=WxH w=.. h=.. l=.. t=.. px=<sha256[:32]> rgba=<sha256[:32]>`
     （`px` = 解码后调色板索引 W*H 字节；`rgba` = 按 defAlpha 规则合成 fullW×fullH RGBA 画布，验证透明约定）
   - `PCX <name> bpp=.. WxH px=<..> pal=<..> rgba=<..>`（rgba = `pcx.RGBA(true)` 的 RGBA 字节）
   - `PAL <name> pal=<..>`；其余 LOD 条目 `LODSP/LODBM <name> len sha`
2. C++：`cpp/src/vcres_manifest.cpp` 同一输出格式、同一排序（`std::sort` 与 Go `sort.Strings` 对 ASCII 行等价）。
3. 比较：`diff go-manifest.txt cpp-manifest.txt` 为空 → 43245 行一致。证据见
   `/home/nick/.gopi/sessions/01a2c6a5-32fe-76bb-8b2e-d269168ca07f/evidence/{go,cpp}-manifest.txt`。
4. 哈希取 sha256 前 32 hex（128 bit），format 分布由 `DEFFRAME fmt=` 可数。

## 4. makeBFS 与 VCMI 1.8.0 同输入对照

- **语义来源（只读码，不复制 GPL）**：
  `lib/battle/CBattleInfoCallback.cpp:1340-1420`（makeBFS）、`:1423-1441`（isInObstacle）、`:1431-1450`（getStoppers）、
  `:1547-1590`（getReachability / getFlyingReachability）、`lib/battle/AccessibilityInfo.cpp:17-62`（accessible/tileAccessibleWithGate）、
  `lib/battle/BattleHexArray.cpp:54-105`（neighbour 预计算，只取 col 1..15 = isAvailable）。
- **VCMI 无头 harness**（证据目录，不在仓库里）：
  `/home/nick/.gopi/sessions/01a2c6a5-32fe-76bb-8b2e-d269168ca07f/vcmi_harness/vcmi_makebfs_harness.cpp`
  - 链接预编译 `/home/nick/workspace/vcmi/build/bin/libvcmi.so`（VCMI 源码零改动），
    子类 `CBattleInfoCallback` 暴露 protected `makeBFS`，走真实 `getReachability()` 驱动飞行分支；
    `ReachabilityInfo()` 的 inline 构造在 harness TU 里补一份（libvcmi.so 未导出）。
  - 输入协议（文本行）：`CASE id start dw side canUseGate flying bypass ignore gateState nstop <stops> 187 <acc> 187 <turns> nk <known>`
  - 输出：`CASE id <187 distances> | <187 predecessors>`（与 `cpp/src/vcres_bfs.cpp` 完全同格式）。
- **case 生成器**（`vcres_bfs --gen 1500`，确定性 SplitMix64）：随机 acc（ACCESSIBLE/SIDE_COLUMN/ALIVE_STACK/OBSTACLE/GATE/UNAVAILABLE）、
  起点、双宽、side、canUseGate、flying、bypass、destructibleEnemyTurns 代价、stoppers。
- **实测**：1500/1500 行 `cmp` 相同（`cpp/run.sh vcres` 自动跑：harness 与 C++ 两个二进制吃同一份 cases，输出比对）。
- **实测中发现的两条 VCMI 行为细节（已写进 C++ 语义）**：
  1. 飞行分支 `getFlyingReachability()` 完全不用传入的 accessibility 数组，而是用 `getAccessibility(*knownAccessible)` 重算；
     harness 的 battle 是平坦战场（仅侧列），所以生成器的 flying case 也按这个口径给 acc。
  2. `isInObstacle()` / `getStoppers()` 调的是 `battleGetGateState()`：`battleGetFortifications().wallsHealth == 0` 时它返回
     `EGateState::NONE`。harness 无城镇 → 生效 gateState 恒为 NONE（`gateState=4` 时实测 VCMI 仍走 94 号 GATE_BRIDGE 的 stopper 过滤分支与否由
     wallsHealth=0 短路掉，所以生成器固定传 0；C++ 侧保留 gateState 参数供有城镇时使用）。
  3. 另一条：`makeBFS` 的 stopper 过滤传的是 `checkParams`（`ignoreKnownAccessible=true` + `knownAccessible`），
     也就是说 stopper 命中 knownAccessible 的格不阻断 —— C++ `bfsIsInObstacle` 按同一口径实现（曾误传 `p.stoppers`/`p.ignoreKnownAccessible` 导致 1 个 pred 差，已修）。

## 5. dual-compile ledger

`./cpp/run.sh ledger`（`ALLOW_KNOWN_FTLC_DIFF=1` 接受 C1 已记录的 3 条 `__cplusplus` DIFF_RUN）：

- 新增编译单元 4 个 × std c++17/c++20/c++23 = **12 新行**：
  `cpp/dual/vcres_crypto_main.cpp`、`cpp/dual/vcres_h3res_main.cpp`、`cpp/dual/vcres_makebfs_main.cpp`、`cpp/src/vcres_selftest_main.cpp`
- 旧 27 数据行保持（同 driver 同 std 重跑）；台账总行数见 `devdoc/dual-compile-ledger.tsv`。
- 新 12 行全部 **MATCH**（g++ 与 ftlc 编译 rc=0 且运行输出逐字节相同）。

## 6. 验证命令与原始输出

```
$ ./cpp/run.sh vcres
[cpp/run.sh] vcres self-test (sha256/inflate/lod/pal/def/pcx/makebfs contracts)
vcres selftest: 84 checks, 0 failed
[cpp/run.sh] vcres Go-vs-C++ per-sample hash manifest diff
[cpp/run.sh] go : summary def_entries=2565 def_frames=34324 pcx_entries=4809 pal_entries=3 lines=43245
[cpp/run.sh] cpp: summary def_entries=2565 def_frames=34324 pcx_entries=4809 pal_entries=3 lines=43245
[cpp/run.sh] vcres manifest: 43245 sample lines identical (sha256 2ab519d2f499ce5b5a02ae506534d3da14777358a87674d624738993c5c601f8)
[cpp/run.sh] makeBFS C++ vs VCMI 1.8.0 headless harness (1500 cases)
[cpp/run.sh] makeBFS parity: 1500/1500 cases identical distances+predecessors (sha256 40fcbd5ed7ab1fed0bc6d1a4b2f3a39b14ce16b3438d501fa1031e64e2660b31)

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

一键全跑：`./cpp/run.sh all`（需原版 Data 目录与 harness，均可用环境变量覆盖 `VC_DATA_DIR` / `VCMI_HARNESS`）。

## 7. C3 前一帧真画面预览（复跑命令与确定性哈希）

C2 尚未含 C++ 渲染（C3 = C++ 统一视窗 Demo）。C2 这一帧真画面预览走现有 Go T4 渲染器（`internal/render`，未改动），
与 `demo/manifest.json` 的 frame-0000 哈希一致，作为 C3 的对照基准：

```bash
go run ./cmd/vcdemo demo \
  --lod "/home/nick/.wine32-h3m-gate89/drive_c/GOG Games/HoMM 3 Complete/Data" \
  --scene scenes/unified-viewport-424242.json --out /tmp/vcres-preview --frames 1
# rendered 1 frames -> /tmp/vcres-preview
# manifest sha256: a6a2f408664761beff386c2fa208dd66bcc8641c1009aa40077079667c4bfc05
sha256sum /tmp/vcres-preview/frame-0000.png
# 0e80114a75de5d87fc94818e21a714a97f12f1857b3f158d579602d68e69b992  frame-0000.png
```

- 帧文件 sha256：`0e80114a75de5d87fc94818e21a714a97f12f1857b3f158d579602d68e69b992`
  （= `demo/manifest.json` 里 `frame-0000.png` 的 sha256，说明 1 帧复跑与 45 帧 demo 的第 0 帧一致）
- 1 帧 manifest 汇总 sha256：`a6a2f408664761beff386c2fa208dd66bcc8641c1009aa40077079667c4bfc05`
- 证据副本：`/home/nick/.gopi/sessions/01a2c6a5-32fe-76bb-8b2e-d269168ca07f/evidence/preview-frame-0000.png`
- C3 交付时应用 C++ 渲染复现同 scene 的同一帧并比对上表 sha256（或记录预期差异并归因）。

## 8. 已知边界

- C++ inflate 只按 RFC1951 实现了 stored/fixed/dynamic 三种块；原版 LOD 全量 43245 样本实测 0 失败（zlib header + adler32 校验通过）。
- LOD 读取先 zlib 后裸 deflate 回落，与 Go 一致；无压缩条目直接切片。
- makeBFS 的 `gateState` 语义需要城镇模型才算"生效值"，C++ 参数留了 `gateState`，对照时按 VCMI harness 口径传 0。
- 寻路对照只覆盖 makeBFS / flying 两个纯函数（不涉及 `getAccessibility` 的城墙/障碍构造，那部分在 harness 里用直接给的 acc 数组）；
  8 态可及性中 DESTRUCTIBLE_WALL / UNAVAILABLE / SIDE_COLUMN 的语义与 VCMI 的 `tileAccessibleWithGate` 一致（都不是 ACCESSIBLE、GATE 外全拒绝）。
