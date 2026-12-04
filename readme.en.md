# FNT Creator

[简体中文](readme.md) | **English**

A bitmap font editor with live previews. Export fonts and text effects as **BMFont text-format `.fnt` files and `.png` atlases** on Windows, macOS, and Linux, or generate them from the command line.

![Current FNT Creator editor with the Cyber Neon preset, glyph atlas, and typeset preview](imgs/editor-neon.png)

*An actual screenshot of the current editor using the built-in Cyber Neon (赛博霓虹) style. Apply it with one click in the editor; the basic example uses plain white text on a transparent background.*

## Features

- **Live editing:** atlas and typeset previews with zoom, pan, resizable panels, and separate viewing modes.
- **Text effects:** 26 built-in presets with localized Chinese and English names, a quick composer for gradients, outlines, shadows, glow, and 3D extrusion, plus Expert mode for layered effects.
- **Character sources:** enter text directly or read a UTF-8 file; remove duplicates while preserving first-occurrence order, including CJK and other Unicode characters.
- **Font fallback and character mappings:** ordered font files, family names, or directories; override replacement text and fallback fonts for individual characters.
- **Font and export inspection:** find fonts, analyze text, check project coverage and existing exports, browse Unicode characters, and compare font faces.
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

### Example projects

[example/config.json](example/config.json) demonstrates **40px white text, a transparent background, one font, and one page**, using the included `montserrat_bold.ttf`. After building from source, run this from the repository directory:

```bash
cd example
../build/Bin/Release/fnt_creator config.json --gui
```

On Windows, use `..\build\Bin\Release\fnt_creator.exe config.json --gui`.

There are 10 configurations: the minimal basic example, eight focused feature examples, and one comprehensive reference:

| Configuration | Demonstrates |
| --- | --- |
| [config.json](example/config.json) | Plain white text, transparent background, one font and one page |
| [01-font-sources.json](example/01-font-sources.json) | Font files, recursive directories, and wildcard patterns |
| [02-character-mappings.json](example/02-character-mappings.json) | Character substitutions, multiple-character replacements, and priority fonts |
| [03-text-file.json](example/03-text-file.json) | UTF-8 text files and additional Unicode codepoints |
| [04-text-effects.json](example/04-text-effects.json) | Fill and outline gradients, layered shadows and glow, bold and italic |
| [05-layout-debug.json](example/05-layout-debug.json) | Fixed-width digits, spacing, padding, and debug bounds |
| [06-unicode-fallback.json](example/06-unicode-fallback.json) | System font fallback and CJK / emoji coverage checks |
| [07-multiple-pages.json](example/07-multiple-pages.json) | Two pages with nonoverlapping character sets |
| [08-unicode-escapes.json](example/08-unicode-escapes.json) | JSON `\uXXXX` string escapes, including surrogate pairs for emoji |
| [99-all-features.json](example/99-all-features.json) | A comprehensive reference with every configuration field explicitly set |

See the [example guide (Chinese)](example/README.md) for commands, output filenames, and individual notes. CJK and emoji glyphs depend on installed fonts. The multipage examples demonstrate configuration features and are outside the current Cocos compatibility target.

The 26 built-in effects and their Chinese / English names are compiled into [BuiltinPresets.cpp](apps/fnt_creator/BuiltinPresets.cpp), so no separate built-in preset files need to ship. `resources/presets/` keeps one editable example and is copied beside the executable; player-created presets are saved there and loaded dynamically.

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

- Files must be **UTF-8**, optionally with a UTF-8 BOM. The whole file is read as text; JSON or CSV fields are not extracted.
- A nonempty `text_file` **replaces** the page's inline `text`. Clear the path or choose **Use inline text** to switch back. `chars` can still supply additional Unicode codepoints.
- Characters are deduplicated by Unicode codepoint in first-occurrence order. CR / LF are skipped; spaces are kept. Open **Edit source file here** to edit the text, then choose **Save to source file** to write it back explicitly. The editor preserves an existing UTF-8 BOM; file contents are not copied into the project JSON.
- Click **Reload** to refresh the preview. Every export rereads the file. Missing files, invalid UTF-8, UTF-16 / UTF-32, and embedded NUL produce errors. A source read failure does not use stale cached text or overwrite the previous set of exported files. Saving is blocked if the file changed externally since it was loaded; reload it first.
- An empty file does not restore default characters. Generation fails if no page has any glyphs to generate.

### Relative paths

| Path | Resolved relative to |
| --- | --- |
| `pages[].text_file` | The configuration directory, or the working directory for an unsaved project |
| Files, directories, and patterns in page / mapping `fonts` | The configuration directory first; the working directory is tried if the relative source does not exist, for older projects |
| `output_file` in the editor | The configuration directory |
| `output_file` in the CLI | The application's working directory |

Use absolute paths if the launch directory is uncertain. When saving a project into another directory, the editor rebases relative text and font source paths to keep pointing to the same files. System family names are not treated as paths.

## Character mappings and font directories

Under **Content & fonts → Character rendering mappings**, mappings appear in a scrollable table with a fixed height. Search by source character, replacement text, font, or Unicode code point. Click a row to edit text and override fonts in a dialog; click **Apply mappings** to apply additions, edits, or deletions. Alternatively, add `character_mappings` to a page:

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

- `character` must be one Unicode scalar, including supplementary-plane emoji, and must be unique within its page. The source must still occur in the page's `text`, `text_file`, or `chars`.
- A nonempty `text` replaces the rendered content. Omit it or leave it empty to override only the fonts. Replacement text may contain multiple scalars, but no line breaks. Mappings do not apply recursively.
- Each replacement character tries **mapping fonts → page fonts → system fallback**. A replacement may therefore use several fonts. Missing replacement glyphs fail generation instead of silently producing an incomplete substitution.
- BMFont retains the source character ID: `B → Hello` exports one `id=66` cell, with the advance and effect bounds of the entire replacement. Rendering `B` in the consuming application displays that cell.
- Under **Character spacing**, choose whether effects apply to each replacement character or to the mapped phrase as a whole, and adjust the pixel gap between replacement characters. Glyphs without vector outlines use per-character drawing in whole-phrase mode too.
- `fonts/` (a trailing slash is optional) recursively loads `.ttf`, `.otf`, `.ttc`, and `.otc` files in sorted path order, expanded at that position in the list. `fonts/*.ttf` or `fonts/Name?.otf` matches only that directory; `*` and `?` are supported, `**` is not. List order determines priority.
- Rendering is per Unicode scalar; complex-script shaping and multi-codepoint emoji composition are not performed.

## Font and inspection tools

The top **Tools** menu provides six windows:

| Menu entry | Usage |
| --- | --- |
| **Find fonts for a character** | Synchronized character and Unicode inputs accept `U+1F60A`, `0x1F60A`, or bare hexadecimal `1F60A`. Select a configuration page to see supporting configured fonts first, followed by system fonts; preview each face and copy its name. |
| **Analyze text fonts** | Enter multiline text and render it with the selected page's mappings and font order. Inspect the actual rendered characters, font names, sources, mappings, and missing glyphs. |
| **Check project glyph coverage** | Click **Scan current project** to inspect all pages, text files, and mapping replacements. Filter font usage, system fallback, missing glyphs, repeated sources, and font-source problems, or copy the report. |
| **Check exported FNT and PNG** | Select an existing BMFont text-format `.fnt` and click **Inspect files**. Check its referenced PNGs, page/character counts, duplicate IDs, page references, atlas dimensions, glyph rectangles, and suspicious metrics. Pixel and edge-padding inspection is optional. This does not trigger an export. |
| **Unicode character browser** | Browse common ranges, define a custom range, or jump to a code point, with up to 96 code points per page. Preview original characters using the selected page's fonts without mappings; disable system fallback to check configured coverage, and hover for the actual font. |
| **Compare fonts** | Choose up to 8 faces from configured fonts (including mapping overrides) and system fonts. Render the same sample of up to 512 Unicode scalars with each fixed face, without mappings or fallback. Missing glyphs appear as red boxes with their code points listed. |

The finder, text analysis, and comparison windows have independent size, bold, italic, underline, and strikethrough controls. Comparison synthesizes bold/italic when needed while keeping the selected face fixed. These tool styles do not change the project's `text_style`.

In the browser, select a character to copy the character, its `U+XXXX` label, or a JSON escape fragment without surrounding quotes; for example, `😊` becomes `\uD83D\uDE0A`. Surrogate code units are not independent browsable characters. **Add to selected page** appends the code point to that page's `chars`, avoiding duplicate `chars` entries. It also works with `text_file`. The **Extra Unicode code points** list under Content lets you paste characters or `U+XXXX` values, inspect, remove, and reorder entries. NUL, CR, and LF cannot be added. **Add / edit mapping** opens a draft that still requires **Apply mappings**. Add the source separately if it is not already in the page's character sources. Save the project to persist these configuration changes.

Inspection reports are read-only snapshots of the configuration and files read by a background task. Rescan after changing the configuration, fonts, text files, or exports. Project page indices start at `0`; export inspection uses FNT page IDs. The tools do not repair files or guarantee full compatibility with the consuming application; multiple texture pages produce a Cocos compatibility warning.

Export pixel inspection limits each PNG and that page's cumulative glyph-cell scan to `16 × 1024 × 1024` pixels each. Exceeding a limit skips the corresponding pixel checks and reports a note; it is not a complete pixel validation. Nontransparent cell-edge pixels are advisory: backgrounds, debug frames, or tight padding can touch edges intentionally and do not prove clipping. General previews still render per Unicode scalar, without complex-script shaping or multi-codepoint emoji composition.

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

Applying a preset replaces `text_style` and applies character spacing, line spacing, vertical offset, and mapping spacing from its optional `spacing` object. Older presets without `spacing` keep the current layout. Saving a preset includes the current effects and spacing; restoring the effects from before trying presets also restores any spacing they replaced. Characters, font lists, and output settings are kept. One-click styles can preserve the current font size. The editor dynamically loads user presets from `resources/presets/` beside the executable and remains compatible with `presets/` beside a project config. Preset JSON can optionally set `name_zh` and `name_en` for localized display names; presets saved by the editor use the entered name for both languages. Quick composer settings remain a draft until applied; use **Expert mode** for complex gradients and layered shadows.

Language and panel layout are stored in the system user configuration directory, separately from the font project. English and Simplified Chinese are built into the editor; optional `resources/locales/en.json` and `zh.json` files override matching built-in strings, while omitted entries keep their built-in text. The UI uses an available system CJK font; override it with `FNT_CREATOR_UI_FONT` if needed. See [`resources/locales/README.md`](resources/locales/README.md) to add another UI language with one UTF-8 JSON file. Untranslated entries fall back to English, and builds copy locale files to `locales/` beside the executable.

## Configuration reference

Omitted JSON fields use defaults. Start with the basic example or a project saved by the editor. All length values are in pixels.

| Field | Purpose |
| --- | --- |
| `schema_version` | Project JSON schema version; the current value is `1`, and other explicit versions are rejected |
| `output_file` | Required target `.fnt` path; a `.png` with the same base name is also generated |
| `text_style` | Font size, fill, gradients, outlines, shadows, and blend modes; colors use `#RRGGBBAA` |
| `pages[].text` / `text_file` | Inline text / external character source |
| `pages[].chars` | Additional Unicode codepoints; `[8364]` adds `€`, for example |
| `pages[].fonts` | Font paths or names, tried in order before system fallback |
| `pages[].character_mappings` | Per-character replacement text and priority fonts: `character`, `text`, and `fonts` |
| `mapping_effect_scope` / `mapping_text_spacing` | Apply mapped text effects per character or to the whole phrase; set the inter-character gap in pixels (default `0`) |
| `pages[].fixed_width_alignment` | Use the largest advance on the page for all glyphs; useful for digits |
| `auto_spacing` / `auto_line_height` | Include effect extents in advances / line height; enabled in new projects and the example, disabled when absent from legacy configs |
| `glyph_padding_xadvance` / `line_spacing` | Additional character / line spacing; may be negative |
| `glyph_padding_yadvance` | Vertical glyph offset; positive moves down |
| `glyph_padding_up/down/left/right` | Extra glyph-cell padding without changing on-screen text position |
| `spacing_glyph_x` / `spacing_glyph_y` | Gaps between atlas cells; both default to 1px |
| `padding_up/down/left/right` | Padding around the atlas |
| `max_width` / `power_of_two` | Maximum atlas width / power-of-two dimensions |
| `use_gpu` | Request GPU rendering, with CPU fallback; this setting is preserved when saving a project |
| `is_draw_debug` and `is_debug_draw_*` | Select debug cell, glyph, and outline bounds to draw into the atlas; disable for final exports |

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

The executable and the `resources/presets/` example directory are written to `build/Bin/Release/`. On macOS, set `-DCMAKE_OSX_ARCHITECTURES=arm64` or `x86_64` if needed; universal builds are not supported. For offline builds, use `-DSKIA_DIR=/path/to/skia` to select an extracted prebuilt package.

The [GitHub Actions workflow](.github/workflows/build.yml) builds Linux, macOS, and Windows targets for x64 / arm64, selected by platform or a custom target list. The Linux arm64 Skia package uses OpenGL ES and falls back to CPU rendering under desktop OpenGL.

## Versions and releases

Use **Help → Version** or `fnt_creator --version` to see the application version. Source builds read the root `VERSION` file (initially `0.0.0`); `-DFNT_CREATOR_VERSION=1.2.3` overrides it.

Once the workflows are on the default branch, use **Actions → release → Run workflow**. Select a source branch, `patch` / `minor` / `major`, and one or more of the six platform checkboxes. Only Windows x64 is selected by default. Versions advance from the highest of `VERSION` and all stable `vX.Y.Z` tags; the first patch release is `0.0.1`.

After every selected target builds and packages successfully, the workflow commits `VERSION`, atomically pushes the commit and version tag, and publishes a GitHub Release attached to that tag. Each version keeps its own attachments: one complete ZIP per platform, such as `fnt_creator-v0.0.1-windows-x64.zip`, plus `SHA256SUMS`. Packages include the executable, locales, example presets, example projects and font, documentation, third-party notices, and build information. The ordinary build workflow also uploads complete ZIP artifacts.

Releases run serially and never replace existing tags. If the source branch advances during a build, publishing stops; start a new release from the latest commit. `BUILD-INFO.json` records the actual source commit; the tag points to a child commit changing only `VERSION`. Native targets run the extracted executable and export an example. Cross-compiled macOS x64 and Windows ARM64 skip execution checks. macOS currently ships an executable, without an app bundle, signing, or notarization.

The publish job requires `GITHUB_TOKEN` contents write access and branch rules permitting its version commit. If an upload fails after the push, retry the failed publish job in the same workflow run to resume the draft. Public assets are never overwritten. Linux still requires system OpenGL, Fontconfig and X11 libraries; see `START-HERE.txt` in the package.

## Validation and tests

```bash
cmake -S . -B build -DFNT_CREATOR_BUILD_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Regression tests cover Unicode input and JSON escapes, text file sources, font fallback and mappings, project/export inspection, stable export order, effect composition, and Cocos Label layout. Python adds CLI source tests, bundled-example exports, and preset checks. Tests still need the application's runtime dependencies and available fonts.

For additional checks against real exports:

```bash
python3 tools/check_glyph_edges.py example/out.fnt
python3 tools/test_font_spacing.py build/Bin/Release/fnt_creator
python3 tools/test_effect_presets.py build/Bin/Release/fnt_creator
```

`check_glyph_edges.py` requires a transparent atlas background. The last command renders and checks every built-in preset with the actual generator.
