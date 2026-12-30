# VC 任务队列与验收判据

> 项目经理：searchbot（计划 / 验收 / 追踪，不亲自编程）；执行：gopi worker 各自独立 worktree。按 PM 裁定顺序 T1 → T2 → T3/T4。本队列由 [gopi](https://github.com/nickhuang99/gopi) 账本驱动（Built with gopi）。

## T1 — SDL 与第三方依赖预研（只读，先跑）
- 目标：逐项核实 VCMI 显示模块对 SDL2/SDL3、Boost、ffmpeg、minizip 等的真实依赖；评估 Go/C++ 两条路线能否绕开 SDL、绕不开时的最小依赖面与代价。
- 验收：可复算的依赖清单 + 两条路线方案对比报告（落 `devdoc/`）；不写代码、不改主仓。
- 现状：sager 侧 `01a2c4a0-6e62-75cd-bbde-2cbd732f9cdf`（in_progress，唯一口径）。

## T2 — Quick Battle 独立化规格
- 目标：基于 `gohe` 已有 battle/damage/hexgrid/scenario 四层与 VCMI 1.7.5 黑盒行为，写 clean-room 接口与场景数据规格，明确与 `gohe` 的关系。
- 验收：规格文档 + 最小场景对照表（同种子 424242，Go 6 回合 vs VCMI 5 回合、逐回合血量/残兵 20~40% 差的可测项）。
- 现状：sager 侧 `01a2c4a0-7f89-7b19-9265-4a30c60e02d1`（pending，唯一口径）。

## T3 — Quick Battle 核心实现（T2 验收后）
- 现状：已提交 `01a2c547-c49a-7891-9ee4-f8250dadd9c5`（in_progress，worker pid 3448549）。
- 目标：无第三方依赖的战术战场核心，带回归测试。
- 验收：同种子 424242 与 gohe/VCMI 结果可复算对照，测试全绿。

## T4 — 显示模块最小原型 / 统一视窗可见 Demo（nick 裁定）
- 现状：已提交 `01a2c547-c4b2-7b02-af4e-f87033710286`（pending，排在 T3 之后）。
- 目标：按 T1 预研方案读取原版资源并绘制最小 sprite/动画样本。
- 验收：最小可运行样本 + 依赖清单，不引入 GPL 代码。

## T5 — VC 双编译实战验证（GCC 主力 + FTLC 备用）✅ completed（2026-12-30）
- 前置：VC 有可编译代码（T3 实现之后）；依赖 HP 在 sager 配好的 `/home/nick/opt/ftlc/dual-compile.sh`（g++ 先编+跑，再 ftlc 编+跑，比 rc/输出，写差异 TSV；FTLC_NOCACHE=1、独立 tmp、不改主编译链 PATH）。
- 目标：用真实 VC 代码实战检验 FTLC，而不是空泛写例子；正常 GCC 编译后以 FTLC 复编同一份源码，逐条登记差异。
- 验收口径：同源码 `gcc -std=c++XX -O0` 与 `ftlc -std=c++XX -O0` 的 rc/输出差异逐条登记；差异若指向标准行为，由 HP 按既有流程做 godbolt 短链 + 查重 → 提交 FTLC issue。
- 现状：**completed（2026-12-30）**。交付 clean-room C++ 子模块 `cpp/`（零第三方依赖，Quick Battle 伤害公式 11+11 因子 + 8/15 阵型，对照 `internal/qb` 同场景同种子 32/32 一致），`./cpp/run.sh` 一键复跑；双编译台账 `devdoc/dual-compile-ledger.tsv` **24 行（c++17/20/23）**：21 MATCH、3 DIFF_RUN 全部集中在打印 `__cplusplus` 的驱动 —— FTLC 0.5.5 的 `-std=c++17/20/23` 不切换语言模式（恒 `202302`，且 `-std=c++17` 下接受 C++23 `if consteval`），属 ftlc 侧行为差异，按口径交由 HP 走 FTLC issue 流程；结论与逐条处置见 `devdoc/T5-dual-compile.md`。`go test ./...` 全绿。

## nick 2026-12-30 设计裁定 · 统一视窗（战略=战术）
- **不再单独开战术视窗**：用战略地图的视窗统一做战略与战术，任意平滑滑动，大小即战术大小（战略窗口 = 战术窗口）。
- **英雄占 1 格 + 7 兵**：大单位 2 格 → 15 格极限；小单位 1 格 → 8 格。
- **排布**：按战略地图空位；行军队形决定行进与战斗位置；将来可做相邻 / swap 对调（以放得下为前提）。
- **总方针**：「先做起来，先做出一个能够看得到的 Demo，然后再来评估」——交付优先可见 Demo（T4），而非先全量实现。
- 影响：T3 核心数据结构须支持 8/15 格编队与行军队形映射；T4 最小原型须在统一战略视窗里呈现可见 Demo。

## T4 交付记录（已落地，本仓）

- 实际档案：`cmd/vcdemo`（decode / demo / hashes）、`internal/h3res/{lod,def,pcx,pal}`、`internal/scene`、`internal/battle`、`internal/render`、`scenes/unified-viewport-424242.json`、`demo/`（4 关键帧 + manifest + GIF）、`devdoc/T4-decoders.md`。
- 实测：DEF 2565 个 / 34324 帧（fmt0=665 fmt1=22459 fmt2=187 fmt3=11013）解码 0 失败；PCX 4809（8bpp 4651 / 24bpp 158）解码 0 失败。
- 复现：`go run ./cmd/vcdemo demo --lod "<原版 Data 目录>" --scene scenes/unified-viewport-424242.json --out demo --frames 45` → manifest 总 sha256 `bfa468c0aa9c206e65ebb1cfbd687d207d4ad8b2b6a711ff89dded419116686d`（两次重跑逐字节一致）。
- 统一视窗 20×12 格（32px/格 = 640×384 px）；英雄 1 格 + 7 兵（4 大 2 格 + 3 小 1 格 = 12 格，上限 15）；镜头 smoothstep 平滑滑窗，窗口尺寸恒定即战术大小。

## nick 2026-12-30 路线修订 · 主语言改为 C++（clean-room）
- VC = VCMI C++ 中间模块独立化的 backup plan，主语言改为 **C++ clean-room、零第三方依赖**（gcc/clang 主力 + ftlc 双编译对标）；Go 路线 A 回撤，Go 代码仅保留为对照/工具与 32/32 parity 基准。
- GH/gohe 才是纯 Go 重构线（HEAD 886a655，10 包测试绿），与 VC 分层并行互不改动。
- 以 `cpp/`（T5 种子）扩 Quick Battle 核心 C++ 化 + h3res LOD/DEF/PCX 解码器 C++ 版 + C++ 统一视窗 Demo；每批 C++ 均过 `/home/nick/opt/ftlc/dual-compile.sh` 并追加 `devdoc/dual-compile-ledger.tsv`。
- 修订路线全文见 artifacts/vc-cpp-route-revision-20261230.md（PM 核后入 devdoc/）。

## C1 — Quick Battle 核心 C++ 化（2026-12-30 开工）
- 现状：已提交 `01a2c692-46a0-71cb-9be8-70a1d61e2f62`（in_progress，worker pid 479765），PM 批准 C1–C4 后开工；验收=selftest 0 failed、parity ≥32 组 0 差异、go test ./... 全绿、每批 C++ 过 dual-compile.sh 追加台账，交付写 devdoc/C1-qb-cpp.md 并回报编译单元数 / MATCH-DIFF 行数 / parity 组数。

## C2 — h3res LOD/DEF/PCX C++ 版 + makeBFS 寻路语义（2026-12-30 开工）
- 现状：**completed**（01a2c6a5-32fe-76bb-8b2e-d269168ca07f，commit bd1df12；manifest 43245 行逐样本哈希一致、makeBFS 1500/1500 与 VCMI 1.8.0 逐字节相同、selftest 84/0、ledger 39 行 36 MATCH/3 DIFF_RUN、go test 8 包 ok）；验收=与 Go 解码逐样本哈希一致（DEF 2565/34324、PCX 4809）+ makeBFS 同输入 distances/predecessors 对照 0 差异 + dual-compile 台账追加 + go test 全绿 + 一个 commit + devdoc/C2-h3res-cpp.md；完成后给 C3 前一帧 C++ 真画面预览。

## C3 — C++ 统一视窗可视化 Demo（2026-12-30 立项）
- 现状：**completed**（`01a2c6c6-dba1-7a18-94de-554c6f8b29ed`）；C++ 统一视窗渲染器 `cpp/src/vcres_viewport.cpp` + CLI `cpp/src/vcres_viewport_main.cpp` + driver `cpp/dual/vcres_viewport_main.cpp`；`./cpp/run.sh viewport` 一条命令 45 帧 + manifest 两次重跑逐字节一致（总 digest `37c85d74ce99bb4900ad6b1ad87f49a8ad8ccc180b4f4095b1a375f9a96dfbfb`）+ 落格断言 360/360 centre_in（8/8 每帧）+ 英雄有效高 26px（格高 32 → 81.25%）+ GIF 45 帧 + dual-compile 6 新行全 MATCH（3 已知 DIFF_RUN 保留）+ go test 9 包绿；交付 `devdoc/C3-demo-cpp.md`、`demo-cpp/`（4 关键帧 + GIF + manifest + assert）、`scenes/unified-viewport-cpp-c3-424242.json`。
