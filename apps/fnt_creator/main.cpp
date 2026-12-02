#include <fstream>
#include <sstream>
#include <iostream>
#include <cstdlib>
#include <cstring>
#include "FntGen.h"
#include "Editor.h"
#include "Utils.h"

#include <glad/glad.h>
#include <GLFW/glfw3.h>

const char* templateConfigStr = R"(
{
    "use_gpu": true,
    "output_file": "out.fnt",

    "spacing_glyph_x": 1,
    "spacing_glyph_y": 1,

    "glyph_padding_xadvance": 0,
    "glyph_padding_left": 0,
    "glyph_padding_right": 0,
    "glyph_padding_up": 0,
    "glyph_padding_down": 0,

    "padding_left": 0,
    "padding_right": 0,
    "padding_up": 0,
    "padding_down": 0,
    "power_of_two": false,
    "max_width": 2048,

    "is_draw_debug": false,

    "text_style": {
        "font_size": 40,
        "color": "#FFFFFFFF",
        "background_color": "#00000000",
        "is_italic": false,
        "outline_thickness": 5,
        "outline_thickness_render_scale": 2,
        "outline_color": "#ffffffff",
        "outline_effect": {
            "effect_type": "linear_gradient",
            "linear_gradient": {
                "begin": {"x":0, "y": 1},
                "end": {"x": 1, "y": 1},
                "colors": ["#741DE7FF", "#E44D1FFF", "#F21A14FF"],
                "pos": []
            }
        },
        "outline_shadows": [
            { "offsetx": 0 , "offsety": 0 , "blur_radius": 5,"color": "#FF00FFFF" },
            { "offsetx": 0 , "offsety": 0 , "blur_radius": 10,"color": "#FF00FFFF" },
            { "offsetx": 0 , "offsety": 0 , "blur_radius": 15,"color": "#FF00FFFF" },

            { "offsetx": 0 , "offsety": 0 , "blur_radius": 5,"color": "#FF00FFFF" },
            { "offsetx": 0 , "offsety": 0 , "blur_radius": 10,"color": "#FF00FFFF" },
            { "offsetx": 0 , "offsety": 0 , "blur_radius": 15,"color": "#FF00FFFF" },

            { "offsetx": 0 , "offsety": 0 , "blur_radius": 5,"color": "#FF00FFFF" },
            { "offsetx": 0 , "offsety": 0 , "blur_radius": 10,"color": "#FF00FFFF" },
            { "offsetx": 0 , "offsety": 0 , "blur_radius": 15,"color": "#FF00FFFF" }
        ]
    },

    "pages": [
        {
            "fixed_width_alignment": false,
            "text": "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_=  ",
            "fonts": [
            ]
        }
    ]
}
)";

GenerateConfig readConfig(const std::string& filename)
{
    GenerateConfig config;
    try
    {
        if (filename.empty())
            ajson::load_from_buff(config, templateConfigStr);
        else
            ajson::load_from_file(config, filename.c_str());
    }
    catch (const std::exception& e)
    {
        std::cerr << "load json exception: " << e.what();
        std::exit(-1);
    }

    normalizeConfig(config);

    return config;
}

int main(int argc, char* const argv[]) 
{
    bool showGUI = false;
    std::string configFileName;
    if (argc > 1)
    {
        configFileName = argv[1];
        if (argc > 2 && strcmp(argv[2], "--gui") == 0)
            showGUI = true;
    }
    else
    {
        showGUI = true;
    }

    auto config = readConfig(configFileName);
    if (showGUI)
    {
        Editor editor;
        return editor.run(config, configFileName);
    }
    else
    {
        // 创建隐藏窗口以获得 OpenGL 上下文（用于 GPU 渲染）
        // 创建失败时（例如没有显示器）FntGen 会自动使用 CPU 渲染
        GLFWwindow* window = nullptr;
        if (glfwInit())
        {
            glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
#ifdef __APPLE__
            glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
            glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
            glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif
            window = glfwCreateWindow(1, 1, "", nullptr, nullptr);
        }

        if (window)
        {
            glfwMakeContextCurrent(window);
            if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
            {
                std::cerr << "Failed to initialize GLAD" << std::endl;
                glfwMakeContextCurrent(nullptr);
            }
        }
        else
        {
            std::cerr << "OpenGL is not available, using CPU rendering" << std::endl;
        }

        bool ok = false;
        {
            FntGen gen;
            ok = gen.run(config);
        }
        if (window)
            glfwDestroyWindow(window);
        glfwTerminate();
        return ok ? EXIT_SUCCESS : EXIT_FAILURE;
    }
}