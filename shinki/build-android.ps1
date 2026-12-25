param([Parameter(Mandatory)][string]$Ndk)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:ANDROID_NDK_HOME = (Resolve-Path -LiteralPath $Ndk).Path
$bin = "$env:ANDROID_NDK_HOME/toolchains/llvm/prebuilt/windows-x86_64/bin"
Push-Location (Resolve-Path "$PSScriptRoot/..")
try {
    foreach ($triple in 'aarch64-linux-android','x86_64-linux-android') {
        $key = $triple.Replace('-','_')
        $cc = "$bin/$($triple)28-clang.cmd"
        Set-Item -Path "env:CARGO_TARGET_$($key.ToUpper())_LINKER" -Value $cc
        Set-Item -Path "env:CARGO_TARGET_$($key.ToUpper())_RUSTFLAGS" -Value '-Clink-arg=-Wl,-z,max-page-size=16384'
        Set-Item -Path "env:CC_$key" -Value $cc
        Set-Item -Path "env:AR_$key" -Value "$bin/llvm-ar.exe"
        python .shinki/core-ci.py --target $triple --mode standalone --out "build/$triple"
    }
} finally { Pop-Location }
