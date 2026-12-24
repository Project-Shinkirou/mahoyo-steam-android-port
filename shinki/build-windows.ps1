# Local Windows x64 build. ANGLE is supplied by the developer, not fetched by CMake.
param([Parameter(Mandatory)][string]$AngleBin,
      [Parameter(Mandatory)][string]$GlInclude)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$angle = (Resolve-Path -LiteralPath $AngleBin).Path
$headers = (Resolve-Path -LiteralPath $GlInclude).Path
Push-Location (Resolve-Path "$PSScriptRoot/..")
try {
    python shinki/prepare.py
    cargo build --locked --manifest-path shinki/media/Cargo.toml --target-dir build/media
    $imports = (New-Item -ItemType Directory -Force build/angle).FullName
    Push-Location $imports
    try {
        foreach ($id in 'libEGL', 'libGLESv2') {
            gendef "$angle/$id.dll"
            dlltool -d "$id.def" -l "$id.a" -D "$id.dll"
        }
    } finally { Pop-Location }
    cmake -S shinki -B build/win -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ -DCMAKE_BUILD_TYPE=Release "-DMAHOYO_MEDIA=$PWD/build/media/debug/mahoyo_media.dll" "-DSHINKI_GL_INCLUDE=$headers" "-DSHINKI_EGL=$imports/libEGL.a" "-DSHINKI_GLES=$imports/libGLESv2.a"
    cmake --build build/win --target shinki_emu_mahoyo
    foreach ($name in 'libEGL.dll','libGLESv2.dll','d3dcompiler_47.dll') {
        Copy-Item -LiteralPath "$angle/$name" -Destination build/win/
    }
    Copy-Item -Path ../CoreKit-gles/Assets/Fonts/*.ttf -Destination build/win/
    python shinki/package.py win
    python shinki/check_packages.py
} finally { Pop-Location }
