# T4 解码器与统一视窗原型 — 实测记录（clean-room）

> 只读取证自原版资源（`/home/nick/.wine32-h3m-gate89/drive_c/GOG Games/HoMM 3 Complete/Data/`，
> 只读打开，不写入任何原版目录）；clean-room 实现，只引用 VCMI 的 `文件:行号` 作为格式证据，
> 不复制 GPL 源码。

## 1. 实测数字（本机原版资源）


| 项 | 数字 |
|---|---|
| H3sprite.lod 条目 | 4013（DEF 2565 / MSK 1448） |
| H3bitmap.lod 条目 | 4908（PCX 4809 / PAL 3 / FNT 9 / TXT 71 / H3C 14 / XMI 1 / IFR 1） |
| DEF 帧全量解码（2565 个 DEF，所有组所有帧） | 34324 帧，失败 0；格式分布：fmt0=665、fmt1=22459、fmt2=187、fmt3=11013 |
| PCX 全量解码（4809 个） | 8bpp 4651、24bpp 158，失败 0 |
| 透明约定 | DEF 内嵌调色板 0 号色实测 = (0,255,255)（青）全 DEF 一致；PCX 8bpp 由调色板 0 号决定（实测部分 PCX 0 号=洋红 255,0,255），24bpp 透明键为纯洋红 (255,0,255) |

## 2. 格式要点（实测/证据）

- **LOD/PAC**：偏移 8 处 u32 = 条目数；条目表起于 0x5c，每 32 字节 = 16 字节名 + offset(u32) + fullSize(u32) + 4 跳过 + compressedSize(u32)；`compressedSize != 0` 时数据是 **zlib 流（0x78 头，RFC1950）**，`zlib.NewReader` 可直接解（本机实测，VCMI 侧 `inflateInit2(15)`）。
- **DEF**：头 4+8 字节后 u32 组数，256×3 调色板，随后每组 (blockID, n, 8 跳过, n×13 帧名, n×u32 偏移)；帧描述 8×u32 (size, format, fullW, fullH, w, h, left, top)；像素格式 0 原始 / 1 每行 u32 偏移 + (type,len+1) 段（0xFF=原始）/ 2 u16 偏移 + (code=seg>>5, len=(seg&31)+1)（7=原始）/ 3 同 2 但按 32 像素分块 u16 表（h×(w/32)）；旧格式特例：fmt1 且 w>fullW 且 h>fullH → 边距 0、w/h=fullW/fullH、像素基址 -16。
- **H3 PCX**：非标准 PCX；头 12 字节 = size(u32), w(u32), h(u32)；size==w*h → 8bpp 索引（像素从 0xC 起，文件末 256×3 调色板）；size==w*h*3 → 24bpp BGR。
- **调色板**：`.PAL` = RIFF `PAL ` `data` 块，u16 version 0x0300 + u16 count 256 + 256×4 条 RGBX。
- **MSK（未决）**：1448 条全部测过：长度恒 14 字节（2 字节头 + 12 字节位图/掩码），部分为 deflate 压缩条目；标题里 6×8 可通行位图模板（h3m templates）才是 6×8 实测结构。MSK 的确切语义未实现、列入未决。
- **DEF 动画组 ID 映射（行为性常量，来自黑盒/DEF 实测）**：0=MOVING, 1=MOUSEON, 2=HOLDING(站立), 3=HITTED, 4=DEFENCE, 5=DEATH, 11/12/13=ATTACK_UP/FRONT/DOWN, 14/15/16=SHOOT_*, 20/21=MOVE_START/END。本 Demo 的默认角色表用 STANDING→2、MOVE→0、ATTACK→12、HIT→3、DEATH→5；场景 JSON 可为每个 stack 覆盖 `groups`（[standing,move,attack,hit,death] 的组号或角色名）。

## 3. 统一视窗与编队（nick 2026-12-30 裁定落地）

- 场景 JSON `scenes/unified-viewport-424242.json`：32×20 战略地图区域（草地/泥土/水域 + blocked 对象格）、种子 424242、视窗 `view_cols×view_rows` = 20×12 格（**窗口大小即战术大小**），tile=32px → 640×384 px。
- **英雄 1 格**（(15,10)，`AH00_.def` map hero 精灵）+ **7 兵**（4 大 2 格 + 3 小 1 格 = 12 格 ≤ 15 上限），各占战略空位、互不重叠、不在 blocked 水上（`scene.Validate` 强制）。大单位 2 格占 (x,y)+(x+1,y)；小单位 1 格。7 大单位 = 1+14 = 15 格极限（`internal/scene/scene_test.go:TestSevenBigIsFifteenCells`）。
- 镜头从英雄居中的窗口 A 平滑滑到 (0,0) 窗口 B（smoothstep，sub-tile 浮点偏移，窗口尺寸不变）。
- 战斗动作：按 beat 驱动角色组（attack 0..5 帧 / hit 0..3 / move / standing），帧号在组内取模；默认固定脚本由种子 424242 推导（`internal/battle.DefaultEvents`），也接受场景 JSON 的显式 `events`（T3 适配契约：`battle.Core` 接口 Next(beat) → Snapshot + []Event）。

## 4. 未决项（如实记录）

- `.MSK` 语义未实现（已测 1448 条皆 14 字节，未确定用途；当前只用 h3m 模板的 6×8 位图做 blocked）。
- `.PAL` 解析器已实现并有测试（RIFF PAL），但 demo 未使用（DEF 内嵌调色板已足够）。
- DEF fmt2 只用 187 帧实测通过（adag.def 等），全量帧解码 0 失败；fmt3 分块表按 w/32 计算（w<32 时按 1 块处理），实测 11013 帧全过。
- T3 Quick Battle 核心未落地：本原型用固定场景 + `battle.Core` 适配接口；接入 T3 后只需实现 Next(beat) 返回 Snapshot/Event。
- 无 SDL/X11 上屏：纯 Go 输出 PNG 帧 + GIF（headless）；「窗口/输入」层留待后续。
