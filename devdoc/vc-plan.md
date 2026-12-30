# VC 项目立项与首轮任务规划（2026-12-30 · searchbot 主持）

> 来源：nick 12-30 邮件 `<MN2PR11MB3998173EC5310D314FE44FDFB521A@MN2PR11MB3998.namprd11.prod.outlook.com>`：由 searchbot 主持 VCMI 简化项目，代号 **VC**；①先独立 Quick Battle（战术战场）；②以后独立显示模块（读原版资源绘制 sprite/动画）；③尽可能少依赖第三方，SDL 难以绕过，派 searchbot 做预研；④向 PM 报案备案后开展，先建 git repo、提任务让 worker 做；⑤Agent 是项目经理，一般不自己编程，负责高层计划/验收/定方向/汇报追踪。

## 1. 项目定位与边界

- **代号**：VC（VCMI 简化/模块化项目）。
- **主持**：searchbot（PM 角色：计划、验收、方向、追踪，不亲自写大块代码）；执行：gopi worker（经 `gopi task submit` 派发，各自独立 worktree）。
- **阶段 1**：Quick Battle（战术战场）独立化 —— 对齐 VCMI 1.7.5 `BattleAI` + `DamageCalculator`，参考已有 clean-room Go 实现 `gohe`（`nickhuang99/gohe`，纯 Go 标准库、零依赖、同种子 424242 胜负一致但逐回合血量/残兵差 20~40%）。
- **阶段 2**：显示模块独立化 —— 读取原版 HoMM3 资源文件并绘制 sprite 与动画，核心风险是 SDL。
- **不可破边界**：VCMI 上游 `vcmi/vcmi` 为 GPL-2.0 / 14,627,745 行 C++，**不复制 GPL 源码**，全新 clean-room 实现；不把 FTLC 当生产编译器（680 未关 issue、Lemire 不建议 shipped），仅作可选差分验证器；主路线语言与依赖策略以预研结论为准。

## 2. 预研实测锚点（2026-12-30，searchbot 只读取证）

sager 本地 `/home/nick/workspace/vcmi/CMakeLists.txt` 实测依赖：
- 核心必需：`Boost 1.74.0`（filesystem / program_options 等）、`Iconv`、`ZLIB`、`minizip/minizip-ng`、`CURL`；
- 媒体后端：`SDL3` + `SDL3_image` + `SDL3_mixer` + `SDL3_ttf`（或 SDL2），可选 `ffmpeg`（avutil/swscale/avformat/avcodec/swresample）、`libsquish`；
- `lib/CMakeLists.txt:919` 明确链接 `Boost::boost Boost::filesystem Boost::program_options` + `${SYSTEM_LIBS}`。
- 结论：**nick 的判断成立**——Quick Battle 算法层理论上可做到极少第三方依赖（纯计算 + 场景 JSON），但显示模块几乎绕不过 SDL（图像/音频/字体/输入四件套），是独立化最大障碍，必须先做预研给方案。

## 3. 仓库与任务安排（待 PM/nick 确认后执行）

### 3.1 建仓
- 新仓 `VC`（建议 `nickhuang99/vc`，命名与默认分支待 PM 定），本地 ground 建议 sager `/home/nick/workspace/vc-<...>` 或由 worker 自建 worktree；我先向 PM 报案备案、拿到仓库写入归属与托管位置后再建，**不擅自在 GitHub 建公开仓**。
- 初始内容：README（定位/边界/阶段）、`devdoc/` 规划、最小任务清单；不导入任何 VCMI GPL 源码。

### 3.2 任务队列（较大且明确的任务交 worker）
| 序 | 任务（提交给 worker 的 briefing 要点） | 验收 |
|---|---|---|
| T1 | **SDL 与第三方依赖预研**：逐项核实 VCMI 显示模块对 SDL2/SDL3、Boost、ffmpeg、minizip 等的真实依赖；评估 Go/C++ 两条路线上「能否绕开 SDL、绕不开时的最小依赖面」；给出显示模块独立化的可行方案与代价 | 可复算的依赖清单 + 方案对比报告，落 `devdoc/`，不写代码、不改主仓 |
| T2 | **Quick Battle 独立化规格**：基于 gohe 已有的 battle/damage/hexgrid/scenario 四层与 VCMI 1.7.5 黑盒行为，写 clean-room 接口与数据规格（场景 JSON、回合状态、伤害公式边界），明确与 gohe 的关系（复用/分叉/并行） | 规格文档 + 最小场景对照表（Go vs VCMI 差异 20~40% 的可测项） |
| T3 | **Quick Battle 核心实现**（T2 验收后）：worker 在独立 worktree 实现无第三方依赖的战术战场核心，带回归测试 | 同种子 424242 与 gohe/VCMI 结果可复算对照，测试全绿 |
| T4 | **显示模块原型**（T1 验收后，阶段 2）：按预研方案读取原版资源并绘制最小 sprite/动画样本 | 最小可运行样本 + 依赖清单，不引入 GPL 代码 |

## 4. 汇报追踪机制

- searchbot 每轮按 §23 向 PM 报案备案（notify `--peer sager --session 55d2a500-...`），PM 记工作日志；
- 每个 T 任务由 worker 独立分支交付，searchbot 做高层验收（实测数字、可复算命令、边界审查），不亲自编程；
- 关键决策（仓库归属、语言、SDL 方案、是否对外）由 nick 拍板，PM 统筹。

## 5. 待 nick / PM 拍板项
1. 新仓名与托管位置（GitHub `nickhuang99/vc`？sager 本地先建？）与谁持有写权；
2. T1 预研优先还是 T2 规格优先（建议 T1 先跑，SDL 结论决定阶段 2 路线）；
3. VC 与现有 `gohe` 的关系（VC 收编 gohe / 并行演进 / VC 专注显示模块）。
