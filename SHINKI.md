# Mahoyo 0.2.0 本地开发版

引擎族为 HUNEX General Game Engine（`hunex-gge`），实现为 Mahoyo（`mahoyo-steam-android-port`）。目标为 Steam 1.1 的《魔法使之夜》。Switch 游戏数据仍归 knife 路线。

## 使用

在支持 hunex-gge 的本地 ShinkiEMU Manager 中加载本地开发库，选择同时包含 WoH.exe 和 data*.hfa 的完整目录。第一次运行需读取资源索引并生成独立缓存。上游 Android 项目新增的 Steam 1.2 支持尚未适配到本核心。当前检查只覆盖 Steam 1.1 版布局及必要资源，不承诺支持其他构建、语言补丁或其他 HuneX 游戏。

| 操作 | 输入 |
|---|---|
| 开始、推进、请求跳过片头 | Enter、空格，或点击对应区域 |
| 自动、快进、隐藏文字 | A、S、H |
| 历史 | B 或右键，PageUp / PageDown 翻页 |
| 分支 | 点击或按相应数字键 |
| 存档槽 | 无选项时按 1 至 9，默认 1 |
| 写入或读取当前槽 | F5、F9。写入会覆盖本核心该槽的记录 |
| 章节间歇 | 点击按钮，或 Enter 继续、F5 存入、Esc 返回标题 |
| 语言 | 核心配置或标题设置选择简中、繁中、日文、英文 |
| 字体 | 原版 CCIT 字形优先，再用 font_path 指定的字体，最后用随包的 Noto |

优先使用宿主提供的私有数据目录。桌面端未提供时，Windows 使用 %LOCALAPPDATA%/ShinkiEMU/cores-data，Linux 使用 XDG_DATA_HOME/shinkiemu/cores-data 或 ~/.local/share/shinkiemu/cores-data。其下 mahoyo/steam11/savedata 保存上游 WHS/WHP，game 保存派生数据。原始 Steam UserData 不参与写入。headless 会隔离并清理用户目录。

## 上游边界

原项目的 CMake、Android 工程、runtime 和工具保持原样。单独在 shinki 目录配置 CMake。运行时、VM、存档、图像解码和演出状态来自 [上游 efbf9a3](https://github.com/david419kr/mahoyo-steam-android-port/tree/efbf9a3f7fa74abbc8e47c686d0397bcd49fe368)。构建时直接提取原 Java 中的 GLSL。影片着色器将 Android 外部纹理改成二维纹理，保留原来的 RGB 输出逻辑。

[CoreKit dc28add](https://github.com/Project-Shinkirou/ShinkiEMU-CoreKit/commit/dc28addb5802cf48f99a1b5345bc10c70a90a5bb) 提供服务查询、帧池、EGL 上下文、纹理、shader、音频解码和 Windows 视频工作线程。原版素材从 HFA 读取，音频混合到宿主提供的 48 kHz 双声道 PCM 接口。Windows 大跨度跳转由 Media Foundation 定位 SDK 暂存的文件。Linux 使用系统 FFmpeg，Android 使用 MediaCodec。最终提交的是 GLES 读回的 CPU 帧。

## 本地构建

需要 CMake 3.22+、Ninja、Python 3、Rust stable 和相邻的 CoreKit-gles 检出（固定 dc28add）。prepare.py 下载并校验 nlohmann/json 3.11.3。Cargo 依赖已锁定。桌面脚本仅构建本地开发库，不生成发布 ZIP。

- Windows x64 使用 PowerShell 7、MinGW-w64、gendef、dlltool 和 ANGLE。运行 `./shinki/build-windows.ps1 -AngleBin <包含三个 DLL 的目录> -GlInclude <包含 EGL、GLES2、GLES3、KHR 的根目录>`。测试使用的 ANGLE 来自本机 Android Emulator，仅供本地使用。
- Linux x64 使用 `sh shinki/build-linux.sh`，需 EGL/GLES3、pkg-config 和 FFmpeg 开发库。当前 Arch 构建依赖 libavformat.so.63、libavcodec.so.63、libswscale.so.10 和 libavutil.so.61。无显示服务时可使用 EGL_PLATFORM=surfaceless。
- Android 使用 PowerShell 7 和 NDK r30，先安装 aarch64-linux-android 与 x86_64-linux-android 两个 Rust 目标，再运行 `./shinki/build-android.ps1 -Ndk <NDK 根目录>`。API 28+。候选库直接链接原版 C++ 运行时和 Rust 媒体绑定。
- Android 原始 APK 保留自己的 Activity 和 Java UI。ShinkiEMU 的原生核心在宿主中离屏绘制，未将完整 Android Activity 打入 ZIP。

## Android 候选构建

[候选工作流](.github/workflows/core-ci.yml) 在指向 shinki 的 PR 上检查 arm64-v8a，手动运行可选 arm64-v8a 或 x86_64。使用只读权限，执行原项目的 VM 行为测试并通过 CoreKit 校验 Cargo 实际产物、资源和许可证依赖闭包。工作流不生成可分发包，不上传产物，不创建发布。仓库名与插件 ID 沿用本地适配名称，未分配上游发行序号。首次公开分发前须审核归属、注册生产者并确认发布身份。

本地设置 MAHOYO_COREKIT 指向与工作流 corekit-rev 相同的检出，ANDROID_NDK_HOME 指向 NDK 30.0.16248370。Windows 上运行 shinki/build-android.ps1。Linux 上使用 CoreKit 的 Android 工具链设置后，运行以下命令。

```sh
python3 .shinki/core-ci.py --target aarch64-linux-android --mode standalone --out build/arm64-v8a
```

## 验证

```sh
shinki-emu-manager headless --core build/win/shinki_emu_mahoyo.dll --game-dir "/path/to/game" --frames 150 --script shinki/start.json --capture-frame 1,45,90,150 --audio-device nullaudiodevice --output build/headless
```

完整游戏隔离副本需要约 18 GB 可用空间。额外的 smoke.cpp、saves.cpp 和 story_test.cpp 只接受 `<game> <独立测试目录> --audio-device nullaudiodevice`。不要把自己的存档目录传给测试程序。验证记录见 [覆盖表](docs/coverage/index.md)。
