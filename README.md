# VC — VCMI 简化与模块化项目

VC 是一个 clean-room 项目，目标是把 VCMI 的功能模块逐步独立出来，尽可能少依赖第三方。

## 阶段
- **阶段 1：Quick Battle（战术战场）独立化** —— 对齐 VCMI 1.7.5 的 `BattleAI` + `DamageCalculator` 黑盒行为，参考既有 clean-room Go 实现 `gohe`（并行互不改动）。
- **阶段 2：显示模块独立化** —— 读取原版《英雄无敌 III》资源文件并绘制 sprite 与动画，核心风险是 SDL 等媒体后端依赖。

## T4 显示模块最小原型（本仓已落地）

Go clean-room、零第三方依赖（仅 Go 标准库）的解码包 + 统一视窗渲染 Demo：

- `internal/h3res/lod` — LOD/PAC 条目表 + deflate 解压（zlib）
- `internal/h3res/def` — DEF 帧描述符 + 像素格式 0/1/2/3（含旧格式特例）
- `internal/h3res/pcx` — H3 PCX 8bpp 索引 / 24bpp BGR
- `internal/h3res/pal` — RIFF PAL 调色板
- `internal/scene` — 场景 JSON（战略地图区域、英雄 1 格 + 7 兵、8/15 格编队、战略空位校验）
- `internal/battle` — 战斗核心适配契约（`battle.Core`），固定脚本备用（种子 424242）
- `internal/render` — 统一视窗渲染器（地形瓦片、英雄与部队 sprite、动画组帧、平滑滑窗）
- `cmd/vcdemo` — 可复现命令行入口

### 运行方式

原版资源只读打开（示例路径为 GOG 完整版 Data 目录，请换成你自己的路径）：

```bash
LOD="/home/nick/.wine32-h3m-gate89/drive_c/GOG Games/HoMM 3 Complete/Data"

# 1) 解码清单（全量 DEF 帧 0/1/2/3 + PCX 8/24bpp 校验）
go run ./cmd/vcdemo decode --lod "$LOD" --check

# 2) 渲染统一视窗 Demo（45 帧 PNG + manifest + GIF）
go run ./cmd/vcdemo demo --lod "$LOD" \
  --scene scenes/unified-viewport-424242.json \
  --out demo --frames 45 --gif demo/unified-viewport.gif --gif-every 3

# 3) 复算确定性哈希
go run ./cmd/vcdemo hashes --dir demo
go test ./...
```

`demo` 目录里提交了 4 张关键帧（frame-0000 / 0012 / 0024 / 0044）、`manifest.json`
（每帧 sha256、镜头位置、逐精灵落格记录）与 `unified-viewport.gif`（15 帧）。完整重跑同一命令得到
逐字节相同的 PNG（`manifest.json` 完全一致），manifest 总哈希：

```
94ccb7fa9b7ddc79ca95b936ad357d497dcc43da787e133ea6d4659317e79861
```

**精灵比例（C5 修复）**：`--scale` 现在是「按格适配比例的乘数」，默认 1.0 — 每个兵的有效像素框
等比适配到自己的占地（小兵 1 格、大兵 1.5 格，宽度不超过占地宽），英雄有效高 ≥ 80% 格高
（≥26px），按「有效像素中心对齐格心」锚定；每帧断言 `centre_in`。旧的 `--scale 1`（整张 450×400
画布 1:1 bottom-centre）就是「生物比英雄大数倍」那张 640×384 图的成因，见
`devdoc/C5-sprite-scale-fix.md`。

### 统一视窗与编队（nick 2026-12-30 裁定）

- **统一视窗**：战略 = 战术同一个窗口，20×12 格（32px/格 → 640×384 px）；窗口大小即战术大小，镜头可平滑滑动（smoothstep，sub-tile 浮点偏移）。
- **英雄 1 格 + 7 兵**：英雄占 1 格；7 支队伍中 4 大单位占 2 格、3 小单位占 1 格 = 12 格（上限 15 格 = 英雄 1 + 7 大单位×2）。
- **战略空位排布**：所有单位登记在战略地图坐标上，`scene.Validate` 强制不重叠、不压 blocked/水域、大单位第二格在界内、最多 7 栈、总格数 ≤ 15。
- **行军队形/战斗位置**：战斗动作按 beat 驱动（attack/hit/move/death/standing 对应 DEF 动画组），位置仍由战略格决定（后续可接相邻/swap）。

### 依赖清单

- Go 1.24（仅标准库：`compress/zlib`、`image/png`、`image/gif`、`encoding/binary`、`encoding/json`、`hash/fnv` 等）。**零第三方依赖。**
- 运行时输入：原版 `H3sprite.lod` 与 `H3bitmap.lod`（只读，不入仓）。
- clean-room：不导入 VCMI GPL 源码；不改 `gohe`。

### 未决项（如实记录）

- `.MSK` 语义未实现（实测 1448 条皆 14 字节，用途待确认，见 `devdoc/T4-decoders.md`）。
- `.PAL` 解析已实现并测试，但 demo 使用 DEF 内嵌调色板。
- T3 Quick Battle 核心未落地：本原型用固定场景 + `battle.Core` 适配接口（同种子 424242 确定性脚本），接入 T3 后实现 `Next(beat)` 即可。
- 无 SDL/X11 上屏：输出为 PNG 帧 + GIF（headless）；窗口/输入层留待后续。

## T5 双编译验证（clean-room C++ 子模块，本仓已落地）

零第三方依赖的 C++17 子模块 `cpp/`：复刻 `internal/qb` 的 Quick Battle 伤害公式（11+11 因子）
与 8/15 阵型规则（同场景同种子同结果，8 场景 × 4 种子 = 32/32 一致），并用
`/home/nick/opt/ftlc/dual-compile.sh` 对每个 C++ 编译入口做 `g++ -std=c++XX -O0` vs
`ftlc -std=c++XX -O0` 双编译+运行比较（c++17 / c++20 / c++23），台账在
`devdoc/dual-compile-ledger.tsv`（24 行：21 MATCH，3 DIFF_RUN 为 FTLC 0.5.5 忽略 `-std=`
的 `__cplusplus` 恒 202302 差异，属 ftlc 侧行为问题）。结论见 `devdoc/T5-dual-compile.md`。

```bash
./cpp/run.sh test     # 编译 + 25 条自测 + Go/C++ 32 组对照（快）
./cpp/run.sh ledger   # 重跑双编译台账（需本机 /home/nick/opt/ftlc/dual-compile.sh）
./cpp/run.sh          # 全部
```

### 文档与任务
- [devdoc/vc-plan.md](devdoc/vc-plan.md) — 立项规划与实测锚点
- [devdoc/dependency-research.md](devdoc/dependency-research.md) — T1 依赖预研
- [devdoc/quickbattle-spec.md](devdoc/quickbattle-spec.md) — T2 Quick Battle 规格
- [devdoc/T4-decoders.md](devdoc/T4-decoders.md) — T4 解码器与统一视窗实测记录
- [devdoc/T5-dual-compile.md](devdoc/T5-dual-compile.md) — T5 双编译结论与逐条处置
- [devdoc/dual-compile-ledger.tsv](devdoc/dual-compile-ledger.tsv) — T5 dual-compile 台账（c++17/20/23）
- [cpp/README.md](cpp/README.md) — clean-room C++ Quick Battle 子模块
- [BACKLOG.md](BACKLOG.md) — 任务队列与验收判据

## Built with gopi

This project is planned, tracked and accepted with [gopi](https://github.com/nickhuang99/gopi) — a single-binary, ledger-driven agent harness where each task is a row with its own isolated worktree and auditable delivery. See [BACKLOG.md](BACKLOG.md) for the live task rows.
