param([Parameter(Mandatory)][string]$Ndk)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$ndkRoot = (Resolve-Path -LiteralPath $Ndk).Path
Push-Location (Resolve-Path "$PSScriptRoot/..")
try {
    python shinki/prepare.py
    $bin = "$ndkRoot/toolchains/llvm/prebuilt/windows-x86_64/bin"
    foreach ($abi in 'arm64-v8a','x86_64') {
        $triple = if ($abi -eq 'arm64-v8a') { 'aarch64-linux-android' } else { 'x86_64-linux-android' }
        $key = $triple.Replace('-','_')
        $cc = "$bin/$($triple)28-clang.cmd"
        Set-Item -Path "env:CARGO_TARGET_$($key.ToUpper())_LINKER" -Value $cc
        Set-Item -Path "env:CC_$key" -Value $cc
        Set-Item -Path "env:AR_$key" -Value "$bin/llvm-ar.exe"
        cargo build --locked --manifest-path shinki/media/Cargo.toml --target $triple --target-dir build/mobile
        cmake -S shinki -B "build/$abi" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DMAHOYO_MEDIA=$PWD/build/mobile/$triple/debug/libmahoyo_media.so" "-DCMAKE_TOOLCHAIN_FILE=$ndkRoot/build/cmake/android.toolchain.cmake" "-DANDROID_ABI=$abi" -DANDROID_PLATFORM=android-28
        cmake --build "build/$abi" --target shinki_emu_mahoyo
        python shinki/package.py $abi
    }
    python shinki/check_packages.py
} finally { Pop-Location }
