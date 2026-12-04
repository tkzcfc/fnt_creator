#include <fstream>
#include <sstream>
#include <iostream>
#include <cstdlib>
#include <cstring>
#include "FntGen.h"
#include "Editor.h"
#include "Utils.h"
#include "Version.h"

#include <glad/glad.h>
#include <GLFW/glfw3.h>

GenerateConfig readConfig(const std::string& filename)
{
    GenerateConfig config;
    try
    {
        if (filename.empty())
            config = makeRecommendedConfig();
        else
            ajson::load_from_file(config, filename.c_str());
    }
    catch (const std::exception& e)
    {
        std::cerr << "load json exception: " << e.what();
        std::exit(-1);
    }

    if (config.schema_version != CURRENT_CONFIG_SCHEMA_VERSION)
    {
        std::cerr << "unsupported schema_version: " << config.schema_version
                  << " (expected " << CURRENT_CONFIG_SCHEMA_VERSION << ")" << std::endl;
        std::exit(EXIT_FAILURE);
    }

    normalizeConfig(config);

    return config;
}

int main(int argc, char* const argv[]) 
{
    if (argc == 2 && std::strcmp(argv[1], "--version") == 0)
    {
        std::cout << "FNT Creator " << fnt_creator::version << '\n';
        return EXIT_SUCCESS;
    }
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
            std::error_code ec;
            const auto projectPath = std::filesystem::absolute(std::filesystem::path(configFileName), ec);
            if (ec)
                std::cerr << "Cannot resolve project directory: " << ec.message() << std::endl;
            else
                ok = gen.run(config, projectPath.parent_path());
        }
        if (window)
            glfwDestroyWindow(window);
        glfwTerminate();
        return ok ? EXIT_SUCCESS : EXIT_FAILURE;
    }
}
