

```

生成fnt字体： fnt_creator config.json

编辑模式打开：fnt_creator config.json --gui

```

## 编译

支持 Windows / Linux / macOS（x64 与 arm64）。需要 CMake 3.24+ 和支持 C++20 的编译器（MSVC 2022 / GCC 11+ / Clang 14+）。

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
