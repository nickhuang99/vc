# VC T1 — 显示模块第三方依赖预研（只读预研，clean-room）

> 范围：只读取证 `/home/nick/workspace/vcmi` 的显示模块及其第三方依赖，评估 Go 与 C++ 两条路线，给出最小依赖面与 HoMM3 资源最小解码器清单与明确建议。
> 约束：不写产品代码；不复制 VCMI GPL-2.0 源码（只引用 `文件:行号` 作为证据）；所有数字可复算。

## 0. 取证基线（可复算）

| 项 | 值 | 复算命令 |
|---|---|---|
| VCMI 源码树 | `/home/nick/workspace/vcmi`，HEAD `319be551f5c51e131728c87e13c53e76b638150d`（`git describe` = `1.8.0`，末次提交 2026-12-23） | `git -C /home/nick/workspace/vcmi log -1 --format='%H %ci %s'` |
| VCMI 许可 | GPL-2.0（`license.txt:1-2`） | `head -5 /home/nick/workspace/vcmi/license.txt` |
| 已安装参考客户端 | `/home/nick/workspace/vcmi-install/bin/vcmiclient`，`VCMI 1.6.0` | `ldd /home/nick/workspace/vcmi-install/bin/vcmiclient \| wc -l` → 178 行 / 176 条 `=>` |
| 本机工具链 | `go1.24.0 linux/amd64`；`g++ (Ubuntu 12.3.0-1ubuntu1~22.04.5) 12.3.0` | `go version; g++ --version` |
| 游戏数据 | `/home/nick/.local/share/vcmi/Data/`（见 §4 表） | `ls -la /home/nick/.local/share/vcmi/Data` |

## 1. 第三方依赖逐项清单（CMake 声明 + 实际使用点）

"声明处"是构建系统要求；"使用处"是代码里真正 include/调用第三方 API 的位置（至少 1 条，均 `文件:行号`）。

### 1.1 核心库 libvcmilib（`vcmiMain`，与显示后端无关）

| 依赖 | 声明处 | 使用处（证据） | 何时必需 |
|---|---|---|---|
| Boost（headers，1.74.0+） | `CMakeLists.txt:591,595` | 80 个文件用 `boost::filesystem`（lib 内 41 个）；Boost 头覆盖 `<boost/foreach.hpp>`、`<boost/range/size.hpp>`、`<boost/container/small_vector.hpp>` 等 | 总是 |
| Boost::filesystem | `lib/CMakeLists.txt:919` | `lib/filesystem/CArchiveLoader.h:57`、`lib/filesystem/CArchiveLoader.cpp:39`、`lib/texts/TextOperations.cpp:18` 等 80 文件 | 总是 |
| Boost::program_options | `lib/CMakeLists.txt:919` | `server/CVCMIServer.cpp:48`、`clientapp/EntryPoint.cpp:44`（`lib/` 里只有 CMake 声明，无 C++ 使用） | 总是（链接声明） |
| Boost::iostreams | `CMakeLists.txt:592-593,595` | 仅 launcher 内嵌 innoextract（`launcher/lib/innoextract/CMakeLists.txt:189`） | 仅 `ENABLE_INNOEXTRACT`（launcher） |
| Iconv | `CMakeLists.txt:601` | `lib/texts/TextOperations.cpp:18`（`<iconv.h>`）、`:46`（`iconv_open`） | 总是（文本编码转换） |
| ZLIB | `CMakeLists.txt:603` | `lib/filesystem/CCompressedStream.cpp:13`（`<zlib.h>`）、`:137`（`inflateInit2`） | 总是（LOD 压缩条目 / gzip 流） |
| minizip / minizip-ng | `CMakeLists.txt:609-613` | `lib/filesystem/MinizipExtensions.h:12-20`；`lib/filesystem/CZipLoader.cpp:123`（`unzOpen2_64`） | 总是（zip 读写：mod/save/vmap） |
| CURL（libcurl） | `CMakeLists.txt:410,615-617` | `lib/network/HttpDownloader.cpp:13`（`#ifdef ENABLE_LIBCURL`）、`:22`（`<curl/curl.h>`） | 仅 `ENABLE_LAUNCHER=ON`（`CMakeLists.txt:410`：`set(ENABLE_LIBCURL ${ENABLE_LAUNCHER})`） |
| TBB | `CMakeLists.txt:755`；`lib/CMakeLists.txt:922-924` | `lib/AsyncRunner.h`、`lib/CThreadHelper.cpp`、`lib/bonuses/CBonusSystemNode.h`、`lib/modding/CModHandler.cpp`、`lib/rmg/ModificatorScheduler.cpp` | `NOT ENABLE_MINIMAL_LIB`（`lib/CMakeLists.txt:922`） |
| LuaJIT / Lua | `CMakeLists.txt:756-767` | 脚本支持（`lib/scripting/`） | `NOT ENABLE_MINIMAL_LIB` |
| SQLite3 | `CMakeLists.txt:678` | lobby 数据库 | 仅 `ENABLE_LOBBY` |

### 1.2 客户端显示后端（`ENABLE_CLIENT=ON` 才进入，`CMakeLists.txt:619-675,890-896`）

| 依赖 | 声明处 | 使用处（证据） | 何时必需 |
|---|---|---|---|
| ffmpeg（avutil/swscale/avformat/avcodec/swresample） | `CMakeLists.txt:620-622`（`find_package(ffmpeg REQUIRED ...)`） | `clientsdl2/media/CVideoHandler.cpp:32-37`（6 个头）、`:119-168`（avio/avformat_open_input/avcodec_find_decoder）、`:245`（转 RGB32）；`clientsdl3/media/CVideoHandler.cpp:33-37` | 仅 `ENABLE_CLIENT && ENABLE_VIDEO` |
| libsquish | `CMakeLists.txt:624` | `client/render/hdEdition/DdsFormat.cpp:19`（`<squish.h>`）、`:127`（`squish::DecompressImage`）；仅 HD edition DDS 纹理 | `ENABLE_CLIENT` 下无条件 `REQUIRED`，实际仅 1 个文件用 |
| SDL2 核心 | `clientsdl2/CMakeLists.txt:1`（`find_package(SDL2 REQUIRED)`），链接 `clientsdl2/CMakeLists.txt:120-122`；入口 `clientapp/CMakeLists.txt:48-49` | 31 个 `clientsdl2/**` 文件 include SDL 头（`grep -rlE '#include *[<"](SDL\|SDL_image\|SDL_mixer\|SDL_ttf)' clientsdl2` = 31） | SDL2 后端（默认） |
| SDL2_image | `clientsdl2/CMakeLists.txt:2,4-8` | `clientsdl2/render/CBitmapHandler.cpp:19,130`（`IMG_Load_RW`）、`clientsdl2/render/SDLImage.cpp:30`、`clientsdl2/render/CanvasImage.cpp:21`、`clientsdl2/render/CBitmapFont.cpp:31` | SDL2 后端 |
| SDL2_mixer | `clientsdl2/CMakeLists.txt:9,10-15` | `clientsdl2/media/CAudioBase.cpp:13,22`（`Mix_OpenAudio`）、`clientsdl2/media/CSoundHandler.cpp:18,90`（`Mix_LoadWAV_RW`）、`clientsdl2/media/CMusicHandler.cpp:25,261`（`Mix_LoadMUS_RW`） | SDL2 后端 |
| SDL2_ttf | `clientsdl2/CMakeLists.txt:16,17-22` | `clientsdl2/render/CTrueTypeFont.h:14`、`clientsdl2/render/CTrueTypeFont.cpp:42-45`（`TTF_Init` / `TTF_OpenFontRW`）、`:146`（`TTF_RenderUTF8_Blended`） | SDL2 后端 |
| SDL3 核心/图像/音频/字体 | `CMakeLists.txt:652-662`（QUIET 探测后自动决定 `ENABLE_SDL3`）；`clientsdl3/CMakeLists.txt:1-4`（REQUIRED）；链接 `clientsdl3/CMakeLists.txt:114-118` | 31 个 `clientsdl3/**` 文件 include `<SDL3/...>`；`clientsdl3/render/ScreenHandler.cpp:306,465`（`SDL_Init`、`SDL_CreateRenderer`） | 可选 SDL3 后端 |
| Qt（Widgets，可选 Linguist/Svg/Xml） | `CMakeLists.txt:722,739` | launcher / mapeditor | 仅 `ENABLE_LAUNCHER` / `ENABLE_EDITOR` |
| innoextract（内嵌，用 Boost::iostreams + program_options） | `launcher/CMakeLists.txt`、`launcher/lib/innoextract/CMakeLists.txt:189` | launcher GOG 解包 | 仅 `ENABLE_INNOEXTRACT` |
| fmt / glaze / discord-rpc | `client/CMakeLists.txt:495-504` | Discord 状态 | 仅 `ENABLE_DISCORD` |
| SDL2（launcher 侧 gamepad） | `launcher/CMakeLists.txt:283-287` | `launcher/gamepadHandler.cpp:14-18`、`launcher/settingsView/csettingsview_moc.cpp:31-33` | 仅 launcher |

### 1.3 结构事实（决定路线）

| 事实 | 证据 | 含义 |
|---|---|---|
| `lib/` 里 **0 个** SDL include | `grep -rcE '#include *[<"]?SDL' lib --include=*.cpp --include=*.h` 求和 = 0 | 引擎核心与显示后端已经彻底分层，显示模块可独立于 `lib/` 评估 |
| SDL include 只在 4 处子树 | `client` 4 文件；`clientsdl2` 31 文件；`clientsdl3` 31 文件；`launcher` 2 文件 | 媒体后端是**可替换薄层**（`vcmisdl2` / `vcmisdl3` 两个 static 库，`client/CMakeLists.txt:472-474` 选 `${VCMI_MEDIA_BACKEND}`） |
| SDL 家族符号总量 | `clientsdl2+clientsdl3+client+launcher` 中互异符号：`SDL_` 491、`IMG_` 4、`Mix_` 25、`TTF_` 34（合计 554） | 后端接口面很大但工具函数集中（Surface/Palette/Texture 为主） |
| `clientsdl3` 尚未完成 | `clientsdl3/CMakeLists.txt:109-110` 注释"仍然是未改动的 SDL2 实现，只是 SDL3 移植的起点，尚不是可用后端" | 上游自己也在做 SDL3 迁移，说明 SDL 版本是外部不确定成本 |
| `ENABLE_SDL3` 默认依赖探测结果 | `CMakeLists.txt:652-662` | SDL3 全家桶缺一即回退 SDL2 |
| SDL2 后端被上游标记为废弃 | `CMakeLists.txt:672` | 长期绑定 SDL 会把 VC 绑到上游的迁移节奏上 |
| lib 链接面 | `lib/CMakeLists.txt:917-920`：`minizip::minizip ZLIB::ZLIB Iconv::Iconv ${SYSTEM_LIBS} Boost::boost Boost::filesystem Boost::program_options` | 核心必需面 = Boost(filesystem/program_options) + Iconv + zlib + minizip（+TBB/Lua 除非 MINIMAL_LIB） |
| 已装客户端的传递依赖 | `ldd vcmiclient` 176 条：libSDL2/Image/Mixer/TTF、libav*/libsw*、libboost_locale/thread/chrono、libtbb、libminizip、libz、libpng/jpeg/tiff/webp、freetype/harfbuzz、pulse/asound、X11/wayland/drm/gbm | "装 SDL 四个包"是假象：真实落地是 170+ 个共享库 |

## 2. 关键文件格式解码器证据（VCMI 里怎么读 HoMM3 资源）

| 格式 | VCMI 实现位置（只给路径行号，不抄源码） | 关键事实 |
|---|---|---|
| 归档 .LOD/.PAC | `lib/filesystem/CArchiveLoader.cpp:42-43,54-101` | 偏移 8 处 u32 = 条目数；条目表起于 `0x5c`，每条 32 字节 = 16 字节文件名 + offset(u32) + fullSize(u32) + 4 字节跳过 + compressedSize(u32)（`:68-77`） |
| 归档 .VID / .SND | `lib/filesystem/CArchiveLoader.cpp:44-47,103-139,141-169` | .SND 名 40 字节、名字后补 `.wav`（`:151-160`）；.VID 同 40 字节名 + offset，大小由下一个偏移差得 |
| 压缩条目（deflate） | `lib/filesystem/CArchiveLoader.cpp:177-182`；`lib/filesystem/CCompressedStream.cpp:133-137` | `compressedSize != 0` → `inflateInit2(wbits=15)`（裸 deflate，非 gzip） |
| DEF 精灵动画 | `client/render/CDefFile.h:29-38`；`client/render/CDefFile.cpp:43-97,99-233` | 文件头 4+8 字节后 u32 块数；每块 blockID、条目数、8 字节跳过、13 字节/帧名、u32 偏移表；帧描述 8×u32（size/format/fullW/fullH/width/height/leftMargin/topMargin）；像素格式 0 原始、1 按行 u32 偏移 + (类型, 长度) RLE（0xFF=原始）、2 u16 偏移 + 5 位 code/5 位 len RLE、3 按 32 像素分块 u16 偏移表 + 同格式 2 的 RLE（`case 0:` `:129`、`case 1:` `:140`、`case 2:` `:173`、`case 3:` `:202`）；旧格式特例 `:109-120` |
| H3 PCX（原版图像） | `clientsdl2/render/CBitmapHandler.cpp:28-34,42-105` | 非标准 PCX：头 12 字节 = 文件大小 u32 + 宽 u32 + 高 u32；`size == w*h` → 8bpp 索引色（像素区从 `0xC` 起逐行，末尾 256×3 调色板，`:60-82`）；`size == w*h*3` → 24bpp（`:83-102`）。头部判据 `isPCX` `:28-34` |
| 其它图像（BMP/PNG/JPG/TGA 等） | `clientsdl2/render/CBitmapHandler.cpp:130-133` | 全部交给 SDL_image `IMG_Load_RW`；调色板 0 号色为洋红 (255,0,255) 时的阴影/透明约定在 `:163-180` |
| 位图字体 .FNT | `clientsdl2/render/CBitmapFont.cpp:101-136` | 高 = 文件第 5 字节；32 字节头后 256×12 字节字符度量（left/width/right）、再 256×4 偏移表、再像素数据 |
| 矢量字体 .TTF | `clientsdl2/render/CTrueTypeFont.cpp:40-45,146` | 经 SDL_ttf 渲染；**非原版资源必需**（可用 .FNT 位图字体） |
| 视频 .SMK/.BIK/.OGV… | `clientsdl2/media/CVideoHandler.cpp:32-37,119-168` | ffmpeg 解码；**非精灵绘制必需** |
| 音频 .WAV（SND 归档）/ .MP3/.OGG | `clientsdl2/media/CSoundHandler.cpp:90`、`CMusicHandler.cpp:261` | SDL_mixer；**非精灵绘制必需** |
| zip（.vmap/存档/mod） | `lib/filesystem/MinizipExtensions.h:12-20`、`lib/filesystem/CZipLoader.cpp:123` | minizip；**非原版资源只读解码必需** |
| HD edition（.pak/.dds） | `client/render/hdEdition/DdsFormat.cpp:19,127`、`HdImageLoader.cpp:17-19` | libsquish + SDL_image；**可选扩展** |
| 资源扩展名总表 | `lib/filesystem/ResourcePath.cpp:103-139` | `.DEF .MSK .FNT .BMP .PCX .PNG .TGA .WAV .MP3 .OGG .SMK .LOD .PAC .VID .SND .PAL .ZIP .TTF …` |

## 3. 实测数据：本机原版资源的构成（只读统计）

来自 `Data/*.lod` 头 0x5c 条目表直接解析（不依赖 VCMI 运行）：

| 文件 | 大小 | 条目数 | 其中压缩 | 扩展名分布 |
|---|---|---|---|---|
| `H3sprite.lod` | 64,973,159 B | 4013 | 2575 | `.DEF` 2565、`.MSK` 1448 |
| `H3bitmap.lod` | 105,724,954 B | 4908 | 4887 | `.PCX` 4809、`.TXT` 71、`.H3C` 14、`.FNT` 9、`.PAL` 3、`.XMI` 1、`.IFR` 1 |
| `H3ab_spr.lod` | 12,131,193 B | 569 | 344 | `.DEF` 347、`.MSK` 222 |
| `H3ab_bmp.lod` | 44,019,475 B | 2491 | 2469 | `.PCX` 2406、`.TXT` 71、`.H3C` 14 |

结论：**精灵/动画显示资源 = `.DEF` + `.MSK`（sprite LOD）+ `.PCX`/`.TXT`/`.FNT`/`.PAL`（bitmap LOD）**，全部在 LOD + deflate 容器里。`.SMK`/视频在 `VIDEO.VID`（629 MB），音乐在 `Mp3/`（57 个文件），与「拉 sprite/动画」无关。

### 3.1 最小解码器清单（按 T4「读取原版资源并绘制最小 sprite/动画」所需排序）

| # | 解码器 | 必需性 | 代码量级（估） | 依据 |
|---|---|---|---|---|
| 1 | LOD/PAC 归档索引 + 解压出条目 | **必需** | ~120 行：32 字节条目表 + stdlib inflate | `CArchiveLoader.cpp:54-101,177-182`；`CCompressedStream.cpp:133-137` |
| 2 | DEF 帧描述符 + 4 种像素格式（0/1/2/3） | **必需** | ~200 行 | `CDefFile.cpp:43-233` |
| 3 | H3 PCX（8bpp 索引 + 24bpp） | **必需**（背景/界面/标题等） | ~60 行 | `CBitmapHandler.cpp:42-105` |
| 4 | 调色板 / 体素透明约定 | 必需（跟随 #3） | ~30 行 | `CBitmapHandler.cpp:71-81,163-180` |
| 5 | .FNT 位图字体 | 可选（显示文字时） | ~60 行 | `CBitmapFont.cpp:101-136` |
| 6 | `.MSK` 遮罩 | 可选（DEF 的 mask 资源，1448+222 条） | 待 T4 取证确认与 DEF/位图同构 | `ResourcePath.cpp:104`；LOD 统计（无独立 loader 证据，列为待确认项） |
| 7 | `.PAL` 调色板文件 | 可选 | ~10 行 | `ResourcePath.cpp:134`（3 个，在 H3bitmap.lod） |
| 8 | PNG/BMP/TGA | 可选（非原版/mod 资源） | ~150 行（或 Go 标准库 `image/png`） | `ResourcePath.cpp:111-116` |
| 9 | 位图字体之外的 TTF | 可选（非原版必需） | 需外部库 | `CTrueTypeFont.cpp:40-45` |
| 10 | SMK/BIK 视频、MP3/OGG/WAV 音频、zip/vmap、HD DDS | **非 T4 范围** | — | `CVideoHandler.cpp:32-37`、`CMusicHandler.cpp:261`、`CZipLoader.cpp:123`、`DdsFormat.cpp:127` |

## 4. Go 与 C++ 两条路线对比

### 路线 A：Go clean-room（推荐）

- **解码层零第三方依赖**：LOD 条目表、deflate（`compress/flate`）、DEF 四种 RLE、H3 PCX、FNT 全部是确定字节布局，纯 Go 标准库就能实现；无需 cgo、无需 Boost/iconv/zlib/minizip/libcurl/TBB。
- **上屏层才是唯一外部依赖点**：Go 可以选择 (a) 纯软件渲染 → 直接输出 PNG/GIF 序列（headless，零依赖，T4 可验收）；(b) 纯 Go X11 协议客户端（无 cgo）软件贴图；(c) SDL 绑定（cgo，依赖 SDL2/3 动态库）。**T4 最小原型可以做到完全不上屏：把 DEF 帧合成为 PNG/动画帧，纯 Go 实现并做像素级对比验证。**
- **代价**：TTF 渲染需要 `golang.org/x/image/font/sfnt`（一个纯 Go 模块）或仅用 .FNT；视频（SMK/BIK）与音频（MP3/OGG）没有标准库解码器，需要外接库或直接切出范围。纯 Go 实现需要自己从**格式规范/黑盒行为**取证，不能照抄 VCMI 代码（clean-room 要求）。
- **依赖面**：T4 阶段 = **0 个第三方库**（仅 Go 标准库）。

### 路线 B：C++ clean-room（自写解码 + 直接链接原生媒体库）

- 与 VCMI 依赖面等价：SDL2/3 + SDL_image/mixer/ttf、Boost（filesystem/program_options）、ffmpeg×5 组件、minizip、zlib、libsquish、iconv、curl（launcher）、TBB、Qt（launcher/editor）。已装客户端的 `ldd` 是 176 条共享库。
- **依然不能"用" VCMI 的代码**：GPL-2.0，clean-room 要求重写；所以选 C++ 既付出 10+ 依赖的构建成本，也没有省掉重写的工程量。
- **代价**：CMake 工程规模大（根 `CMakeLists.txt` 1102 行 + 后端 143 行 + client 508 行）、跨平台打包复杂（见 `Brewfile`、`nix/`、`conanfile.py`）、SDL2→SDL3 迁移期（`clientsdl3/CMakeLists.txt:109-110` 注释表明 SDL3 后端尚未完成）。
- **依赖面**：最少也要 SDL2 全家桶 + ffmpeg 5 组件 + libsquish。

### 对比表

| 维度 | A · Go clean-room | B · C++ clean-room |
|---|---|---|
| T4 最小原型第三方依赖 | **0**（Go 标准库） | SDL2/3 四件套 + Boost + ffmpeg + minizip + zlib + libsquish（≥13 个） |
| 原版资源解码（LOD/DEF/PCX/FNT） | 标准库可完成 | 标准库只有 zlib，其余自写 |
| 上屏/输入/音频/视频 | T4 不需要；后续可选（headless PNG 或 X11/SDL 绑定） | 由 SDL/mixer/ttf/ffmpeg 提供，但依赖面大 |
| 构建/分发 | `go build` 单命令，跨平台交叉编译 | CMake + 12 个 find_package + 打包脚本 |
| 与 VCMI 的耦合 | 零（只参考格式证据） | 零（但不能复用其代码） |
| 上游 SDL 迁移风险 | 无（不依赖 SDL） | 有（SDL2 已标记废弃、SDL3 未完工） |
| 视频/音频支持 | 需外部库或不做 | ffmpeg/SDL_mixer 开箱即用 |

## 5. 建议（结论）

1. **选路线 A（Go clean-room）**：T4「显示模块最小原型」只做**原版资源只读解码 + 帧合成**，输出 PNG/GIF 或原始 RGBA 帧；不引入任何第三方库（零依赖），不依赖 SDL、Boost、ffmpeg。
2. **T4 范围收敛**：解码器按 §3.1 顺序实施 **#1 LOD/PAC → #2 DEF(格式 0/1/2/3) → #3 H3 PCX → #4 透明约定**；.FNT/.MSK/.PAL 视 T4 样本需要再加。
3. **明确不做**：视频（SMK/BIK）、音频（MP3/OGG/WAV）、HD edition（DDS/Pak/libsquish）、TTF 渲染、网络下载、zip/mod。这些是「完整客户端」的需求，不是「显示模块独立化」的最小面；若日后需要，再单独立项评估 Go 侧纯 Go/有限 cgo 的代价。
4. **显示后端（上屏）推迟**：先交付 headless 可验证产物（PNG 帧 + 确定性哈希），把「窗口/输入/音频」作为后续可插拔层（按需选纯 Go X11 或 SDL 绑定），不进入 T4 依赖面。
5. **clean-room 纪律**：本报告只引用 VCMI 的 `文件:行号` 作为格式证据；实现侧只用「读二进制 + 与已知样本对照」的方式验证，不复制 GPL 源码。

## 6. 未决项（T4 需实测）

- `.MSK` 的确切像素布局（VCMI 里只见 `ResourcePath.cpp:104` 映射为 MASK，无独立 loader 证据）——T4 用真实条目字节取证。
- `.PAL` 调色板的加载路径（`H3bitmap.lod` 有 3 个）——T4 核对 768 字节调色板格式。
- `.DEF` 格式 3 的行偏移计算与格式 2 的差异（`CDefFile.cpp:175,206`）需用小样本逐字节验证。
- 动画分组/帧名（`CDefFile.cpp:68-80` 的 13 字节名字/组表）与 `.TXT` 动画描述的关系。
