

```

生成fnt字体： fnt_creator config.json

编辑模式打开：fnt_creator config.json --gui

```

## 编辑模式

- 工作区贴合窗口边缘，导航和状态栏不留外层空白；左侧采用图标与文字对齐、上下居中的导航项，并用高亮条标识当前模块。顶部为「文件 / 视图 / 设置」菜单；左侧导航分为文字与字体、效果配置、效果预设、字距行距、图集设置、导出和高级设置；底部显示实际渲染设备、图集尺寸、字形数和耗时。
- 在顶部「视图」菜单可切换「双预览 / 仅图集 / 仅排版」。拖动参数面板右侧或两个预览之间的分隔条可调整大小。图集支持滚轮缩放、拖动平移、双击适应和 1:1 显示；排版中的辅助线可在「视图 → 排版辅助线」中调整。「背景…」支持修改字形底色及透明度，也可「一键透明」去掉矩形底色；字形底色会同步到图集和导出。画布背景色只影响预览，新项目默认使用透明字形底色。
- 「设置 → 语言」支持简体中文和 English，即时切换。语言、面板宽度和预览布局独立保存在系统用户配置目录（Windows：`%APPDATA%/FntCreator/editor.json`，macOS：`~/Library/Application Support/FntCreator/editor.json`，Linux：`$XDG_CONFIG_HOME/fnt_creator/editor.json` 或 `~/.config/fnt_creator/editor.json`）。
- 「设置 → 渲染设备」可手动选择 CPU 或 GPU / OpenGL，同时作用于预览和导出，保存项目时写入 `use_gpu`。GPU 不可用时禁用 GPU 选项；已有项目选择了 GPU 时保留设置并自动使用 CPU。图集超出 GPU 尺寸限制也会回退到 CPU，底部会显示实际使用的设备。

- 各参数分组提供「推荐设置」按钮，可覆盖手动调整：文字与字体恢复自然比例宽度；外观 / 预设恢复 40px 白色文字、透明底色、无描边阴影；字距行距开启按效果自动留距并清零额外偏移；图集恢复 2048px 最大宽度、2 的幂尺寸、1px 格子间隔、零额外留白；高级恢复正常混合模式、描边倍数 2 并关闭调试。按钮保留文字内容、字体列表和文件路径。新项目使用同一套推荐值。
- 排版预览中的「推荐」恢复中心锚点 `(0.5, 0.5)`、左对齐、预览字距 0、缩放 1:1、画布色和辅助线。影响导出的推荐排版请在「字距与行距」分组应用；旧项目保持已有参数，点击该组推荐按钮即可启用自动留距。

- 「保存」（Ctrl / Cmd + S）写回打开的配置文件（会重新排版成标准 JSON，不认识的字段会被去掉），「另存为」（Ctrl / Cmd + Shift + S）可以填写新路径。
- 「文件 → 导出 FNT + PNG」或导出模块中的「导出 FNT + PNG」生成所有页的 fnt 和 png。编辑器里 `output_file` 是相对路径时，相对于配置文件所在目录。
- 「效果配置 → 编辑模式」提供三种方式：**一键风格**（默认，搜索并点击名称应用，可保留当前字号并恢复试用前效果）、**快捷组合**（用开关、颜色和少量滑杆组合两色渐变、描边、投影、外发光及立体厚度；也有简洁描边、柔和发光、渐变立体起点）和 **逐项配置**（保留全部原有参数）。切换模式不会修改当前效果。快捷组合使用独立草稿，「从当前效果提取常用属性」也仅修改草稿；点击「应用快捷组合」才替换已有渐变、描边、阴影和混合模式，保留字号、粗斜体及字形底色，可恢复上次应用前效果。复杂的多色渐变和多层效果请在逐项配置中精调。
- 内置效果预设共 26 个，新增王者鎏金、冷光秘银、赛博霓虹、草莓软糖、薄荷冰晶、熔岩火焰、复古像素、漫画爆炸、柔和奶油、翡翠宝石、梦幻紫晶、海盐蓝调、街机双色、日落橙霞、极简白字和纸张剪影。GitHub Actions 构建产物会携带 `presets/`，使用时与可执行文件放在一起。
- 排版预览显示 **Cocos2d-x Label 坐标系**：X 向右、Y 向上；黄色十字是 Label 位置 `(0,0)`，蓝框是 `contentSize`，蓝点为 Label 本地左下角。默认中心锚点 `(0.5,0.5)`。点击「锚点」可修改 Anchor X / Y，或用九宫格选择角点和中心；也可拖动画布黄色十字或按住 Alt 拖动文字来调整锚点。Label 位置保持不变，文字随锚点移动，支持 0～1 以外的锚点。
- 预览画布支持滚轮缩放、右键 / 中键平移和双击归中。「选项…」可调整多行左 / 中 / 右对齐、坐标轴、内容框与各类辅助线，并适应画布或修改背景。锚点、对齐、缩放和预览字距仅影响预览，不写入字体项目或 FNT。
- 效果预设：程序目录和配置文件目录下 `presets/` 里的 json。应用预设只替换 `text_style`，不改页面、字体和输出设置。「把当前效果保存为预设」保存到配置文件目录的 `presets/`。
- 可以把 ttf / otf / ttc 文件拖进窗口，加到当前页的字体列表。
- 文字和排版预览输入框支持直接粘贴 Emoji（例如 😀😃😄）及其他补充平面字符，并按 UTF-8 保存。界面缺字会按需使用系统字体回退，支持彩色 Emoji；预览和导出仍按页面字体列表及系统字体匹配。系统需要安装包含相应字形的字体。当前按单个 Unicode 码点生成字形，不对 ZWJ、肤色或国旗等多码点组合进行合字。
- 界面字体按平台查找系统中文字体（Windows：msyh / simhei，macOS：PingFang / STHeiti，Linux：Noto Sans CJK / 文泉驿微米黑），也可以用环境变量 `FNT_CREATOR_UI_FONT` 指定字体文件。找不到中文字体时界面显示英文。

## 配置说明

配置文件是 JSON，示例见 [example/](example/)。没有写的字段使用默认值，不认识的字段会被忽略。长度单位都是像素（按 `font_size` 字号绘制时的像素）。

### 在 Cocos 中使用

- Cocos 只支持单 page 的 fnt。多语言的字要放在同一个 page 里，在这个 page 的 `fonts` 里按顺序列出各语言的字体。生成多个 page 时会打印警告。
- 预览按 Cocos2d-x **3.17.2 / 4.0** 的 BMFont `Label`、自动内容尺寸和显式换行规则模拟，字号等于 FNT 字号、内容缩放因子为 1。`contentSize` 宽度由步进决定，高度由行数和 `lineHeight` 决定；描边、阴影及负 bearing 可超出内容框，不会单独改变锚点。对齐与节点锚点分别计算。暂不模拟自动折行、固定尺寸裁剪、富文本、运行时额外特效或旧版 `LabelBMFont` 的全部行为。规则依据固定版本的 `CCLabelTextFormatter.cpp` 与 `CCNode.cpp`，不代表所有 Cocos 产品的所有 Label 模式。
- 推荐保持 Label 的 `spacingX = 0`（Cocos2d-x 对应 `setAdditionalKerning(0)`），使用导出 FNT 的 `xadvance`；需要额外字距时可调整配置里的 `glyph_padding_xadvance`，或在 Label 上设置 `spacingX`。fnt `info` 行里的 `spacing` 固定写 `0,0`，Cocos 不读它。
- 行距用 `line_spacing`，或者在 Label 上设置 `lineHeight`（会覆盖 fnt 里的 lineHeight）。
- 描边、阴影、发光的范围会自动计算，图集里每个字的格子都能完整放下，不需要再用 `glyph_padding_*` 防止截断。开启 `auto_spacing` / `auto_line_height` 后，效果的外扩范围会分别计入字形步进 / 全局行高，防止相邻字与上下行的特效互相覆盖，预览与导出一致。关闭时保持字体原始度量，粗描边和强发光可能重叠；字距为 0 表示没有额外字距，并不表示按图集格子的宽度前进。自动留距使用完整特效范围，强发光会产生较大的间距，可关闭自动并手动微调。

### 顶层字段

| 字段 | 默认值 | 说明 |
| --- | --- | --- |
| `output_file` | 无（必填） | 输出的 fnt 路径，同名生成 png，例如 `out.fnt` 生成 `out.fnt` 和 `out.png`。相对路径相对于当前工作目录 |
| `use_gpu` | `true` | 有 OpenGL 时用 GPU 渲染，否则用 CPU 渲染 |
| `auto_spacing` | `false`（新项目 `true`） | 保留字体自然留白，为描边和阴影外扩增加 xadvance 并调整 xoffset。空格保留原始步进；不受图集格子间隔和额外留白影响 |
| `auto_line_height` | `false`（新项目 `true`） | 根据所有页面的字体度量和特效范围计算统一 base、lineHeight。旧配置不含此字段时保持原有行高 |
| `line_spacing` | `0` | 加到自动或原始字体 lineHeight 上的像素数，可为负。关闭自动时使用所有字体的最大 ascent + 最大 descent（向上取整） |
| `glyph_padding_xadvance` | `0` | 每个字的 xadvance 额外增加的像素数（相当于固定字距，也可以用 Label.spacingX） |
| `glyph_padding_yadvance` | `0` | 每个字整体下移的像素数（加到 yoffset 上），可为负 |
| `glyph_padding_up` / `down` / `left` / `right` | `0` | 每个字的格子四周的额外留白。只扩大图集里的格子，同时从 xoffset/yoffset 中扣除，字在屏幕上的位置不变 |
| `spacing_glyph_x` / `spacing_glyph_y` | `1` / `1` | 图集里相邻格子之间的横向 / 纵向间隔，不能小于 0 |
| `padding_up` / `down` / `left` / `right` | `0` | 图集四周的留白，不能小于 0 |
| `power_of_two` | `true` | 为 `true` 时图集宽高取 2 的 n 次方 |
| `max_width` | `4096` | 图集最大宽度。小于等于 0 时按 2048 处理；`power_of_two=true` 时上限向下取 2 的幂。单个字格加图集左右留白超出上限时生成失败 |
| `is_draw_debug` | `false` | 在图集上画出每个字的格子和各图层范围，用于调试（其余调试选项只能在编辑模式里修改） |
| `text_style` | | 文字样式，见下文 |
| `pages` | | 页面列表，见下文 |

### text_style

绘制顺序：描边阴影 → 描边 → 文字阴影 → 文字。

| 字段 | 默认值 | 说明 |
| --- | --- | --- |
| `font_size` | `30` | 字号（像素）。在 Cocos 里 Label 字号等于它时为 1:1 |
| `color` | `"#000000ff"` | 文字颜色，`#RRGGBBAA` |
| `blend_mode` | `""` | 文字混合模式，取值见下文，空表示默认（SrcOver） |
| `effect` | 无 | 文字特效（渐变），见下文 |
| `shadows` | `[]` | 文字阴影列表，见下文 |
| `background_color` | `""` | 图集背景色，空表示透明 |
| `is_bold` / `is_italic` | `false` | 按字体名加载字体和选择系统回退字体时使用粗体 / 斜体。用字体文件时不会额外加粗或倾斜 |
| `outline_thickness` | `0` | 描边宽度，0 表示不描边 |
| `outline_thickness_render_scale` | `2` | 实际画笔宽度 = `outline_thickness` × 该值。画笔沿轮廓居中，向外伸出画笔宽度的一半，所以默认值 2 时描边向外伸出 `outline_thickness` 像素 |
| `outline_color` | `"#ffffffff"` | 描边颜色 |
| `outline_blend_mode` | `""` | 描边混合模式 |
| `outline_effect` | 无 | 描边特效（渐变） |
| `outline_shadows` | `[]` | 描边阴影列表，阴影从描边外缘发出 |

阴影（`shadows` / `outline_shadows` 的每一项）：

| 字段 | 默认值 | 说明 |
| --- | --- | --- |
| `offsetx` / `offsety` | `0` | 阴影偏移，向右 / 向下为正 |
| `blur_radius` | `0` | 模糊程度（skia 模糊的 sigma，像素），0 为不模糊。多个偏移 0、颜色相同的阴影叠加可以做外发光 |
| `color` | `"#ffffffff"` | 阴影颜色 |
| `blend_mode` | `""` | 阴影混合模式 |

特效（`effect` / `outline_effect`）：

| 字段 | 默认值 | 说明 |
| --- | --- | --- |
| `effect_type` | `"none"` | `none` 或 `linear_gradient`（线性渐变） |
| `linear_gradient.begin` / `end` | `{0.5, 1}` / `{0.5, 0}` | 渐变起点 / 终点，是相对每个字的文字（或描边）范围的比例坐标，`{0, 0}` 为左上角，`{1, 1}` 为右下角 |
| `linear_gradient.colors` | `[]` | 渐变颜色，至少两个，不足时用黑色补齐 |
| `linear_gradient.pos` | `[]` | 每个颜色的位置（0~1），少于两个时均匀分布 |

混合模式可选：`Clear` `Src` `Dst` `SrcOver` `DstOver` `SrcIn` `DstIn` `SrcOut` `DstOut` `SrcATop` `DstATop` `Xor` `Plus` `Modulate` `Screen` `Overlay` `Darken` `Lighten` `ColorDodge` `ColorBurn` `HardLight` `SoftLight` `Difference` `Exclusion` `Multiply` `Hue` `Saturation` `Color` `Luminosity`。例如文字用 `Clear` 可以做镂空字。

### pages

每个 page 生成一张 png。Cocos 只支持单 page，一般只写一个。

| 字段 | 默认值 | 说明 |
| --- | --- | --- |
| `text` | 常用英文字母、数字和符号 | 内嵌的待生成文字（UTF-8），重复的字只生成一次；`text_file` 非空时不参与生成 |
| `text_file` | `""` | 可选的 UTF-8 文字文件路径，非空时从文件读取文字，替代 `text`；相对路径按配置文件所在目录解析 |
| `chars` | `[]` | 用 Unicode 码点补充要生成的字，例如 `[8364]` |
| `fonts` | `[]` | 字体文件路径或字体名，每个字按顺序使用第一个包含它的字体，都没有时使用系统字体 |
| `fixed_width_alignment` | `false` | 等宽：本页所有字的格子按最宽的字居中补齐，xadvance 取最大值。适合数字 |

多个 page 包含同一个字时只保留第一个。编辑器仅绘制当前页，但所有页共同参与字体匹配、去重和 base / lineHeight 计算，与导出一致。空页和去重后没有字的页不输出；没有任何可生成字形时报告失败。

字体回退后仍找不到的字符会打印提示并跳过，因此导出成功只表示生成了非空结果，不代表覆盖了所有请求字符。应检查所需文字的完整覆盖。字体文件的相对路径按程序工作目录解析；可以使用绝对路径消除歧义。

### 从文件读取文字

在每页设置可选字段 `text_file`，即可将待导出的文字放在独立的文件中。例如：

```json
{
    "output_file": "out.fnt",
    "pages": [
        {
            "text_file": "texts/characters.txt",
            "fonts": ["montserrat_bold.ttf"]
        }
    ]
}
```

- `text_file` 非空时，文件文字**替代**该页的 `text`，不会混入默认的英文字母和符号。`chars` 仍可补充码点，并优先于文件文字生成。没有 `text_file` 或值为空时，旧配置的 `text` 行为保持不变。
- 文字文件使用 **UTF-8** 编码，支持 UTF-8 BOM、中文、Emoji 及其他补充平面字符。程序读取整个文件作为文字，不解析 JSON、CSV 等文件里的字段；UTF-16、无效 UTF-8 或包含 NUL 的内容会报告错误，请先转换为 UTF-8 文本。
- 文件内容按 Unicode 码点去重，保留首次出现的顺序；CR / LF 换行符不生成字形，空格仍然保留。只读取文件，不会修改原文件，也不会把加载后的长文本写回配置。
- 相对的 `text_file` 路径在命令行和编辑器中都相对于**配置文件所在目录**；没有保存过的编辑器项目相对于当前工作目录。绝对路径可直接使用。此规则只适用于文字文件，`fonts` 的相对路径仍按程序工作目录解析。
- 编辑器的「文字与字体」中可填写文字文件路径，也可直接拖入一个 TXT / .text 文件，查看读取数、去重数和去重后的字符。「重新读取」可更新预览，不会将项目标记为已修改；每次导出都会重新读取文件，因此不需要把最新内容重新保存进配置。清空路径或选择「使用内嵌文字」可恢复编辑原有的 `text`。另存为到其他目录时会调整相对的 `text_file` 路径，继续指向原来的来源文件。
- 文件丢失、无法读取或编码不支持时，预览 / 导出会显示错误，不会偷偷改用旧缓存或内嵌文字。空文件不会恢复默认字符；如果所有页面都没有可生成字符，生成失败。

完整示例见 [example/text_from_file.json](example/text_from_file.json) 和 [example/texts/characters.txt](example/texts/characters.txt)。示例字体使用相对工作目录的路径，请从 `example` 目录启动：

```bash
cd example
../build/Bin/Release/fnt_creator text_from_file.json --gui
```

### 稳定导出顺序

在本机使用相同配置和相同文字输入时，保持相同的字符顺序，无需启用额外开关：

1. 按 `pages` 的配置顺序处理。
2. 每页先按 `chars` 数组顺序处理，再按当前文字来源中字符首次出现的顺序处理：`text_file` 非空时使用文件内容，否则使用 `text`。不按 Unicode 码点、字体或字形尺寸重新排序。
3. 重复字符只保留第一次成功匹配的字形；换行符不生成字形。空页和没有剩余字形的页跳过，其余页面保持相对顺序。
4. 图集按上述顺序从左到右、从上到下排布，FNT 中的 `char` 记录使用同一顺序。预览、缓存复用及保存配置后重开都遵循这套规则。

例如 `chars: [90, 65, 90]`、`text: "BA中B"` 的候选顺序是 `Z A B 中`。所有字符均有可用字体时，导出也保持这个顺序。

此保证只针对本机相同输入的字符顺序，不要求 PNG 逐像素相同，也不要求跨机器结果一致。修改文字文件、增删字符或调整输入顺序后，字符集合和后续字形位置可以随之改变。

## 生成结果检查

测试自然字距时，先关闭 `auto_spacing` 和 `auto_line_height`，并把配置中的 `glyph_padding_xadvance` 和 Label / 排版预览的 `spacingX` 都设为 0。全角标点使用字体本身的 advance，墨迹之间的空隙不等于额外字距。

- `python3 tools/check_glyph_edges.py output.fnt` 检查字格是否越界、最外圈及格子外的 alpha（要求透明背景），同时校验页号和字符计数，拒绝空结果。
- `python3 tools/test_font_spacing.py build/Bin/Release/fnt_creator` 使用实际生成器导出 FNT / PNG，验证自动留距、上下行效果范围、手动微调、空格、等宽与旧配置兼容性（需配置可执行文件运行时依赖）。
- 用 `cmake -S . -B build -DFNT_CREATOR_BUILD_TESTS=ON` 启用无窗口回归测试，构建后运行 `ctest --test-dir build --output-on-failure`（多配置生成器加 `-C Release`）。测试覆盖外部文字文件读取（UTF-8 / BOM、中文路径、Unicode 去重、错误输入、文件变更重读及失败保留旧输出）、字符收集及真实导出的稳定顺序（重复导出、保存重开、空页 / 跨页去重、预览切页及缓存复用）、Unicode 输入与 JSON 保存重开、快捷效果组合与属性保留、Cocos Label 内容尺寸 / 字距 / 显式换行 / 锚点变换；安装了 Python 时也检查全部预设结构。字体回退像素检查使用本机已安装的字体。
- `PYTHONDONTWRITEBYTECODE=1 python3 tools/test_text_source_cli.py build/Bin/Release/fnt_creator` 验证从其他工作目录运行命令行时的来源路径、文件变更重读、旧配置兼容，以及读取失败时保留整组已有输出。安装了 Python 时也会随 CTest 自动运行。
- `PYTHONDONTWRITEBYTECODE=1 python3 tools/test_effect_presets.py build/Bin/Release/fnt_creator` 批量真实导出全部预设，检查图集、字形可见性、边缘截断与视觉差异；不传可执行路径时只检查预设格式与参数。
- `python3 tools/cocos_layout_sim.py a.fnt "HelloWorld中文测试，你好。世界！" --compare b.fnt --spacing-x 0 --color FFFFFF --max-diff 1` 比较白色字形本体。缺字、筛选后没有可见字形、结果长度或字符顺序不一致都会失败；也检查光标位置、base 和 lineHeight。镂空字或非白色文字应调整颜色和 alpha 筛选条件。
- `PYTHONDONTWRITEBYTECODE=1 python3 tools/test_layout_tools.py` 运行检查工具的反例回归测试。测试数据创建在临时目录。

## 编译

支持 Windows / Linux / macOS（x64 与 arm64）。需要 CMake 3.24+ 和支持 C++20 的编译器（MSVC 2022 / GCC 11+ / Clang 14+）。

GitHub Actions 仅支持手动触发。在 **Actions → build → Run workflow** 中：

- `platform` 选择 `all` 构建全部 6 个目标，或选择 `linux`、`macos`、`windows` 构建对应系统的 x64 和 arm64。
- 只构建某个架构或组合多个平台时，选择 `custom`，在 `targets` 中填写逗号分隔的目标，例如 `macos-arm64`、`macos-arm64,windows-x64` 或 `linux,macos`。
- 可用架构目标：`linux-x64`、`linux-arm64`、`macos-x64`、`macos-arm64`、`windows-x64`、`windows-arm64`。无效或空的自定义列表会在开始编译前报错。
- 编译失败时，日志末尾会汇总编译器错误，并提供对应的 `build-log-<目标>` 日志附件。

Skia 使用 [JetBrains skia-pack](https://github.com/JetBrains/skia-pack/releases) 的预编译包（m116），在 CMake 配置时自动下载到 `build/_deps/`，不需要手动编译。

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
# 输出: build/Bin/Release/fnt_creator
```

Linux 需要先安装依赖（Ubuntu/Debian）：

```bash
sudo apt install build-essential cmake libgl-dev libfontconfig-dev \
    libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev
```

macOS 需要 Xcode Command Line Tools。如需指定架构：`-DCMAKE_OSX_ARCHITECTURES=arm64`（或 `x86_64`，不支持 universal）。

离线编译或使用自己编译的 skia：先下载对应平台的 `Skia-m116-47d3027-1-<os>-Release-<arch>.zip` 并解压，然后 `cmake -DSKIA_DIR=/path/to/skia ...`。

说明：

- 没有显示器（例如 Linux 服务器）时，命令行模式会自动使用 CPU 渲染。
- Linux arm64 的 skia 包只支持 OpenGL ES，桌面 OpenGL 下会自动回退到 CPU 渲染。



![](./imgs/1.png)



![](./imgs/2.png)
