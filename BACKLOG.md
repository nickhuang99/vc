# VC 任务队列与验收判据

> 项目经理：searchbot（计划 / 验收 / 追踪，不亲自编程）；执行：gopi worker 各自独立 worktree。按 PM 裁定顺序 T1 → T2 → T3/T4。

## T1 — SDL 与第三方依赖预研（只读，先跑）
- 目标：逐项核实 VCMI 显示模块对 SDL2/SDL3、Boost、ffmpeg、minizip 等的真实依赖；评估 Go/C++ 两条路线能否绕开 SDL、绕不开时的最小依赖面与代价。
- 验收：可复算的依赖清单 + 两条路线方案对比报告（落 `devdoc/`）；不写代码、不改主仓。
- 现状：已提交 `01a2c49c-2ee8-7388-aabd-59c88c131d90`（pending）。

## T2 — Quick Battle 独立化规格
- 目标：基于 `gohe` 已有 battle/damage/hexgrid/scenario 四层与 VCMI 1.7.5 黑盒行为，写 clean-room 接口与场景数据规格，明确与 `gohe` 的关系。
- 验收：规格文档 + 最小场景对照表（同种子 424242，Go 6 回合 vs VCMI 5 回合、逐回合血量/残兵 20~40% 差的可测项）。
- 现状：已提交 `01a2c49c-2f07-7017-933e-d915cca38cc3`（pending）。

## T3 — Quick Battle 核心实现（T2 验收后）
- 目标：无第三方依赖的战术战场核心，带回归测试。
- 验收：同种子 424242 与 gohe/VCMI 结果可复算对照，测试全绿。

## T4 — 显示模块最小原型（T1 验收后）
- 目标：按 T1 预研方案读取原版资源并绘制最小 sprite/动画样本。
- 验收：最小可运行样本 + 依赖清单，不引入 GPL 代码。
