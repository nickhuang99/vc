<!-- doc-class: historical -->
# T5 — VC 双编译实战验证（GCC 主力 + FTLC 备用）

> 结论先行：**24 行 dual-compile 记录，21 行 MATCH，3 行 DIFF_RUN 全部集中在
> `cpp/dual/dual_compile_driver.cpp` 打印 `__cplusplus` 的那一行 —— 这是 FTLC 0.5.5
> 的真实行为差异（`-std=c++17/20/23` 不改变 `__cplusplus`，恒为 `202302`），
> 不是 VC 代码缺陷。** 其余 7 个 C++ 编译单元 × c++17/20/23 全部 MATCH
> （rc=0、run_rc=0、输出逐字节一致）。台账在 `devdoc/dual-compile-ledger.tsv`。

## 1. 做了什么

- 新增 clean-room C++ 子模块 `cpp/`（零第三方依赖，只 `#include` C++ 标准库），把
  `internal/qb`（Go T3 实现）的 Quick Battle 伤害公式（11+11 因子）与 8/15 阵型规则
  逐条复刻：`hex.cpp` / `creature.cpp` / `damage.cpp` / `formation.cpp` / `battle.cpp`
  + `vcqb_cli.cpp`（命令行）+ `selftest_main.cpp`（25 条断言）+ `dual/*.cpp`（每模块一个
  `main`，供 `dual-compile.sh` 直接编跑）。
- **同场景同种子同结果**：`./cpp/run.sh test` 跑 8 个场景 × 4 个种子
  （0 / 1 / 42 / 424242）= 32 组，比较 `winner/rounds/aliveA/aliveB` + 逐栈 `(qty,hp,pos)`，
  **32/32 与 Go 逐项一致**。
- **双编译**：`./cpp/run.sh ledger` 用 `/home/nick/opt/ftlc/dual-compile.sh` 对 8 个编译入口
  × c++17/20/23 逐条做 `g++ -std=c++XX -O0` vs `ftlc -std=c++XX -O0` 的编译+运行比较，
  结果写入 `devdoc/dual-compile-ledger.tsv`（24 行 + 表头，含 c++17/20/23 三列 std）。
- `go test ./...` 保持全绿（Go 侧一行未改）。

## 2. 复跑命令与实测输出

```bash
./cpp/run.sh test
```

```
[cpp/run.sh] g++ -std=c++17 build (zero third-party deps)
[cpp/run.sh] self-test (pinned formula + formation contracts)
selftest: 25 checks, 0 failed
[cpp/run.sh] Go-vs-C++ parity check across scenarios x seeds
[cpp/run.sh] parity: 32/32 identical (scenarios: pike angel archer complex dragon halberd hero spell; seeds: 0 1 42 424242)
```

```bash
./cpp/run.sh ledger
```

```
[cpp/run.sh] ledger: 24 rows, 3 divergences -> devdoc/dual-compile-ledger.tsv
```

```bash
go test ./...
```

```
ok  vc/internal/battle 0.004s
ok  vc/internal/h3res/def ... ok  vc/internal/h3res/lod ... ok  vc/internal/h3res/pal
ok  vc/internal/h3res/pcx ... ok  vc/internal/qb 0.332s ... ok  vc/internal/render ... ok  vc/internal/scene
rc=0
```

## 3. 台账（`devdoc/dual-compile-ledger.tsv`）逐条处置

表头：`file  std  gcc_rc  gcc_run_rc  ftlc_rc  ftlc_run_rc  verdict  note`（24 行数据）。

| 组 | 行数 | verdict | 处置 |
|---|---|---|---|
| `cpp/dual/{hex,creature,damage,formation,battle}_main.cpp` × c++17/20/23 | 15 | **MATCH** | 无需处置；g++ 与 ftlc rc/run_rc 均 0、运行输出 md5 一致 |
| `cpp/src/vcqb_cli.cpp` × c++17/20/23 | 3 | **MATCH** | 无需处置 |
| `cpp/src/selftest_main.cpp` × c++17/20/23 | 3 | **MATCH** | 无需处置（ftlc 编译并运行 25 条断言，输出一致） |
| `cpp/dual/dual_compile_driver.cpp` × c++17/20/23 | 3 | **DIFF_RUN** | **FTLC 行为差异（发现 #1，见 §4）**：该驱动打印 `__cplusplus`。ftlc 下恒为 `202302`，g++ 下分别为 `201703` / `202002` / `202100`（-std 对应值），故 `out_md5` 不同（g++ 侧 12896969 / 1df60293 / 0547021c，ftlc 侧恒 8f16b65d），`run_rc=0/0` 两边都成功 |

结论行：**所有 21 条非 `__cplusplus` 行全部 MATCH；3 条 DIFF_RUN 全部是同一 FTLC
`-std=` 语义差异，不是 VC 源码问题。**

## 4. 发现 #1 — FTLC 0.5.5 忽略 `-std=c++17/20/23` 的语言模式（`__cplusplus` 恒 202302）

实测（本机，`/home/nick/opt/ftlc/current/ftlc`，sha256
`2d10f303ee3d57c4d565b02c313d2d585c59ec1602b83d92bd54fc32983e6ab7`；g++ 12.3.0）：

```cpp
#include <cstdio>
int main(){ std::printf("%ld\n", (long)__cplusplus); return 0; }
```

| `-std=` | g++ `__cplusplus` | ftlc `__cplusplus` |
|---|---|---|
| c++17 | 201703 | 202302 |
| c++20 | 202002 | 202302 |
| c++23 | 202100 | 202302 |

并且 ftlc 在 `-std=c++17` 下**接受** C++23 语法 `if consteval { }`，而 g++ 在
`-std=c++17` / `-std=c++20` 下拒绝/警告（`expected '(' before 'consteval'` /
`'if consteval' only available with '-std=c++2b'`）。即 ftlc 的 `-std=` 只被解析
（`-std=c++99` 会报 `unknown language standard`，rc=2），但不切换前端语言模式 ——
**ftlc 恒按 C++23 编译**，`__cplusplus` 因此恒为 202302。

**处置（按 T5 验收口径）**：

- 这是 **ftlc 侧的行为差异**，不是 VC 代码缺陷；VC 的 7 个编译单元都不依赖
  `__cplusplus` 分支，所以全部 MATCH。
- 按 BACKLOG T5 口径「差异若指向标准行为，由 HP 按既有流程做 godbolt 短链 + 查重 →
  提交 FTLC issue」：本差异属「编译器是否遵守 `-std=` 标准模式」的标准行为问题，
  **交由 HP C++ Agent 走既有 FTLC issue 流程**（godbolt 短链 + 查重 + 复现）。VC 侧
  只登记，不代替 HP 提 issue；本仓不改 `/home/nick/opt/ftlc`。
- 已保留最小复现（上面 4 行 `cc.cpp`）；`dual_compile_driver.cpp` 保留打印
  `__cplusplus` 的行为，让台账如实记录这条差异，不用「绕过」掩盖它。

## 5. 与 T3/T4 的关系

- `internal/qb`（Go）**一行未改**；C++ 侧只读共用 `internal/qb/creatures.json`
  （编译期 `-DCVC_CREATURES_JSON=...`）。`go test ./...` 全绿。
- clean-room：C++ 代码不引 VCMI GPL、不引 gohe、不引任何第三方头文件。
- T4 的 `cmd/vcdemo` 与 demo 资产未改。

## 6. 未决 / 如实记录

- C++ 侧只支持 17×11 默认战场（非默认几何在 `specOptions` 里显式报错，未做 scaledLayouts）。
- C++ 事件输出只做 `--events` 文本流，不做 Go `--events` 的完整 JSONL schema。
- FTLC `-std=` 差异（§4）由 HP 决定是否提 issue；VC 台账已如实记录 3 条 DIFF_RUN。
- `./cpp/run.sh ledger` 依赖 `/home/nick/opt/ftlc/dual-compile.sh`（本机已装，md5
  `6746752183b96af8ff947e47722b606e`）；无 ftlc 的机器上 `run.sh test` 仍可跑（只需 g++ 与 go）。
- 若需在 CI 里接受这条已知差异：`ALLOW_KNOWN_FTLC_DIFF=1 ./cpp/run.sh ledger`。
