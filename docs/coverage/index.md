# Mahoyo — HUNEX General Game Engine

基线为 david419kr/mahoyo-steam-android-port v0.6.16（7d7ec7c）。CoreKit 固定 dc28add。上游 VM、指令分派、存档、HFA 索引、图像解码、剧情状态、原始 GLSL 均保持原样。接入只增加 shinki 目录和本地描述、测试文档。没有 Manager 专用核心注册。

| 编号 | 上游路径 | 需验证的接口 |
|---|---|---|
| GGE-1 | runtime/asset_codecs.cpp | Steam 1.1 索引和游戏原目录只读输入 |
| GGE-2 | runtime/vm/machine.cpp、runtime/runtime_api.cpp | 进入首段剧情、推进、存读档、版本化握手、章节分支 |
| GGE-3 | SceneRenderer.java、NoiseSpecial.java | shader 原文提取、合成、遮罩、字体与捕获 |
| GGE-4 | AudioBus.java、MoviePlayer.java | PCM、事件、片头跳转与结束 |
| GGE-5 | CoreKit ABI v4 | ZIP 加载、输入、生命周期、跨会话隔离 |

旧 CPU 适配器的运行结果不计入本次验收。未核实全部指令和分支。
## 本次验收

| 路径 | 证据 |
|---|---|
| CoreKit | 远端 main 已确认 dc28addb5802cf48f99a1b5345bc10c70a90a5bb。视频相关 Rust 测试 23 项通过 |
| Manager | 家族格式测试 7 项通过。只新增 HFA 类型和家族显示名，未加每核心的 Manager 发现注册或下载固定版本 |
| Windows x64 | 最终 ZIP 通过 Core Distribution 隔离预检、安装和复验。Manager 0.7.0 headless 复制完整 Steam 目录，150 次呈现，298 个帧，接受 2 条按键事件，截图确认进入中文正文 |
| Windows 影片 | 加速游戏时钟，实际 PCM 混音和时钟空音频，经过 259 次等待。SDK 正常解码，原影片着色器显示非黑帧，跳转后进入 1_2.chs 偏移 852 |
| 重启存档 | 简中、繁中、日、英分别写入独立测试槽位，销毁会话再打开，逐项比较模块、PC、文本序号和对白；均返回 1_0.chs 偏移 1844 |
| Linux x64 | Arch WSL，Mesa llvmpipe。完整游戏目录执行 ABI 测试 145 帧，PCM 峰值 0.24987。独立 headless 的 125 次呈现另用保留开场资源的缩减样本 |
| Android ARM64、x86_64 | NDK 30，API 28。两个 ZIP 均已链接，主库使用 $ORIGIN 加载媒体库。只读模拟器在启动完成后仍拒绝 ADB 连接，未上机验证，实例已关闭 |

所有执行游戏的本轮测试显式使用时钟驱动的 nullaudiodevice。结果不能证明扬声器输出、长时间同步或设备兼容性。头部测试使用隔离目录，未向 Steam 原始数据和 UserData 写入。机器可读数据见 [local-results.json](local-results.json)。

## 已知边界

- 未验证逐指令、逐条件分支覆盖或整部游戏通关。本次不将早期 CPU 版本的脚本推进数当作新版本的验收证据。
- 原生适配重用上游 GLES 程序和运行时，Android 应用的完整 Java Activity、鉴赏、章节回放、历史跳回、设置、粒子、波形和部分窗口特效未完整移入核心。附加内容依赖的目录元数据仍有缺口。特效关键帧的循环起点尚未逐项还原。不能保证所有剧情分歧与演出一致。
- ANGLE 报告上游着色器 f_sampleImage 与 f_nativeColor_int3 可能未初始化。已检查标题、正文、片头及转场后画面，未做原版逐像素比较。
- Steam .sud 互通尚无证据。Mac、iOS、OHOS、Web 尚未完成对应图形和媒体后端验证。Linux 包依赖系统 libavformat.so.63、libavcodec.so.63、libavutil.so.61 和 libswscale.so.10。
- 以下记录对应上游 7d7ec7c 的本地测试。源码推送不包含发布包或远程分发记录。

Linux 最终影片联测也已完成。在完整 Steam 目录经过 257 次等待，跳过片头后进入 1_2.chs 偏移 852，非黑视频帧包含 2,072,810 个亮像素。

## 组织 fork 首次推送前复验

fork 的上游基线已快进至 efbf9a3f7fa74abbc8e47c686d0397bcd49fe368。重新构建 Windows x64 ZIP，并通过 Manager headless 对 Steam 1.1 缩减开场样本执行 95 次呈现、190 次取帧和两条键盘事件。显式指定 nullaudiodevice。标题与首段中文对白图像已核对，末帧哈希与 7d7ec7c 基线一致。未在这个新基线上重跑其他平台或验证 Steam 1.2。


## 0.6.16-shinki-2 跨平台候选

上游提交 efbf9a3，最近稳定标签 v0.6.16。维护范围为 Cargo/CMake 产物、平台依赖及 CoreKit 发布矩阵。VM、游戏判定、存档、输入顺序与时钟保持原样。GLES 在核心内部合成，向 Manager 提交 CPU 帧。未增加场景提交、内部渲染分辨率、分素材超分、字幕或替换接口。上表旧包测试不可替代此版验收。

Windows 使用独立 ANGLE 和 Media Foundation，Linux 使用 GLVND 和静态 FFmpeg，Android 保留 MediaCodec。macOS 和 iOS 尚缺适配的 EGL/GLES 及视频路径，OpenHarmony 缺对应媒体与工具链接入，Web 缺浏览器宿主和异步资源路径。未声明这些目标。候选仍需 Forgejo 构建、原版游戏开机和渲染验证。

Windows MSVC 已通过 17 项上游 VM 测试。原版 VM 与 runtime 静态库、适配器 core.cpp 均已编译。静态对照的 66 个 GL/EGL 调用均能在 x64 ANGLE 导出表找到。
