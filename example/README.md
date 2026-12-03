# 示例使用指南

[返回项目说明](../readme.md) · [English overview](../readme.en.md#example-projects)

`config.json` 保留最简单的入门配置，另有 9 份功能示例与综合参考，共 10 份配置。编号示例分别展示字体来源、字符映射、文字文件、字效、布局、Unicode 回退和 JSON Unicode 转义；`99-all-features.json` 是所有配置字段显式填写的综合参考。各示例使用随附的 `montserrat_bold.ttf`；只有 `06-unicode-fallback.json` 中的中文、日文、韩文和真实 Emoji 字形需要本机有相应字体。

## 运行方式和路径

从仓库根目录进入本目录，再打开一个配置：

```bash
cd example
../build/Bin/Release/fnt_creator config.json --gui
```

换成其他文件名即可打开对应示例。不加 `--gui` 则直接导出后退出，例如：

```bash
../build/Bin/Release/fnt_creator 02-character-mappings.json
../build/Bin/Release/fnt_creator 08-unicode-escapes.json
../build/Bin/Release/fnt_creator 99-all-features.json
```

Windows 在 `example` 目录中使用：

```powershell
..\build\Bin\Release\fnt_creator.exe 02-character-mappings.json --gui
..\build\Bin\Release\fnt_creator.exe 02-character-mappings.json
```

若可执行文件位于其他位置，替换命令中的路径即可。

- **字体与文字文件**：`text_file` 相对于配置文件目录；字体文件、目录和通配符也优先相对于配置文件目录，旧项目还兼容工作目录回退。
- **导出位置**：编辑器中的相对 `output_file` 基于配置文件目录；命令行中的相对 `output_file` 基于启动时的工作目录。上面的命令均先进入 `example`，因此输出位于本目录。若在仓库根目录执行 `build/Bin/Release/fnt_creator example/02-character-mappings.json`，输出则在仓库根目录。
- **输出文件**：生成器会覆盖同名输出，配置 JSON、字体和文字来源文件不会因此被改写。编辑器中修改后需要保存 JSON 才会更新配置文件。
- **渲染设备**：请求 GPU 不代表必须有 GPU；没有可用图形上下文或兼容 GPU 时会使用 CPU。

## 示例索引与输出

以下文件名以在 `example` 目录运行命令，或从编辑器导出原始配置为准：

| 配置 | 重点 | 输出 |
| --- | --- | --- |
| [config.json](config.json) | 基础白字、透明底、单字体单页 | `out.fnt`、`out.png` |
| [01-font-sources.json](01-font-sources.json) | 文件、目录、通配符 | `01-font-sources.fnt`、`01-font-sources.png` |
| [02-character-mappings.json](02-character-mappings.json) | 替换文字与独立字体 | `02-character-mappings.fnt`、`02-character-mappings.png` |
| [03-text-file.json](03-text-file.json) | UTF-8 文件与额外码点 | `03-text-file.fnt`、`03-text-file.png` |
| [04-text-effects.json](04-text-effects.json) | 渐变、描边、阴影和发光 | `04-text-effects.fnt`、`04-text-effects.png` |
| [05-layout-debug.json](05-layout-debug.json) | 等宽、间距、留白和调试框 | `05-layout-debug.fnt`、`05-layout-debug.png` |
| [06-unicode-fallback.json](06-unicode-fallback.json) | 系统字体覆盖与回退 | `06-unicode-fallback.fnt`、`06-unicode-fallback.png` |
| [07-multiple-pages.json](07-multiple-pages.json) | 多页与字符分组 | `07-multiple-pages.fnt`、`07-multiple-pages0.png`、`07-multiple-pages1.png` |
| [08-unicode-escapes.json](08-unicode-escapes.json) | JSON Unicode 转义与 Emoji 代理对 | `08-unicode-escapes.fnt`、`08-unicode-escapes.png` |
| [99-all-features.json](99-all-features.json) | 完整配置字段参考 | `99-all-features.fnt`、`99-all-features0.png`、`99-all-features1.png` |

多页图片名直接在配置的输出基名后追加从 `0` 开始的页号，不带下划线。`07` 和 `99` 演示多页结构，**不适合当前 Cocos 单页兼容目标**。

## 逐例说明

### 基础配置：config.json

40px 白字、透明底，一页英文字母、数字和常用标点，唯一字体来源为 `montserrat_bold.ttf`。开启 `auto_spacing` 与 `auto_line_height`，其余高级选项使用默认值。适合复制后从最少字段开始修改。

### 01：字体文件、目录和通配符

`pages[0].fonts` 依次配置：

```json
["./*.ttf", "./", "montserrat_bold.ttf"]
```

- `./*.ttf`：匹配配置目录当前这一层的 `.ttf` 文件。
- `./`：递归读取配置目录及子目录中的 `.ttf`、`.otf`、`.ttc`、`.otc` 文件。
- `montserrat_bold.ttf`：显式列出单个字体文件。

目录和通配符在所在列表位置按路径排序展开；文件通配符支持 `*` 和 `?`，不支持 `**`。每个字符依次尝试展开后的字体，最后才使用系统字体。

仓库只随附一个字体，因此这里的三项通常指向同一个字体面并被去重；它展示的是三种来源语法，不是三种不同字体样式。可将自己的其他字体放入本目录或子目录，观察通配符与递归目录的区别。要明确控制字体优先级，应把具体文件或字体名按顺序列出。

### 02：单个字符映射为其他文字

源文字包含 `ABC😊0123456789+-`，映射预期如下：

| 源字符 | 实际绘制 | 专用字体来源 |
| --- | --- | --- |
| `A` | `Hello` | `./*.ttf` |
| `B` | `OK` | 未单独指定，使用本页字体与系统回退 |
| `C` | `C` | `./`；省略替换文本表示只覆盖字体 |
| `😊` | `:)` | `montserrat_bold.ttf` |

对替换文本的每个字符，按 **映射字体 → 本页字体 → 系统字体** 查找。替换不递归：即使某个替换字符本身也有映射，仍直接绘制该字符。

导出的 BMFont ID 保持源字符不变。例如 `A` 仍是 `id=65`，整个 `Hello` 占一个字格；消费端输入 `A` 会显示 `Hello`。输入 `😊` 会显示 `:)`，因此本例不需要 Emoji 字体。源字符必须出现在 `text`、`text_file` 或 `chars` 中，单独声明一条映射不会自动添加该字符。

在编辑器「文字与字体 → 单字渲染映射」中修改时，点击「应用映射」后才会更新配置和图集。

### 03：从 UTF-8 文件读取文字

文字来自 [texts/characters.txt](texts/characters.txt)，`text` 显式留空；额外的 `chars: [64, 35, 43]` 补充 `@`、`#`、`+`。

生成时先按 `chars` 顺序处理这三个码点，再按文件内容首次出现的顺序补充其他字符。重复字符只保留一次；文件中的 CR / LF 不生成字格，空格会保留。

可修改文字文件后在编辑器点击「重新读取」；每次导出也会重新读取。文件需要有效 UTF-8，可带 UTF-8 BOM。文件缺失、编码不正确或包含 NUL 时会报错，不会用旧的文件内容代替。非空 `text_file` 会替代同页的 `text`，而不是与它拼接。

### 04：填充渐变、描边渐变和多层效果

48px 粗斜体金色字效，包含：

- `effect.linear_gradient`：四段文字填充渐变，`pos` 明确指定颜色位置。
- `outline_effect.linear_gradient`：独立的描边渐变。
- `shadows`：文字投影与居中的柔和发光。
- `outline_shadows`：两层无模糊偏移与一层发光，形成厚度与外缘亮光。
- `auto_spacing`、`auto_line_height`：把描边和阴影外扩纳入步进与行高。

颜色均为 `#RRGGBBAA`；`background_color: "#00000000"` 保持透明底。绘制顺序为描边阴影 → 描边 → 文字阴影 → 文字。需要其他视觉风格时，可在编辑器中选择内置预设，或参考 [resources/presets/](../resources/presets/)；此例不同时叠加全部预设。

### 05：布局参数与导出调试框

本例使用 CPU，关闭自动留距与自动行高，便于观察手动参数的影响：

- `fixed_width_alignment: true`：数字与 `:.-+` 按本页最宽字形统一字格和步进。
- `line_spacing: 8`：额外行距；`glyph_padding_xadvance: 2` 增加步进，`glyph_padding_yadvance: 2` 下移字形。
- `glyph_padding_*: 4`：字格四边额外留白。
- `spacing_glyph_x/y: 4/6`：图集中相邻字格的横纵间隔。
- `padding_up/down: 8`、`padding_left/right: 12`：整张图集外围留白。
- `power_of_two: false`：不把宽高扩成 2 的幂；最大宽度为 512px。

`is_draw_debug: true` 打开调试绘制，绿色、青色、红色和蓝紫色用于区分整格、描边、原始字形与实际内容范围。这些框会写入导出的 PNG。正式使用时关闭 `is_draw_debug`；本例还配置了不透明的字形底色 `#182238FF`，如需透明字格也应修改 `text_style.background_color`。

### 06：真实 Unicode 字形与系统字体回退

文字包含拉丁文字、中文、日文、韩文、`😊`、`★` 和 `€`，没有把它们替换成 ASCII。字体列表先使用随附文件，再尝试 `Noto Sans CJK SC` 与 `Noto Color Emoji` 两个已安装字体名，最后仍有系统回退。

这两个系统字体名不是随仓库分发的文件，也不是必须存在的依赖。若本机未安装，会有加载提示并继续寻找其他字体；最终完全找不到字形的普通字符会提示并跳过。因此导出成功不代表覆盖完整，输出外观与字形覆盖也可能因机器而不同。

可使用「工具 → 查找字符字体」检查某个码点的字体覆盖，或在「工具 → 文本字体分析」中粘贴本例文字，检查每个字符实际选中的字体。Unicode 输入支持 `U+1F60A`、`0x1F60A`、`1F60A`，裸值按十六进制解析。当前渲染以单个码点为单位，不组合 ZWJ、肤色、国旗等序列，也不进行复杂文字塑形。

### 07：两个互不重复的字符页

第一页只包含大写英文字母；第二页包含小写英文字母和数字。两个字符集不重叠，因此两页都会生成，FNT 中的 `page=0/1` 对应两个 PNG。

若自行向多个页面加入同一字符，仅保留第一次成功匹配的字形，后面的重复字符不会产生第二个 ID；没有字形的页面会跳过。面向当前 Cocos 兼容目标时，应改用一个页面，把字体回退放进该页的 `fonts` 列表。

### 08：在 JSON 中直接写 Unicode 转义

[08-unicode-escapes.json](08-unicode-escapes.json) 的原始文件保留反斜杠转义写法；其 `text` 字段为：

```json
"\u0041\u0042\u0043\u4E2D\uD83D\uDE0A"
```

JSON 读取后得到 `ABC中😊`。源字符和替换文本也可以写成转义：本例将 `A → Hello`、`中 → CN`、`😊 → :)`，并用 `chars: [9733]` 额外加入 `★`、映射为 `*`。`chars` 先于 `text` 处理，因此首先生成的是 `★` 的图格。

填写时注意：

- 每个 `\uXXXX` 的 `XXXX` 必须恰好是四位十六进制数字。基本多文种平面中的 `中` 可写成 `"\u4E2D"`。
- 补充平面的 `😊`（U+1F60A）需要一对 UTF-16 代理项，写成 `"\uD83D\uDE0A"`。不能直接使用五位转义 `"\u1F60A"` 表示这个 Emoji；这不会得到 `😊`。
- 在实际 JSON 字符串中使用单个反斜杠：`"\u4E2D"` 会读成 `中`。写成 `"\\u4E2D"` 则转义了反斜杠，读到的是字面文本 `\u4E2D`，不会再次解码为汉字。
- `chars` 使用整数码点，可写 `[20013, 128522]` 添加 `中` 与 `😊`。JSON 数字不支持 `0x` 十六进制整数，因此不能填写 `[0x4E2D, 0x1F60A]`。这与工具窗口接受十六进制编码的输入格式不同。
- 编辑器保存项目时可能把转义规范化为真实的 UTF-8 字符，例如 `"\u4E2D"` 保存为 `"中"`。两者含义相同，不表示内容损坏。

本例将 Unicode 源字符映射到随附字体支持的 ASCII 文本，便于不安装额外字体直接运行。要渲染真实汉字或 Emoji 字形，使用 `06-unicode-fallback.json`。

### 99：所有配置字段的综合参考

本例显式填写 `GenerateConfig`、`text_style` 及其渐变、阴影、页面和映射的配置字段，方便查阅结构和复制片段。它组合了渐变、描边、多层阴影、粗斜体、自动留距、额外间距、各种留白和两页文字来源；不是让所有互斥取值或所有视觉预设同时生效。

第一页：

- `chars: [9733, 65, 128522, 20013]` 依次添加 `★`、`A`、`😊`、`中`，再读取 [texts/showcase.txt](texts/showcase.txt)。
- 字体列表同时展示 `./*.ttf`、`./` 和具体文件，实际相同字体会去重。
- 映射为 `A → Hello`、`B → @`、`C → C`（只覆盖字体）、`★ → STAR`、`😊 → :)`、`中 → CN`。

第二页使用内嵌文字 `0123456789+-=:`，`chars: [37]` 额外添加 `%`，并开启等宽对齐。两个页面采用不同文字来源，展示文件文字与内嵌文字共存的配置方式。

本例的文字文件只含 ASCII，非 ASCII 源字符均映射为随附字体能够显示的 ASCII 文本，因此不依赖本机 Emoji 或 CJK 字体。要看真实中文、Emoji 字形与系统回退，使用 `06`。

配置同时混用原文、`\uXXXX` 转义和 Emoji 代理对写法，解码后的映射不变；详细规则见第 08 例。

`is_draw_debug` 默认关闭，但各调试选项及颜色均已填写，可打开总开关观察。`use_gpu: true` 请求 GPU，仍支持不可用时的 CPU 回退。若只想使用其中一种文字来源或一个页面，参考 `03` 或基础配置，不必保留全部字段。

## 使用示例体验六个工具

打开任意示例的编辑器，从顶部「工具」菜单选择：

| 工具 | 建议体验 |
| --- | --- |
| **查找字符字体** | 输入 `U+1F60A` 查看 `😊` 对应的配置与系统字体，或输入 `A` 查看随附字体；两个输入框同步，并可复制字体名。 |
| **文本字体分析** | 打开 `02`，输入 `ABC😊`，查看 `Hello`、`OK`、`C`、`:)` 的预览及每个渲染字符的字体。源字符列仍保留映射前的码点。 |
| **项目缺字检查** | 对 `06` 点击「扫描当前项目」，查看本机的系统回退与缺字；对 `03`、`99` 还可查看文字文件与映射替换的扫描结果。 |
| **导出检查** | 先导出示例，再用「使用项目导出路径」或指定已有 `.fnt` 后点击「检查文件」。`07`、`99` 会提示多页与 Cocos 的兼容限制；`05` 的底色和调试框可能产生边缘墨色警告。 |
| **Unicode 字符浏览器** | 选择区段或跳转至 `U+1F60A`，逐页查看原字；关闭系统回退可检查随附字体自身的覆盖。这里不应用 `02`、`99` 的字符映射，所以原字缺失与映射后可导出并不矛盾。 |
| **多字体对比** | 从配置字体与系统字体中选择最多 8 个字体面，输入最多 512 个 Unicode 标量的同一份样本，再点击「渲染对比 / 刷新」。固定字体面渲染，不应用映射或后备字体；缺字显示红框与编码。 |

浏览器每页最多显示 96 个码点。选中字符后，可以复制字符、`U+XXXX` 编码或不含外围引号的 JSON 转义，例如 `😊` 对应 `\uD83D\uDE0A`。「添加到所选配置页」将它追加到该页的 `chars`，不重复已有的 `chars` 项，也不修改 `text_file`。「添加 / 编辑字符映射」只打开草稿，编辑后仍需「应用映射」；如果文字来源没有这个源字符，还要另行添加。NUL 和 CR / LF 不能作为图集字符添加，代理项不能作为独立 Unicode 字符选择。

项目检查和导出检查都是只读后台快照；修改配置、字体、文字来源文件或重新导出后需再次检查。导出检查仅读取已有 BMFont 文本文件和引用的 PNG，不生成或修复文件。像素检查限制每张 PNG 与该页累计扫描的字格分别不超过 `16 × 1024 × 1024` 像素，超限会跳过相应像素检查。边缘非透明只是一项提示，不能单凭它判断裁切。

## 配置与工具的边界

项目 JSON 保存的是字体生成设置。工具窗口的输入、查询结果、下划线、删除线及预览样式不是新的 JSON 配置字段，也不会修改项目的文字样式。工具中明确点击添加字符、应用映射则会修改项目配置，保存 JSON 后持久化。分析与对比窗口初始采用项目的字号、粗体与斜体，之后可单独调整；更改输入、页面或字体配置后，点击刷新以获得对应结果。

需要可移植的实际输出时，应随项目提供所需字体并使用文件路径；系统字体名称和系统回退的结果取决于运行机器。当前渲染不组合复杂文字或多码点 Emoji 序列。
