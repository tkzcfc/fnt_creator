# FNT Creator

**简体中文** | [English](readme.en.md)

一个可实时预览的位图字体编辑器，将字体和文字效果导出为 **BMFont 文本格式的 `.fnt` 与 `.png` 图集**。支持 Windows、macOS 和 Linux，也可通过命令行批量生成。

![新版 FNT Creator：内置赛博霓虹效果、字形图集与排版双预览](imgs/editor-neon.png)

*新版编辑器实机截图，使用内置「赛博霓虹」风格。截图效果在编辑器中一键应用，基础示例保持白字、透明底。*

## 能做什么

- **边调边看**：图集与排版双预览，支持缩放、平移、可拖动分隔条和单独查看。
- **快速制作字效**：26 个内置预设；快捷组合渐变、描边、投影、外发光和立体厚度；逐项配置可继续精调多层效果。
- **管理所需文字**：直接输入，或从 UTF-8 文件读取；按首次出现的顺序去重，支持中文与其他 Unicode 字符。
- **字体回退**：同页可配置多个字体，按顺序匹配；支持拖入 TTF、OTF 和 TTC 文件。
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

「文件 → 保存」保存可再次编辑的 JSON 项目，快捷键为 `Ctrl / Cmd + S`；「另存为」为 `Ctrl / Cmd + Shift + S`。保存项目会规范化 JSON，未知字段不会保留。

### 唯一的基础示例

[example/config.json](example/config.json) 只演示 **40px 白字、透明底、一个字体和一页文字**，配套字体为 `montserrat_bold.ttf`。从源码构建后，在仓库目录运行：

```bash
cd example
../build/Bin/Release/fnt_creator config.json --gui
```

Windows 对应命令为 `..\build\Bin\Release\fnt_creator.exe config.json --gui`。

效果不再各放一份项目示例，直接在编辑器中选择。内置预设的源文件位于 [resources/presets/](resources/presets/)，构建时自动复制到可执行文件旁的 `presets/`；分发程序时请一并保留该目录。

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
- 按 Unicode 码点去重，保留首次出现顺序；忽略 CR / LF 换行，保留空格。原文件不会被修改，文件内容也不会回填到项目 JSON。
- 点击「重新读取」更新预览；每次导出都会重新读取文件。文件缺失、无效 UTF-8、UTF-16 / UTF-32 或包含 NUL 会报错，读取失败时不会改用旧缓存，也不会覆盖上一组导出结果。
- 空文件不会恢复默认文字；所有页面均没有可生成字形时生成失败。

### 路径规则

| 路径 | 相对路径的基准 |
| --- | --- |
| `pages[].text_file` | 配置文件所在目录；未保存项目使用工作目录 |
| `pages[].fonts` 中的字体文件 | 程序的工作目录 |
| `output_file`（编辑器） | 配置文件所在目录 |
| `output_file`（命令行） | 程序的工作目录 |

不确定启动目录时可使用绝对路径。另存为到其他目录时，编辑器会调整相对的 `text_file`，继续指向原文字文件；字体路径仍遵循上表。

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

应用预设只替换 `text_style`，不会改文字、字体列表和输出设置；一键风格可选择保留当前字号。编辑器还会读取配置文件旁的 `presets/`，自定义预设也保存到该位置。快捷组合在点击应用前只修改草稿，复杂渐变和多层阴影可在「逐项配置」中处理。

语言和面板布局独立保存在系统用户配置目录，不会写入字体项目。中文和英文文案内置于编辑器；`resources/locales/zh.json` 或 `en.json` 可覆盖对应语言的部分内置文案，未覆盖项仍使用内置文案。添加其他语言的方法见 [`resources/locales/README.md`](resources/locales/README.md)：放入一个 UTF-8 JSON 文件即可，未翻译的条目会显示英文；构建会将语言文件复制到程序目录的 `locales/`。

## 配置速查

JSON 中未填写的字段使用默认值。建议从基础示例或编辑器保存的项目开始修改，长度单位均为像素。

| 字段 | 用途 |
| --- | --- |
| `output_file` | 必填，目标 `.fnt` 文件；同时生成同名 `.png` |
| `text_style` | 字号、填充、渐变、描边、阴影和混合模式；颜色格式为 `#RRGGBBAA` |
| `pages[].text` / `text_file` | 内嵌文字 / 外部文字来源 |
| `pages[].chars` | 额外 Unicode 码点，例如 `[8364]` 表示 `€` |
| `pages[].fonts` | 字体文件路径或字体名，按列表顺序匹配，再尝试系统回退 |
| `pages[].fixed_width_alignment` | 按本页最大宽度统一字形步进，适合数字 |
| `auto_spacing` / `auto_line_height` | 把特效外扩计入字形步进 / 行高；基础示例与新项目开启，旧配置缺省关闭 |
| `glyph_padding_xadvance` / `line_spacing` | 额外字距 / 行距，可为负 |
| `glyph_padding_yadvance` | 字形垂直偏移，向下为正 |
| `glyph_padding_up/down/left/right` | 字格额外留白，不改变文字在屏幕上的位置 |
| `spacing_glyph_x` / `spacing_glyph_y` | 图集字格之间的间隔，默认各 1px |
| `padding_up/down/left/right` | 图集外围留白 |
| `max_width` / `power_of_two` | 最大图集宽度 / 是否取 2 的幂尺寸 |
| `use_gpu` | 请求 GPU 渲染，不可用时自动使用 CPU |
| `is_draw_debug` | 将调试边框画入图集，正式导出前应关闭 |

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

输出位于 `build/Bin/Release/`，包含可执行文件及 `presets/`。macOS 可追加 `-DCMAKE_OSX_ARCHITECTURES=arm64` 或 `x86_64`，不支持 universal。离线构建可通过 `-DSKIA_DIR=/path/to/skia` 指向解压后的预编译包。

[GitHub Actions 构建流程](.github/workflows/build.yml) 支持 Linux、macOS 和 Windows 的 x64 / arm64，可按平台或自定义目标列表构建。Linux arm64 的 Skia 包使用 OpenGL ES，桌面 OpenGL 下会回退到 CPU。

## 验证与测试

```bash
cmake -S . -B build -DFNT_CREATOR_BUILD_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

回归测试覆盖 Unicode 输入、文字文件读取、稳定导出顺序、效果组合、预设结构和 Cocos Label 排版。有 Python 时会自动加入命令行文字来源测试及预设结构检查；测试环境仍需可执行文件的运行依赖与可用字体。

还可按需检查实际导出：

```bash
python3 tools/check_glyph_edges.py example/out.fnt
python3 tools/test_font_spacing.py build/Bin/Release/fnt_creator
python3 tools/test_effect_presets.py build/Bin/Release/fnt_creator
```

`check_glyph_edges.py` 要求图集背景透明；最后一条命令会用真实生成器批量验证所有内置预设。
