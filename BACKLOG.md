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
- 目标：无第三方依赖的战术战场核心，带回归测试。
- 验收：同种子 424242 与 gohe/VCMI 结果可复算对照，测试全绿。

## T4 — 显示模块最小原型（T1 验收后）
- 目标：按 T1 预研方案读取原版资源并绘制最小 sprite/动画样本。
- 验收：最小可运行样本 + 依赖清单，不引入 GPL 代码。

## T5 — VC 双编译实战验证（GCC 主力 + FTLC 备用）
- 前置：VC 有可编译代码（T3 实现之后）；依赖 HP 在 sager 配好的 `/home/nick/opt/ftlc/dual-compile.sh`（g++ 先编+跑，再 ftlc 编+跑，比 rc/输出，写差异 TSV；FTLC_NOCACHE=1、独立 tmp、不改主编译链 PATH）。
- 目标：用真实 VC 代码实战检验 FTLC，而不是空泛写例子；正常 GCC 编译后以 FTLC 复编同一份源码，逐条登记差异。
- 验收口径：同源码 `gcc -std=c++XX -O0` 与 `ftlc -std=c++XX -O0` 的 rc/输出差异逐条登记；差异若指向标准行为，由 HP 按既有流程做 godbolt 短链 + 查重 → 提交 FTLC issue。
- 现状：口径已定（2026-12-30），待 T3 落地后执行。
