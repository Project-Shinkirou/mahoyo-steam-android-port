use shinki_emu_build::{BuildAsset, CoreBuildManifest, write_core_build_manifest};
use std::{
    env,
    path::{Path, PathBuf},
    process::Command,
};

fn run(command: &mut Command) {
    assert!(
        command.status().expect("start CMake").success(),
        "{command:?} failed"
    );
}

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let target = env::var("TARGET")?;
    let android = target.ends_with("-linux-android");
    let windows = target == "x86_64-pc-windows-msvc";
    if !android {
        assert!(windows || target == "x86_64-unknown-linux-gnu");
        assert_eq!(
            env::var("HOST")?,
            target,
            "desktop builds require a native SDK host"
        );
    }
    let kit = PathBuf::from(env::var_os("MAHOYO_COREKIT").expect("CoreKit checkout required"));
    let out = PathBuf::from(env::var_os("OUT_DIR").unwrap()).join("native");
    for name in ["ANDROID_NDK_HOME", "MAHOYO_COREKIT"] {
        println!("cargo:rerun-if-env-changed={name}");
    }
    for path in [
        "runtime",
        "shinki",
        ".shinki/runtime.json",
        "android/app/src/main/java",
        "build/vendor/json.hpp",
    ] {
        println!("cargo:rerun-if-changed={path}");
    }
    println!("cargo:rerun-if-changed={}/Source/SDK/gles", kit.display());
    println!(
        "cargo:rerun-if-changed={}/Source/SDK/include",
        kit.display()
    );
    let mut configure = Command::new("cmake");
    configure
        .args(["-S", "shinki", "-B"])
        .arg(&out)
        .args([
            "-G",
            "Ninja",
            "-DCMAKE_BUILD_TYPE=Release",
            "-DMAHOYO_RUST_HOST=ON",
        ])
        .arg(format!("-DCOREKIT={}", kit.display()));
    let deps = PathBuf::from(env::var("CARGO_MANIFEST_DIR")?).join("build/vendor");
    if android {
        let abi = match target.as_str() {
            "aarch64-linux-android" => "arm64-v8a",
            "x86_64-linux-android" => "x86_64",
            _ => panic!("unsupported Android ABI"),
        };
        let ndk = PathBuf::from(env::var_os("ANDROID_NDK_HOME").expect("NDK required"));
        configure
            .args(["-DANDROID_PLATFORM=android-28", "-DANDROID_STL=c++_static"])
            .arg(format!("-DANDROID_ABI={abi}"))
            .arg(format!(
                "-DCMAKE_TOOLCHAIN_FILE={}",
                ndk.join("build/cmake/android.toolchain.cmake").display()
            ));
    } else if windows {
        let angle = deps.join("angle");
        let import = angle.join("av_libglesv2.lib");
        configure
            .args(["-DCMAKE_C_COMPILER=cl", "-DCMAKE_CXX_COMPILER=cl"])
            .arg(format!(
                "-DSHINKI_GL_INCLUDE={}",
                angle.join("Include").display()
            ))
            .arg(format!("-DSHINKI_EGL={}", import.display()))
            .arg(format!("-DSHINKI_GLES={}", import.display()));
        println!("cargo:rerun-if-changed={}", import.display());
    } else {
        configure.arg(format!(
            "-DMAHOYO_FFMPEG={}",
            deps.join("ffmpeg/include").display()
        ));
    }
    run(&mut configure);
    run(Command::new("cmake").arg("--build").arg(&out).args([
        "--target",
        "shinki_emu_mahoyo",
        "--parallel",
        "3",
    ]));
    for dir in ["", "upstream", "upstream/vm"] {
        println!("cargo:rustc-link-search=native={}", out.join(dir).display());
    }
    for archive in ["shinki_emu_mahoyo", "woh_runtime", "mahoyo_vm"] {
        println!("cargo:rustc-link-lib=static={archive}");
    }
    if windows {
        println!(
            "cargo:rustc-link-search=native={}",
            deps.join("angle").display()
        );
        for lib in [
            "av_libglesv2",
            "mfreadwrite",
            "mfplat",
            "mfuuid",
            "ole32",
            "uuid",
        ] {
            println!("cargo:rustc-link-lib={lib}");
        }
    } else if android {
        for lib in ["EGL", "GLESv3", "mediandk", "android", "log", "dl", "m"] {
            println!("cargo:rustc-link-lib={lib}");
        }
        for lib in ["c++_static", "c++abi", "unwind"] {
            println!("cargo:rustc-cdylib-link-arg=-l{lib}");
        }
        println!("cargo:rustc-cdylib-link-arg=-Wl,--no-undefined");
    } else {
        let dir = deps.join("ffmpeg/lib");
        println!("cargo:rerun-if-changed={}", dir.display());
        println!("cargo:rustc-link-search=native={}", dir.display());
        for lib in ["avformat", "avcodec", "swscale", "avutil"] {
            println!("cargo:rustc-link-lib=static={lib}");
        }
        for lib in ["EGL", "GLESv2", "stdc++", "m", "pthread", "dl"] {
            println!("cargo:rustc-link-lib={lib}");
        }
        println!("cargo:rustc-cdylib-link-arg=-Wl,--no-undefined");
    }
    let mut report = CoreBuildManifest::new("mahoyo-steam-android-port", "rust-cdylib")?;
    let asset = |path: &Path, dest: String| -> std::io::Result<BuildAsset> {
        Ok(BuildAsset {
            source: path.canonicalize()?,
            dest,
        })
    };
    for (path, dest) in [
        ("LICENSE", "licenses/mahoyo/LICENSE"),
        (
            "THIRD_PARTY_NOTICES.md",
            "licenses/mahoyo/THIRD_PARTY_NOTICES.md",
        ),
        ("MODIFICATIONS.md", "licenses/mahoyo/MODIFICATIONS.md"),
        ("build/vendor/json-LICENSE", "licenses/json/LICENSE"),
    ] {
        report.licenses.push(asset(Path::new(path), dest.into())?);
    }
    for name in ["LICENSE-GPL-3.0", "LICENSE-APACHE"] {
        report
            .licenses
            .push(asset(&kit.join(name), format!("licenses/CoreKit/{name}"))?);
    }
    if windows {
        for name in ["LICENSE", "headers-LICENSE"] {
            report.licenses.push(asset(
                &deps.join("angle").join(name),
                format!("licenses/ANGLE/{name}"),
            )?);
        }
    } else if !android {
        report.licenses.push(asset(
            &deps.join("ffmpeg/COPYING.LGPLv2.1"),
            "licenses/FFmpeg/COPYING.LGPLv2.1".into(),
        )?);
    }
    let fonts = kit.join("Assets/Fonts");
    for locale in ["SC", "JP"] {
        let font = format!("NotoSans{locale}-Variable.ttf");
        let ofl = format!("OFL-NotoSans{locale}.txt");
        report
            .resources
            .push(asset(&fonts.join(&font), format!("Resources/{font}"))?);
        report
            .licenses
            .push(asset(&fonts.join(&ofl), format!("licenses/fonts/{ofl}"))?);
    }
    write_core_build_manifest(&report)?;
    Ok(())
}
