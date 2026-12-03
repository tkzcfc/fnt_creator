# FNT Creator

[简体中文](readme.md) | **English**

A bitmap font editor with live previews. Export fonts and text effects as **BMFont text-format `.fnt` files and `.png` atlases** on Windows, macOS, and Linux, or generate them from the command line.

![Current FNT Creator editor with the Cyber Neon preset, glyph atlas, and typeset preview](imgs/editor-neon.png)

*An actual screenshot of the current editor using the built-in Cyber Neon (赛博霓虹) style. Apply it with one click in the editor; the basic example uses plain white text on a transparent background.*

## Features

- **Live editing:** atlas and typeset previews with zoom, pan, resizable panels, and separate viewing modes.
- **Text effects:** 26 built-in presets, a quick composer for gradients, outlines, shadows, glow, and 3D extrusion, plus individual controls for layered effects.
- **Character sources:** enter text directly or read a UTF-8 file; remove duplicates while preserving first-occurrence order, including CJK and other Unicode characters.
- **Font fallback:** configure an ordered font list per page, or drop TTF, OTF, and TTC files into the editor.
- **Layout inspection:** preview Cocos2d-x Label coordinates, content bounds, anchors, character spacing, and explicit line breaks.
- **Shared workflow:** use the same JSON project in the editor and CLI, with transparent backgrounds, automatic spacing, and CPU / GPU rendering.

## Quick start

### Open the editor

Run `fnt_creator` to start a new project, or open a saved configuration:

```bash
fnt_creator config.json --gui
```

1. In **Content & fonts**, enter the characters to export and add font files or font names.
2. In **Text effects**, choose a one-click style or build an effect with the quick composer.
3. Check the atlas and typeset previews. Enable automatic spacing and line height in **Character spacing** for large outlines, glows, or extrusions.
4. Set the output path in **Export settings**, then click **Export FNT + PNG**.

Use **File → Save** (`Ctrl / Cmd + S`) to save the editable JSON project, or **Save as** (`Ctrl / Cmd + Shift + S`) to choose a new path. Saving normalizes the JSON and removes unknown fields.

### One basic example

[example/config.json](example/config.json) demonstrates **40px white text, a transparent background, one font, and one page**, using the included `montserrat_bold.ttf`. After building from source, run this from the repository directory:

```bash
cd example
../build/Bin/Release/fnt_creator config.json --gui
```

On Windows, use `..\build\Bin\Release\fnt_creator.exe config.json --gui`.

Effects are available directly in the editor rather than as separate example projects. Their source files live in [resources/presets/](resources/presets/). The build copies them to `presets/` next to the executable; include that directory when distributing the application.

### Generate from the command line

Omit `--gui` to export and exit:

```bash
fnt_creator config.json
```

The exit code is `0` on success and nonzero on failure. The basic example produces `out.fnt` and `out.png`. Rendering falls back to the CPU when a display or compatible GPU is unavailable.

## Read characters from a file

First create a UTF-8 file containing your characters, such as `texts/characters.txt`. For larger character sets, use the page's **Text file** field or drop a `.txt` / `.text` file into the editor. In JSON, replace `text` with `text_file`:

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

- Files must be **UTF-8**, optionally with a UTF-8 BOM. The whole file is read as text; JSON or CSV fields are not extracted.
- A nonempty `text_file` **replaces** the page's inline `text`. Clear the path or choose **Use inline text** to switch back. `chars` can still supply additional Unicode codepoints.
- Characters are deduplicated by Unicode codepoint in first-occurrence order. CR / LF are skipped; spaces are kept. The source file is never modified, and its contents are not written into the project JSON.
- Click **Reload** to refresh the preview. Every export rereads the file. Missing files, invalid UTF-8, UTF-16 / UTF-32, and embedded NUL produce errors. A source read failure does not use stale cached text or overwrite the previous set of exported files.
- An empty file does not restore default characters. Generation fails if no page has any glyphs to generate.

### Relative paths

| Path | Resolved relative to |
| --- | --- |
| `pages[].text_file` | The configuration directory, or the working directory for an unsaved project |
| Font files in `pages[].fonts` | The application's working directory |
| `output_file` in the editor | The configuration directory |
| `output_file` in the CLI | The application's working directory |

Use absolute paths if the launch directory is uncertain. When saving a project into another directory, the editor rebases relative `text_file` paths to keep pointing to the original source. Font paths continue to follow the rule above.

## Common actions

| Task | Where to find it |
| --- | --- |
| Change UI language | **Settings → Language**; add a JSON file under `resources/locales/` to add a language |
| Apply a built-in effect | **Text effects → One-click styles**; filter and click a style |
| Combine common effects | **Text effects → Quick composer**, then **Apply quick combination** |
| Save a custom style | **Effect presets → Save current effect as preset** |
| Change the workspace | **View** for split / atlas / typeset mode; drag the panel dividers |
| Inspect the atlas | Scroll to zoom, drag to pan, double-click to fit, or choose **1:1** |
| Inspect anchors | **Anchor** for coordinates and the grid; drag the yellow cross or Alt-drag the text |
| Select the renderer | **Settings → Renderer**; CPU is used if GPU rendering is unavailable or the atlas is too large |

Applying a preset replaces only `text_style`, keeping characters, font lists, and output settings. One-click styles can preserve the current font size. The editor also loads a `presets/` directory next to the project and saves custom presets there. Quick composer settings remain a draft until applied; use **Individual controls** for complex gradients and layered shadows.

Language and panel layout are stored in the system user configuration directory, separately from the font project. English and Simplified Chinese are built into the editor; optional `resources/locales/en.json` and `zh.json` files override matching built-in strings, while omitted entries keep their built-in text. The UI uses an available system CJK font; override it with `FNT_CREATOR_UI_FONT` if needed. See [`resources/locales/README.md`](resources/locales/README.md) to add another UI language with one UTF-8 JSON file. Untranslated entries fall back to English, and builds copy locale files to `locales/` beside the executable.

## Configuration reference

Omitted JSON fields use defaults. Start with the basic example or a project saved by the editor. All length values are in pixels.

| Field | Purpose |
| --- | --- |
| `output_file` | Required target `.fnt` path; a `.png` with the same base name is also generated |
| `text_style` | Font size, fill, gradients, outlines, shadows, and blend modes; colors use `#RRGGBBAA` |
| `pages[].text` / `text_file` | Inline text / external character source |
| `pages[].chars` | Additional Unicode codepoints; `[8364]` adds `€`, for example |
| `pages[].fonts` | Font paths or names, tried in order before system fallback |
| `pages[].fixed_width_alignment` | Use the largest advance on the page for all glyphs; useful for digits |
| `auto_spacing` / `auto_line_height` | Include effect extents in advances / line height; enabled in new projects and the example, disabled when absent from legacy configs |
| `glyph_padding_xadvance` / `line_spacing` | Additional character / line spacing; may be negative |
| `glyph_padding_yadvance` | Vertical glyph offset; positive moves down |
| `glyph_padding_up/down/left/right` | Extra glyph-cell padding without changing on-screen text position |
| `spacing_glyph_x` / `spacing_glyph_y` | Gaps between atlas cells; both default to 1px |
| `padding_up/down/left/right` | Padding around the atlas |
| `max_width` / `power_of_two` | Maximum atlas width / power-of-two dimensions |
| `use_gpu` | Request GPU rendering, with CPU fallback |
| `is_draw_debug` | Draw debug bounds into the atlas; disable for final exports |

Drawing order is outline shadows → outline → text shadows → text. `effect` / `outline_effect` support `linear_gradient`; `shadows` / `outline_shadows` support multiple layers. The built-in presets show complete `text_style` examples.

### Character order and coverage

On the same machine, the same configuration and character inputs preserve the same order: pages are processed in configuration order, with `chars` first on each page, followed by the first occurrences in the active text source. Duplicates across pages retain the first successfully matched glyph. Empty pages are skipped. Atlas placement and FNT `char` records follow that order.

This does not require identical output across machines or pixel-identical PNGs. Characters without a suitable font are reported and skipped, so successful export does not imply full coverage; inspect the atlas. Emoji require suitable fonts. Glyphs are generated per codepoint, without shaping multi-codepoint ZWJ, skin-tone, or flag sequences.

### Cocos2d-x notes

- Use **one page** for the supported Cocos workflow. Put multilingual font fallbacks in that page's `fonts` list; multipage FNT is not supported by the current compatibility target.
- The preview simulates BMFont Label behavior in Cocos2d-x **3.17.2 / 4.0**: X right, Y up, explicit line breaks, alignment, and anchors. Automatic wrapping, fixed-size clipping, rich text, and runtime effects are outside the simulation.
- The default anchor is `(0.5, 0.5)`. Content bounds follow advances and line height; outlines and shadows may extend beyond them.
- Use the exported `xadvance` with runtime additional character spacing set to `0`. Adjust `line_spacing` for extra line spacing, or override `lineHeight` in the engine.
- Preview anchors, zoom, alignment, and preview spacing do not change the FNT. Canvas background affects only the preview; glyph background is exported.

## Build from source

Requires a C++20 compiler and **CMake 3.24+**. Configuration automatically downloads a prebuilt Skia m116 package.

On Ubuntu / Debian, install the dependencies first:

```bash
sudo apt install build-essential cmake libgl-dev libfontconfig-dev \
    libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev
```

macOS requires Xcode Command Line Tools. On Windows, use Visual Studio with the C++ tools installed.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

The executable and `presets/` directory are written to `build/Bin/Release/`. On macOS, set `-DCMAKE_OSX_ARCHITECTURES=arm64` or `x86_64` if needed; universal builds are not supported. For offline builds, use `-DSKIA_DIR=/path/to/skia` to select an extracted prebuilt package.

The [GitHub Actions workflow](.github/workflows/build.yml) builds Linux, macOS, and Windows targets for x64 / arm64, selected by platform or a custom target list. The Linux arm64 Skia package uses OpenGL ES and falls back to CPU rendering under desktop OpenGL.

## Validation and tests

```bash
cmake -S . -B build -DFNT_CREATOR_BUILD_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Regression tests cover Unicode input, text file sources, stable export order, effect composition, preset structure, and Cocos Label layout. Python enables additional CLI text-source tests and preset validation. Tests still need the application's runtime dependencies and available fonts.

For additional checks against real exports:

```bash
python3 tools/check_glyph_edges.py example/out.fnt
python3 tools/test_font_spacing.py build/Bin/Release/fnt_creator
python3 tools/test_effect_presets.py build/Bin/Release/fnt_creator
```

`check_glyph_edges.py` requires a transparent atlas background. The last command renders and checks every built-in preset with the actual generator.
