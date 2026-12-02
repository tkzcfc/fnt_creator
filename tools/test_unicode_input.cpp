// Headless tests of the real ImGui input widget and Skia system-font fallback.
// cmake -S . -B build -DFNT_CREATOR_BUILD_TESTS=ON
// cmake --build build && ctest --test-dir build --output-on-failure
#include "UiFont.h"
#include "Common.h"
#include "EditorIO.h"
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <include/core/SkFontMgr.h>
#include <include/core/SkTypeface.h>
#include <iostream>
#include <stdexcept>
#include <string>

namespace
{
    std::string clipboard;

    void require(bool condition, const char* message)
    {
        if (!condition)
            throw std::runtime_error(message);
    }

    void checkFallback(ImFontAtlas& atlas, ImFont& font)
    {
        const std::set<unsigned int> codepoints = { 0x4E2D, 0x1F600, 0x1F603, 0x1F604, 0x20BB7, 0x10FFFF };
        require(addUiFallbackGlyphs(atlas, font, codepoints), "Font fallback build failed");
        auto mgr = SkFontMgr::RefDefault();
        int checked = 0, colored = 0;
        for (auto c : codepoints)
        {
            auto face = mgr->matchFamilyStyleCharacter(nullptr, SkFontStyle(), nullptr, 0, c);
            if (!face || !face->unicharToGlyph(c))
                continue; // System-font coverage varies by machine.
            const auto* glyph = font.FindGlyphNoFallback((ImWchar)c);
            require(glyph != nullptr && glyph->Visible && glyph->AdvanceX > 0,
                "A supported supplementary/CJK glyph was not added");
            unsigned char* pixels = nullptr;
            int width, height;
            atlas.GetTexDataAsRGBA32(&pixels, &width, &height);
            bool visible = false, hasColor = false;
            for (int y = (int)(glyph->V0 * height); y < (int)(glyph->V1 * height); ++y)
                for (int x = (int)(glyph->U0 * width); x < (int)(glyph->U1 * width); ++x)
                {
                    const auto* p = pixels + ((size_t)y * width + x) * 4;
                    visible |= p[3] != 0;
                    hasColor |= p[3] != 0 && (p[0] != p[1] || p[1] != p[2]);
                }
            require(visible, "Fallback glyph has no visible pixels");
            require((bool)glyph->Colored == hasColor, "Fallback glyph color flag is incorrect");
            ++checked;
            colored += hasColor;
        }
        const int rects = atlas.CustomRects.Size;
        require(addUiFallbackGlyphs(atlas, font, codepoints), "Repeated fallback build failed");
        require(atlas.CustomRects.Size == rects, "Repeated fallback duplicated glyphs");
        std::cout << "System-font fallback: " << checked << " glyphs, " << colored << " colored\n";
        if (checked == 0)
            std::cout << "SKIP: install a CJK/Emoji font to verify fallback pixels\n";
    }

    void checkInput()
    {
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.DisplaySize = ImVec2(800, 600);
        io.DeltaTime = 1.0f / 60.0f;
        io.ConfigMacOSXBehaviors = false;
        io.ConfigInputTrickleEventQueue = false;
        io.GetClipboardTextFn = [](void*) { return clipboard.c_str(); };
        io.SetClipboardTextFn = [](void*, const char* text) { clipboard = text; };
        std::string text, preview;
        int focus = -1;
        bool active = false;
        auto frame = [&] {
            ImGui::NewFrame();
            ImGui::SetNextWindowPos(ImVec2(0, 0));
            ImGui::SetNextWindowSize(ImVec2(780, 580));
            ImGui::Begin("Unicode input test");
            if (focus == 0) ImGui::SetKeyboardFocusHere();
            ImGui::InputTextMultiline("##text", &text, ImVec2(700, 180));
            active = ImGui::IsItemActive();
            if (focus == 1) ImGui::SetKeyboardFocusHere();
            ImGui::InputTextMultiline("##preview_text", &preview, ImVec2(700, 180));
            ImGui::End();
            ImGui::Render();
            focus = -1;
        };
        auto key = [&](ImGuiKey k, bool ctrl = false) {
            io.AddKeyEvent(ImGuiKey_ModCtrl, ctrl);
            io.AddKeyEvent(k, true);
            frame();
            io.AddKeyEvent(k, false);
            io.AddKeyEvent(ImGuiKey_ModCtrl, false);
            frame();
        };
        focus = 0;
        frame();
        frame();
        require(active, "Test input did not receive keyboard focus");
        const std::string mixed = "A中文😀😃😄𠮷Z";
        clipboard = mixed;
        key(ImGuiKey_V, true);
        require(text == mixed, "Pasting mixed UTF-8 text lost supplementary codepoints");
        key(ImGuiKey_A, true);
        key(ImGuiKey_C, true);
        require(clipboard == mixed, "Copy did not preserve UTF-8");
        key(ImGuiKey_X, true);
        require(text.empty() && clipboard == mixed, "Cut did not preserve UTF-8");
        key(ImGuiKey_Z, true);
        require(text == mixed, "Undo did not restore supplementary characters");

        key(ImGuiKey_A, true);
        clipboard = "😀😃😄";
        key(ImGuiKey_V, true);
        key(ImGuiKey_End);
        key(ImGuiKey_Backspace);
        require(text == "😀😃", "Backspace did not delete exactly one supplementary codepoint");
        key(ImGuiKey_Home);
        key(ImGuiKey_Delete);
        require(text == "😃", "Delete split a supplementary codepoint");

        key(ImGuiKey_A, true);
        io.AddInputCharactersUTF8(mixed.c_str());
        frame();
        require(text == mixed, "UTF-8 keyboard input lost characters");
        key(ImGuiKey_A, true);
        io.AddInputCharacterUTF16(0xD83D);
        io.AddInputCharacterUTF16(0xDE04);
        frame();
        require(text == "😄", "UTF-16 surrogate-pair input was not combined");

        std::string large;
        for (int i = 0; i < 1024; ++i) large += mixed;
        key(ImGuiKey_A, true);
        clipboard = large;
        key(ImGuiKey_V, true);
        require(text == large, "Resizing the UTF-8 input buffer corrupted a long paste");
        focus = 1;
        frame();
        frame();
        clipboard = "😀😃😄";
        key(ImGuiKey_V, true);
        require(preview == clipboard && text == large, "Preview input paste failed");
        PageConfig saved;
        saved.text = mixed;
        PageConfig reopened;
        const std::string encoded = editor_io::toJsonString(saved);
        ajson::load_from_buff(reopened, encoded.c_str(), encoded.size());
        require(reopened.text == mixed, "Saving and reopening JSON lost supplementary characters");
        std::cout << "PASS: paste, copy, cut, undo, delete, UTF-8/UTF-16 input, long paste, preview\n";
        std::cout << "PASS: project text JSON save/reopen round trip\n";
    }
}

int main()
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    try
    {
        auto& atlas = *ImGui::GetIO().Fonts;
        auto* font = atlas.AddFontDefault();
        require(atlas.Build(), "Default atlas build failed");
        checkFallback(atlas, *font);
        checkInput();
        ImGui::DestroyContext();
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << "FAIL: " << e.what() << '\n';
        ImGui::DestroyContext();
        return 1;
    }
}
