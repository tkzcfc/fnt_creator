# UI language resources

Add one UTF-8 JSON file to this directory to add a language. The editor discovers the file at startup and adds it to **Settings → Language**; no C++ changes are required.

The file has three fields:

```json
{
    "id": "es",
    "name": "Español",
    "translations": {
        "File###file_menu": "Archivo###file_menu",
        "Save": "Guardar"
    }
}
```

`id` contains letters, numbers, `-`, or `_` and is stored in the editor preferences. `name` is shown in its native form in the language menu. Each key in `translations` is the English fallback string used by the UI, including the `###...` ImGui ID suffix when one is present. For a new language, missing entries fall back to English, so it can be translated incrementally.

English and Simplified Chinese are built into the editor. Their built-in strings are the fallback; optional `en.json` and `zh.json` files can override any subset of those strings. These files use the same format as the example, with `id` set to `en` or `zh`; missing entries keep the built-in translation. Keep printf placeholders such as `%s`, `%d`, `%zu`, and `%.1f` in translated values. Set `FNT_CREATOR_UI_FONT` to a font that covers the language's writing system when the default UI font does not include its characters.

When running a packaged build, put files beside the executable in `locales/`. During development the editor also reads `resources/locales/` from the working directory. `FNT_CREATOR_LOCALES` can point to another locale directory.
