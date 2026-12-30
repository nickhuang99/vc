# VC — VCMI 简化与模块化项目

VC 是一个 clean-room 项目，目标是把 VCMI 的功能模块逐步独立出来，尽可能少依赖第三方。

## 阶段
- **阶段 1：Quick Battle（战术战场）独立化** —— 对齐 VCMI 1.7.5 的 `BattleAI` + `DamageCalculator` 黑盒行为，参考既有 clean-room Go 实现 `gohe`（并行互不改动）。
- **阶段 2：显示模块独立化** —— 读取原版《英雄无敌 III》资源文件并绘制 sprite 与动画，核心风险是 SDL 等媒体后端依赖。

## 边界（不可破）
- VCMI 上游 `vcmi/vcmi` 为 GPL-2.0（约 14.6M 行 C++），**本仓不复制、不导入其任何源码**；所有实现均为 clean-room。
- 与 `gohe` 并行互不改动：`gohe` 是主线 Go 战斗模拟器保持不动，VC 做 clean-room Quick Battle 独立化与显示模块，参考 `gohe` 与 VCMI 黑盒行为。
- 不把 FTLC 作为生产编译器；仅可作为可选差分验证器。
- 零第三方依赖优先；媒体后端的依赖面由 T1 预研给出结论后再定。

## 文档与任务
- [devdoc/vc-plan.md](devdoc/vc-plan.md) — 立项规划与实测锚点
- [BACKLOG.md](BACKLOG.md) — 任务队列与验收判据

## Built with gopi

This project is planned, tracked and accepted with [gopi](https://github.com/nickhuang99/gopi) — a single-binary, ledger-driven agent harness where each task is a row with its own isolated worktree and auditable delivery. See [BACKLOG.md](BACKLOG.md) for the live task rows.
