# FNT Creator

**简体中文** | [English](readme.en.md)

一个可实时预览的位图字体编辑器，将字体和文字效果导出为 **BMFont 文本格式的 `.fnt` 与 `.png` 图集**。支持 Windows、macOS 和 Linux，也可通过命令行批量生成。

![新版 FNT Creator：内置赛博霓虹效果、字形图集与排版双预览](imgs/editor-neon.png)

*新版编辑器实机截图，使用内置「赛博霓虹」风格。截图效果在编辑器中一键应用，基础示例保持白字、透明底。*

## 能做什么

- **边调边看**：图集与排版双预览，支持缩放、平移、可拖动分隔条和单独查看。
- **快速制作字效**：26 个内置预设，名称支持中英文切换；快捷组合渐变、描边、投影、外发光和立体厚度；专家模式可继续精调多层效果。
- **管理所需文字**：直接输入，或从 UTF-8 文件读取；按首次出现的顺序去重，支持中文与其他 Unicode 字符。
- **字体回退与字符映射**：按顺序使用字体文件、字体名或目录；可为单个字符指定替换文字和独立后备字体。
- **字体与导出检查工具**：查找字体、分析文本、检查项目缺字与已有导出，浏览 Unicode 字符并对比多个字体。
- **检查实际排版**：Cocos2d-x Label 坐标、内容尺寸、锚点、字距和显式换行预览。
- **随时导出**：编辑器与命令行共用 JSON 配置，支持透明背景、自动留距、CPU / GPU 渲染。

## 快速开始

### 打开编辑器

运行 `fnt_creator` 即可新建项目；也可打开已有配置：

```bash
fnt_creator config.json --gui
```

1. 在「文字与字体」填写需要导出的文字，添加字体文件或字体名。
2. 到「效果配置」选择一键风格，或使用快捷组合调整字效。
3. 在右侧检查图集和排版；有较强描边、发光或立体效果时，建议开启「字距行距」中的自动留距与自动行高。
4. 在「导出」设置输出路径，点击「导出 FNT + PNG」。

「文件 → 打开配置」或 `Ctrl / Cmd + O` 可浏览并打开 JSON 项目，也可将配置文件拖入编辑器。替换有未保存修改的项目时，可以先保存、放弃修改或取消打开。「文件 → 保存」保存可再次编辑的 JSON 项目，快捷键为 `Ctrl / Cmd + S`；「另存为」为 `Ctrl / Cmd + Shift + S`。保存项目会规范化 JSON，未知字段不会保留。

### 示例项目

[example/config.json](example/config.json) 只演示 **40px 白字、透明底、一个字体和一页文字**，配套字体为 `montserrat_bold.ttf`。从源码构建后，在仓库目录运行：

```bash
cd example
../build/Bin/Release/fnt_creator config.json --gui
```

Windows 对应命令为 `..\build\Bin\Release\fnt_creator.exe config.json --gui`。

共提供 10 份配置：1 份简洁的基础配置、8 份功能示例和 1 份综合参考：

| 配置 | 内容 |
| --- | --- |
| [config.json](example/config.json) | 基础白字、透明底、单字体单页 |
| [01-font-sources.json](example/01-font-sources.json) | 字体文件、递归目录与通配符 |
| [02-character-mappings.json](example/02-character-mappings.json) | 单字替换、多个替换字符、独立后备字体 |
| [03-text-file.json](example/03-text-file.json) | UTF-8 文字文件与额外 Unicode 码点 |
| [04-text-effects.json](example/04-text-effects.json) | 填充和描边渐变、多层阴影与发光、粗斜体 |
| [05-layout-debug.json](example/05-layout-debug.json) | 等宽数字、字距行距、留白与调试边框 |
| [06-unicode-fallback.json](example/06-unicode-fallback.json) | 系统字体回退、中文和 Emoji 覆盖检查 |
| [07-multiple-pages.json](example/07-multiple-pages.json) | 两个互不重叠的字符页 |
| [08-unicode-escapes.json](example/08-unicode-escapes.json) | 在 JSON 字符串中直接使用 `\uXXXX` 转义，包括 Emoji 代理对 |
| [99-all-features.json](example/99-all-features.json) | 所有配置字段显式填写的综合参考 |

逐例运行方式、输出文件及注意事项见 [示例使用指南](example/README.md)。中文和 Emoji 的实际字形取决于本机字体；多页示例用于演示配置，不适合当前 Cocos 兼容目标。

26 个内置字效及中英文名称编译在 [BuiltinPresets.cpp](apps/fnt_creator/BuiltinPresets.cpp) 中，无需单独分发内置预设文件。`resources/presets/` 只保留一份可编辑示例；构建时复制到可执行文件旁的 `resources/presets/`，玩家创建的预设会保存并从这里动态读取。

### 命令行生成

不加 `--gui` 即导出后退出：

```bash
fnt_creator config.json
```

成功返回 `0`，失败返回非零。以上述基础示例为例，会生成 `out.fnt` 和 `out.png`。无显示环境或 GPU 不可用时自动使用 CPU。

## 从文件读取文字

文字较多时，无需把整段内容放进配置。先准备自己的 UTF-8 文字文件，例如 `texts/characters.txt`。在当前页填写「文字文件」路径，或拖入 `.txt` / `.text` 文件，也可直接将配置中的 `text` 换成 `text_file`：

```json
{
    "schema_version": 1,
    "output_file": "out.fnt",
    "text_style": {
        "font_size": 40,
        "color": "#FFFFFFFF"
    },
    "pages": [
        {
            "text_file": "texts/characters.txt",
            "fonts": ["montserrat_bold.ttf"]
        }
    ]
}
```

- 文件必须为 **UTF-8**，可带 UTF-8 BOM。读取整个文件内容，不解析 JSON 或 CSV 字段。
- 非空的 `text_file` **替代**该页的 `text`；清空路径或点「使用内嵌文字」即可切回。`chars` 仍可补充 Unicode 码点。
- 按 Unicode 码点去重，保留首次出现顺序；忽略 CR / LF 换行，保留空格。文字区可打开「编辑文字来源」，修改后点「保存到源文件」明确写回；编辑器会保留原有 UTF-8 BOM。文件内容不会回填到项目 JSON。
- 点击「重新读取」更新预览；每次导出都会重新读取文件。文件缺失、无效 UTF-8、UTF-16 / UTF-32 或包含 NUL 会报错，读取失败时不会改用旧缓存，也不会覆盖上一组导出结果。保存时若检测到文件已被外部修改，需要先重新载入。
- 空文件不会恢复默认文字；所有页面均没有可生成字形时生成失败。

### 路径规则

| 路径 | 相对路径的基准 |
| --- | --- |
| `pages[].text_file` | 配置文件所在目录；未保存项目使用工作目录 |
| `pages[].fonts` 和映射 `fonts` 中的文件、目录、通配符 | 优先配置文件所在目录；不存在时兼容旧项目，尝试工作目录 |
| `output_file`（编辑器） | 配置文件所在目录 |
| `output_file`（命令行） | 程序的工作目录 |

不确定启动目录时可使用绝对路径。另存为到其他目录时，编辑器会调整相对的文字文件及字体来源路径，继续指向原文件；系统字体名称不作路径处理。

## 字符映射和字体目录

在「文字与字体 → 单字渲染映射」中，映射以固定高度的可滚动表格显示，可按源字符、替换文本、字体或 Unicode 编码搜索。点击一行可在弹窗中编辑文字与后备字体，添加或删除后仍须点击「应用映射」才会生效。也可在 JSON 中添加 `character_mappings`：

```json
{
    "text": "ABCD",
    "fonts": ["fonts/", "Arial"],
    "character_mappings": [
        {"character": "A", "text": "😊", "fonts": ["Noto Color Emoji", "emoji/"]},
        {"character": "B", "text": "Hello", "fonts": ["heading.ttf"]},
        {"character": "C", "fonts": ["special/*.otf"]}
    ]
}
```

- `character` 必须是一个 Unicode 码点，包括补充平面中的 Emoji；同页不可重复。源字符仍须出现在该页的 `text`、`text_file` 或 `chars` 中。
- 非空 `text` 指定实际绘制的文字；省略或留空时仍绘制源字符，可只覆盖字体。替换内容可含多个码点，但不支持换行，也不递归应用其他映射。
- 对替换内容的每个字符依次尝试 **映射的 `fonts` → 本页 `fonts` → 系统字体**，因此一条映射可使用多个字体。映射缺字时会报错，避免悄悄导出不完整的替换文字。
- 导出仍使用源字符的 BMFont `id`；例如 `B → Hello` 导出一个 `id=66` 的图集格子，其步进和效果边界覆盖整个 `Hello`。游戏中输入 `B` 就会显示这个格子。
- 「字符映射效果范围」可选逐个替换字符或整段文本。整段模式先合并所有替换字形轮廓，再统一绘制描边、渐变和阴影；没有可用矢量轮廓的字形（如彩色位图字形）会按单个替换字符绘制，源字符仍对应一个格子。`mapping_text_spacing` 可调整映射替换文本中相邻字符的间距，单位为像素，支持负值。
- `fonts/`（也可省略末尾 `/`）递归读取目录里的 `.ttf`、`.otf`、`.ttc`、`.otc`；按路径排序，在该列表项所在位置展开。`fonts/*.ttf`、`fonts/Name?.otf` 只匹配当前目录，支持 `*` 和 `?`，不支持 `**`。列表项顺序仍决定优先级。
- 文字按 Unicode 码点绘制；多码点 Emoji 序列及需要复杂文字塑形的语言不作组合塑形。

## 字体与检查工具

顶部「工具」菜单提供六个窗口：

| 入口 | 用法 |
| --- | --- |
| **查找字符字体** | 字符与 Unicode 输入双向联动，接受 `U+1F60A`、`0x1F60A` 或裸十六进制 `1F60A`。选择配置页，先查看支持该字符的配置字体，再查看系统字体；逐字体预览并复制名称。 |
| **文本字体分析** | 输入多行文本，按所选页的映射和字体顺序渲染，查看每个实际渲染字符的字体、来源、映射和缺字状态。 |
| **项目缺字检查** | 点击「扫描当前项目」，检查所有页面、文字文件及映射替换。查看字体使用、系统回退、缺字、重复源字符和字体来源错误，可筛选并复制报告。 |
| **导出检查** | 指定已有的 BMFont 文本格式 `.fnt`，点击「检查文件」，读取它及引用的 PNG。检查页与字符计数、重复 ID、页面引用、图集尺寸、字格越界及可疑度量；可选检查像素和边缘留白。此操作不会触发导出。 |
| **Unicode 字符浏览器** | 选择常用区段、自定义范围或跳转到码点，每页最多 96 个码点。使用所选配置页的字体预览原字符，不应用映射；可关闭系统回退检查配置字体覆盖，悬停查看实际字体。 |
| **多字体对比** | 从配置字体（含映射专用字体）和系统字体中选择最多 8 个字体面，用同一份最多 512 个 Unicode 标量的文本渲染对比。每张样本固定使用该字体面，不应用映射或回退；缺字显示红框并列出编码。 |

查找、文本分析和多字体对比可单独调整字号、粗体、斜体、下划线及删除线。对比中的粗斜体在需要时合成，不会切换已选字体面；这些工具样式不写入项目的 `text_style`。

浏览器选中字符后，可分别复制原字符、`U+XXXX` 编码或 JSON 转义片段；例如 `😊` 的 JSON 转义是 `\uD83D\uDE0A`，不含外围引号。代理项不能作为独立字符浏览。点击「添加到所选配置页」会把码点追加到该页 `chars`（不重复已有的 `chars` 项），即使该页使用 `text_file` 也有效。文字区的「额外 Unicode 码点」列表还可粘贴字符或 `U+XXXX` 编码，并查看、删除、排序已有项目。NUL、CR、LF 不能添加。「添加 / 编辑字符映射」打开映射草稿，仍须点击「应用映射」；若源字符尚未出现在文字来源中，还需另行添加。保存项目后这些配置修改才会写入 JSON。

检查报告基于后台任务取得的配置副本和文件读取结果，不自动随配置、字体、文字文件或导出文件更新，修改后请重新扫描或检查。项目检查的页索引从 `0` 开始；导出检查使用 FNT 的 page ID。工具不会修复文件或保证消费端完全兼容；多页导出会提示 Cocos 的单纹理限制。

导出像素检查对每张 PNG 和该页累计扫描的字格分别限制为 `16 × 1024 × 1024` 像素；超限会跳过相应像素检查并给出提示，不能视为已完成全部像素验证。字格边缘有非透明像素只是一项警告，背景、调试框或紧留白也可能造成触边，不能据此断言发生裁切。通用预览仍按 Unicode 标量绘制，不组合复杂文字或多码点 Emoji。

## 常用操作

| 需求 | 操作 |
| --- | --- |
| 切换界面语言 | 「设置 → 语言 / Language」；可从 `resources/locales/` 添加语言 JSON |
| 使用内置字效 | 「效果配置 → 一键风格」，搜索并点击风格名称 |
| 组合常用效果 | 「效果配置 → 快捷组合」，调整草稿后点「应用快捷组合」 |
| 保存自己的风格 | 「效果预设 → 把当前效果保存为预设」 |
| 调整工作区 | 「视图」切换双预览 / 仅图集 / 仅排版，拖动分隔条改变比例 |
| 查看图集细节 | 滚轮缩放、拖动平移、双击适应，或点「1:1」 |
| 检查排版锚点 | 「锚点」设置坐标 / 九宫格，也可拖动黄色十字或 Alt + 拖动文字 |
| 调整渲染设备 | 「设置 → 渲染设备」，GPU 不可用或图集过大时回退到 CPU |

应用预设会替换 `text_style`，并应用可选 `spacing` 对象中的字距、行距、整体下移和字符映射间距设置；旧预设没有 `spacing` 时保留当前间距。保存预设会同时保存当前效果与间距，恢复试用前的效果也会恢复被预设替换的间距。预设不会改文字、字体列表和输出设置；一键风格可选择保留当前字号。编辑器会动态读取可执行文件旁 `resources/presets/` 的用户预设，也兼容配置文件旁的 `presets/`。预设 JSON 可选填写 `name_zh` 和 `name_en` 来切换显示名称；编辑器保存的预设默认将输入名称同时用于中英文。快捷组合在点击应用前只修改草稿，复杂渐变和多层阴影可在「专家模式」中处理。

语言和面板布局独立保存在系统用户配置目录，不会写入字体项目。中文和英文文案内置于编辑器；`resources/locales/zh.json` 或 `en.json` 可覆盖对应语言的部分内置文案，未覆盖项仍使用内置文案。添加其他语言的方法见 [`resources/locales/README.md`](resources/locales/README.md)：放入一个 UTF-8 JSON 文件即可，未翻译的条目会显示英文；构建会将语言文件复制到程序目录的 `locales/`。

## 配置速查

JSON 中未填写的字段使用默认值。建议从基础示例或编辑器保存的项目开始修改，长度单位均为像素。

| 字段 | 用途 |
| --- | --- |
| `schema_version` | 项目 JSON 结构版本；当前值为 `1`，不支持其他显式版本 |
| `output_file` | 必填，目标 `.fnt` 文件；同时生成同名 `.png` |
| `text_style` | 字号、填充、渐变、描边、阴影和混合模式；颜色格式为 `#RRGGBBAA` |
| `pages[].text` / `text_file` | 内嵌文字 / 外部文字来源 |
| `pages[].chars` | 额外 Unicode 码点，例如 `[8364]` 表示 `€` |
| `pages[].fonts` | 字体文件路径或字体名，按列表顺序匹配，再尝试系统回退 |
| `pages[].character_mappings` | 单字符的替换文字及优先字体列表；字段为 `character`、`text`、`fonts` |
| `pages[].fixed_width_alignment` | 按本页最大宽度统一字形步进，适合数字 |
| `auto_spacing` / `auto_line_height` | 把特效外扩计入字形步进 / 行高；基础示例与新项目开启，旧配置缺省关闭 |
| `mapping_effect_scope` / `mapping_text_spacing` | 映射效果按逐字符或整段轮廓处理；替换文本字符间距（像素，默认 0） |
| `glyph_padding_xadvance` / `line_spacing` | 额外字距 / 行距，可为负 |
| `glyph_padding_yadvance` | 字形垂直偏移，向下为正 |
| `glyph_padding_up/down/left/right` | 字格额外留白，不改变文字在屏幕上的位置 |
| `spacing_glyph_x` / `spacing_glyph_y` | 图集字格之间的间隔，默认各 1px |
| `padding_up/down/left/right` | 图集外围留白 |
| `max_width` / `power_of_two` | 最大图集宽度 / 是否取 2 的幂尺寸 |
| `use_gpu` | 请求 GPU 渲染，不可用时自动使用 CPU；保存项目时会保留此设置 |
| `is_draw_debug` 及 `is_debug_draw_*` | 选择是否把字格、字形、描边范围等调试边框画入图集，正式导出前应关闭 |

文字效果的绘制顺序为：描边阴影 → 描边 → 文字阴影 → 文字。`effect` / `outline_effect` 支持 `linear_gradient`，`shadows` / `outline_shadows` 支持多层叠加；可直接查看内置预设了解完整的 `text_style` 格式。

### 字符顺序与覆盖范围

同一台机器上，相同配置和相同文字输入保持相同的字符顺序：按 `pages` 顺序，每页先处理 `chars`，再按当前文字来源中字符首次出现的顺序处理。跨页重复字符只保留第一次成功匹配的字形，空页跳过；图集排布和 FNT 的 `char` 记录遵循同一顺序。

这不要求跨机器结果一致，也不保证 PNG 逐像素相同。找不到可用字体的字符会提示并跳过，导出成功不代表覆盖全部所需字符，请检查图集。Emoji 需要相应字体；目前按单个码点生成，不对 ZWJ、肤色、国旗等多码点组合进行合字。

### Cocos2d-x 使用提示

- 面向 Cocos 导出时使用 **一个 page**；多语言字体放在该页的 `fonts` 列表。当前兼容目标不支持多 page FNT。
- 排版预览模拟 Cocos2d-x **3.17.2 / 4.0** 的 BMFont Label：X 向右、Y 向上，支持显式换行、对齐和锚点；不模拟自动折行、固定尺寸裁剪、富文本或运行时特效。
- 默认中心锚点为 `(0.5, 0.5)`。内容尺寸按字形步进和行高计算，描边或阴影可以超出内容框。
- 建议使用 FNT 的 `xadvance`，运行时额外字距设为 `0`；额外行距使用 `line_spacing`，或由引擎覆盖 `lineHeight`。
- 预览锚点、缩放、对齐和预览字距只影响查看，不写入 FNT。画布背景也仅影响预览；字形底色会导出。

## 从源码构建

需要支持 C++20 的编译器和 **CMake 3.24+**。Skia m116 预编译包会在配置时自动下载。

Linux（Ubuntu / Debian）先安装依赖：

```bash
sudo apt install build-essential cmake libgl-dev libfontconfig-dev \
    libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev
```

macOS 需要 Xcode Command Line Tools；Windows 可使用带 C++ 工具的 Visual Studio。

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

输出位于 `build/Bin/Release/`，包含可执行文件及示例目录 `resources/presets/`。macOS 可追加 `-DCMAKE_OSX_ARCHITECTURES=arm64` 或 `x86_64`，不支持 universal。离线构建可通过 `-DSKIA_DIR=/path/to/skia` 指向解压后的预编译包。

[GitHub Actions 构建流程](.github/workflows/build.yml) 支持 Linux、macOS 和 Windows 的 x64 / arm64，可按平台或自定义目标列表构建。Linux arm64 的 Skia 包使用 OpenGL ES，桌面 OpenGL 下会回退到 CPU。

## 版本与发布

编辑器「帮助 → 版本」或 `fnt_creator --version` 显示软件版本。源码版本记录在根目录 `VERSION`，初始值为 `0.0.0`；本地构建默认读取此文件，也可通过 `-DFNT_CREATOR_VERSION=1.2.3` 覆盖。

将工作流合入仓库默认分支后，在 **Actions → release → Run workflow** 选择源码分支、版本递增方式和平台：默认只勾选 Windows x64，六个平台可任意组合，至少选择一个。`patch` 首次生成 `0.0.1`，也支持 `minor`、`major`；基于 `VERSION` 与所有正式 `vX.Y.Z` tag 中的最高版本递增。

所有所选平台构建、打包成功后，工作流自动提交 `VERSION`，原子推送该提交与版本 tag，再创建对应的 GitHub Release。例如 `v0.0.1` 的附件仅属于该版本，不会覆盖其他版本。每个平台一个 `fnt_creator-v0.0.1-windows-x64.zip` 形式的完整 ZIP，另附 `SHA256SUMS`。ZIP 包含程序、语言文件、预设示例、示例工程与字体、使用说明、第三方许可和构建信息。普通 build 工作流也提供完整 ZIP artifact。

发布过程串行执行，不覆盖已有 tag；若构建期间源码分支变化，发布停止，需要从最新提交重新运行。`BUILD-INFO.json` 的 `source_commit` 记录实际构建的源码提交；tag 指向在其基础上仅更新 `VERSION` 的提交。可运行目标会从 ZIP 解压后校验版本并实际导出示例；macOS x64 和 Windows ARM64 为交叉编译，跳过运行检查。macOS 当前分发普通可执行文件，不含 `.app`、签名或公证。

发布任务需要仓库允许 `GITHUB_TOKEN` 写入 contents，目标分支规则也须允许工作流提交 `VERSION`。若推送成功后 Release 上传失败，可在同一次运行中重试失败的 publish job，继续上传草稿；已公开版本不会被覆盖。Linux 仍需系统 OpenGL、Fontconfig、X11 等运行依赖，详见包内 `START-HERE.txt`。

## 验证与测试

```bash
cmake -S . -B build -DFNT_CREATOR_BUILD_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

回归测试覆盖 Unicode 输入与 JSON 转义、文字文件读取、字体回退与映射、项目和导出检查、稳定导出顺序、效果组合及 Cocos Label 排版。有 Python 时会加入命令行文字来源、随附示例导出及预设检查；测试环境仍需可执行文件的运行依赖与可用字体。

还可按需检查实际导出：

```bash
python3 tools/check_glyph_edges.py example/out.fnt
python3 tools/test_font_spacing.py build/Bin/Release/fnt_creator
python3 tools/test_effect_presets.py build/Bin/Release/fnt_creator
```

`check_glyph_edges.py` 要求图集背景透明；最后一条命令会用真实生成器批量验证所有内置预设。
