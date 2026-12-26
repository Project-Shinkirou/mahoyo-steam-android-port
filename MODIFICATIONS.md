# Local integration notes

Upstream david419kr/mahoyo-steam-android-port at efbf9a3f7fa74abbc8e47c686d0397bcd49fe368 (MIT). Initial validation used v0.6.16 (7d7ec7c).
The standalone build links the original woh_runtime and mahoyo_vm sources without editing them. The producer translates Steam files to their input layout, uses the original shaders from SceneRenderer and NoiseSpecial, and maps snapshots to CoreKit OpenGL ES, media and input. Android app code remains upstream. Platform data mappings follow SteamMetadata and SteamResources. CoreKit SDK dc28addb5802cf48f99a1b5345bc10c70a90a5bb is GPL-3.0-only for the Rust SDK. nlohmann/json 3.11.3 is MIT. Windows test bundles use locally installed Android Emulator ANGLE and D3D components. Local testing only. Do not distribute these bundles. No original game content included.

The candidate 0.6.16-shinki-2 uses the closest stable upstream tag v0.6.16
(7d7ec7c0f11e0f2f6a7c6244778379d753c7c2a9), an ancestor of efbf9a3.
The upstream Android versionName at that commit is 0.6.17. There is no
corresponding stable tag in its ancestry. The earlier 0.6.17-shinki-1
release remains unchanged. CoreKit retains the branch-derived package
identifier and the exact adapter and upstream commits.

The locked producer links the original VM and runtime with mahoyo-media.
Windows release inputs come from Avalonia.Angle.Windows.Natives
2.1.27548.20260419 (x64 only) and ANGLE.WindowsStore 2.1.14 (headers only).
Their license notices accompany the package. The Windows SDK provides
Media Foundation and the OS supplies D3D. No emulator binaries are used.

Linux uses the distribution GLVND EGL/GLES dispatch libraries. FFmpeg 7.1.3
is built from https://ffmpeg.org/releases/ffmpeg-7.1.3.tar.xz as static PIC
libraries under LGPL-2.1-or-later. The archive checksum, enabled decoders
and reproducible configure options are in shinki/desktop.py. Provide the
corresponding source including these build scripts with binary distribution.
