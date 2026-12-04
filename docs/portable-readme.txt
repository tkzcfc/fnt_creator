FNT Creator — Portable package / 便携版

解压整个 ZIP 后运行 fnt_creator.exe（Windows）或 fnt_creator（Linux/macOS）。
请保留 locales/ 和 resources/presets/ 与程序的相对位置。
帮助 → 版本 可查看版本号；命令行：fnt_creator --version。

示例：先进入 example/ 目录，再运行：
  Windows: ..\fnt_creator.exe config.json --gui
  Linux/macOS: ../fnt_creator config.json --gui
不加 --gui 可直接生成 out.fnt 和 out.png。

Linux/macOS 如解压工具未保留执行权限：chmod +x fnt_creator
Linux 使用 X11（Wayland 需 XWayland），并依赖系统 OpenGL、Fontconfig、
C/C++ 运行库和常用 X11 库。Ubuntu/Debian 可安装：
  sudo apt-get install libgl1 libfontconfig1 libx11-6 libxrandr2 libxinerama1 libxcursor1 libxi6
Linux 包使用 GitHub Actions 的 Ubuntu 构建环境，不保证兼容更旧发行版。
macOS 包是普通可执行文件，无 .app、签名或公证；可在终端启动。
中文、Emoji 和语言覆盖取决于系统字体，包中只附带示例 Montserrat 字体。

Extract the entire ZIP before launching fnt_creator.exe (Windows) or fnt_creator.
Keep locales/ and resources/presets/ beside the executable.
Help > Version and `fnt_creator --version` show the application version.
Run the example commands above from example/. Omit --gui for command-line export.
If necessary on Linux/macOS, restore executable permissions: chmod +x fnt_creator
Linux requires system OpenGL, Fontconfig, X11/XWayland and C/C++ runtimes;
older distributions than the Actions build environment may not be compatible.
The macOS executable is not an app bundle and is unsigned/not notarized.
Chinese/Emoji coverage depends on fonts installed on your system.

VERSION: application version / 软件版本
BUILD-INFO.json: target and source commit / 平台和源码提交
SHA256SUMS is available on the matching GitHub Release / 校验文件在对应 Release 下载
readme.md / readme.en.md: full documentation / 完整说明
example/README.md: example guide / 示例指南
example/OFL.txt and licenses/: third-party notices / 第三方许可
