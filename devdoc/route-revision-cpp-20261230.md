# VC 修订路线（2026-12-30 · nick 裁定：主语言改为 C++ clean-room）

> 依据：nick 2026-12-30 裁定「VC 是把 VCMI 的 C++ 中间模块独立出来的 backup plan，应该是纯 C++；正好用 ftlc 做实战对标（gcc/clang vs ftlc）；GH/gohe 才是纯 Go 重构那条线」。本文件修订 `devdoc/vc-plan.md` 与 `BACKLOG.md` 的路线口径，PM 核后生效。

## 1. 路线变更总览

| 项 | 旧口径（路线 A） | 修订后口径（nick 裁定） |
|---|---|---|
| VC 主语言 | Go clean-room、零第三方依赖（T1 `dependency-research.md` §5 推荐） | **C++ clean-room、零第三方依赖**（只 `#include` C++ 标准库，不复制 VCMI GPL 源码、不引第三方头） |
| 战术核心 | `internal/qb`（Go，T3） | `cpp/`（C++，T5 种子，扩为 Quick Battle 核心 C++ 版） |
| 资源解码与显示 | `internal/h3res` + `internal/render`（Go，T4） | 新增 C++ 版 `cpp/h3res`（LOD/DEF/PCX 解码）+ `cpp/render`（统一视窗 Demo），对齐既有 T4 视觉契约 |
| Go 代码地位 | 主线 | **保留为对照/工具**（`internal/qb`、`internal/h3res`、`cmd/vcdemo` 与 demo GIF 不动，作为 32/32 parity 基准与视觉参照；`go test ./...` 保持全绿） |
| 双编译验证 | T5 口径已定但无 C++ 对象 | 每批 C++ 都过 `/home/nick/opt/ftlc/dual-compile.sh`（g++ vs ftlc 同源码双编译），台账 `devdoc/dual-compile-ledger.tsv` |
| 与 gohe 分工 | 并行、gohe 为参照 | **明确分层**：gohe = 纯 Go 重构线（HEAD 886a655，10 包测试绿）；VC = 纯 C++ clean-room 模块化线 |

## 2. 哪些重写 / 哪些保留

**重写为 C++（VC 主线）**：
1. Quick Battle 核心：`cpp/` 现已有 damage 11+11、8/15 阵型、hex/creature/battle、CLI、selftest（25 条断言）、8 场景 × 4 种子 = 32/32 与 Go 逐项一致；下一步扩完整场景 JSON 解析、行动（move/attack/wait/defend/shoot/cast）、回合状态机与胜负判定的 C++ 版，替代 Go 主线地位。
2. H3 资源解码器：`internal/h3res`（LOD/PAC → DEF 0/1/2/3 → H3 PCX → 透明约定）逐模块写 C++ clean-room 版，对齐 T4 解码证据与输出哈希。
3. 统一视窗 Demo：`internal/render` + `cmd/vcdemo` 的 C++ 版，保持 nick 裁定（战略=战术统一视窗、任意平滑滑动、英雄 1 格 + 7 兵、8/15 格、战略空位排布、行军队形），输出 PNG 帧与确定性哈希，与既有 `demo/manifest.json` 可对照。
4. 双编译台账：每批 C++ 编译单元执行 `dual-compile.sh` 并追加 `devdoc/dual-compile-ledger.tsv`；`verdict != MATCH` 按 T5 口径由 HP C++ Agent 走 godbolt 短链 + 查重 → FTLC issue。

**保留（不动）**：
- `internal/qb`、`internal/h3res`、`internal/render`、`cmd/vcdemo`、`demo/` 全部 Go 资产与视觉 Demo 产物（保留作对照基准与可看的视觉 Demo，不改一行、测试全绿）。
- `devdoc/quickbattle-spec.md` §11 统一视窗裁定、`devdoc/dependency-research.md` 格式证据（作为 clean-room 依据，不照搬 GPL 源码）。
- `devdoc/T5-dual-compile.md` 与 `devdoc/dual-compile-ledger.tsv`（T5 实测记录）。

## 3. 排期与验收数字（建议，待 PM 定）

| 阶段 | 内容 | 验收数字 |
|---|---|---|
| C1（Quick Battle C++ 化） | 把 `cpp/` 从伤害/阵型种子扩为完整 T2 规格实现 | 32/32 parity 扩展到全部场景 × 种子；selftest 0 failed；`go test ./...` 仍全绿 |
| C2（h3res C++ 版） | LOD/PAC + DEF + PCX + 透明 | 与 Go 解码输出逐字节/哈希一致（按 T4 样本） |
| C3（C++ 统一视窗 Demo） | 战略=战术统一视窗 + 平滑 pan + 编队 | 产出 PNG 帧 + manifest 确定性哈希；视觉与 T4 Demo 对齐 |
| C4（持续双编译） | 每批 C++ 过 dual-compile.sh | 台账逐批追加，`MATCH` 数为基；已知 3 条 `__cplusplus` DIFF_RUN（FTLC 文档化行为，非 VC 缺陷）单列，交 HP 处理 |

## 4. VC T5 验收结论（已审阅，收进 VC 验收）

- 任务行 `01a2c673-2fa0-736f-afb0-9d5bd82346b4` = **completed**（另有重复行 `01a2c673-1b43-72ea-a850-c413062b10e1` 已 cancelled）；commit `07891f5` 已在 GitHub `nickhuang99/vc` main。
- 实测：`cpp/run.sh test` → selftest 25 checks 0 failed、Go-vs-C++ parity **32/32 identical**；`cpp/run.sh ledger` → `devdoc/dual-compile-ledger.tsv` **24 行 + 表头，21 MATCH / 3 DIFF_RUN**，3 条 DIFF_RUN 全部是 `cpp/dual/dual_compile_driver.cpp` 打印 `__cplusplus` 的一行（FTLC 0.5.5 `-std=c++17/20/23` 恒为 `202302`，见 FTLC `docs/differences.md` 文档化设计，不是 VC 代码缺陷）；其余 7 个编译单元 × c++17/20/23 全部 MATCH（rc=0、run_rc=0、输出逐字节一致）。
- clean-room：C++ 侧不引 VCMI GPL、不引 gohe、不引任何第三方头；Go 侧一行未改，`go test ./...` 全绿。
- 未决如实记录：C++ 侧仅支持 17×11 默认几何（非默认几何显式报错）、事件输出只做 `--events` 文本流、FTLC `-std=` 差异交 HP C++ Agent 走既有 FTLC issue 流程。
- **验收判定：通过**，作为 VC 主语言转向 C++ 的种子与双编译基线。
