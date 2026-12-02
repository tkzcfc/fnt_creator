#pragma once

#include "Common.h"
#include <cstddef>
#include <filesystem>

// 本次实际读取的文字文件快照；不会写回项目配置或来源文件。
struct TextFileInfo
{
    int configIndex = -1;
    std::string file;
    std::string resolvedPath;
    std::string text;
    std::size_t characterCount = 0;
    std::size_t uniqueCount = 0;
    std::string error;
};

// 所有文件通过读取和 UTF-8 校验后，才替换 config 中对应页的 text。
// 调用方应传入配置的运行副本；文件中的文字按首次出现顺序去重，忽略 CR/LF 和头部 BOM。
// 非空 baseDir 为项目配置目录；为空则使用当前工作目录。错误含页号及文件路径。
bool resolveTextFiles(GenerateConfig& config, const std::filesystem::path& baseDir,
    std::vector<TextFileInfo>& files, std::string& error);
