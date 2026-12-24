"""Build a local v2 consumer package from an explicit list, never from the game/cache."""

import hashlib, json, pathlib, zipfile, sys

root = pathlib.Path(__file__).resolve().parents[1]
targets = {
    "win": ("build/win", "x86_64-pc-windows-msvc", "dll"),
    "linux": ("build/linux", "x86_64-unknown-linux-gnu", "so"),
    "arm64-v8a": ("build/arm64-v8a", "aarch64-linux-android", "so"),
    "x86_64": ("build/x86_64", "x86_64-linux-android", "so"),
}
for platform in sys.argv[1:]:
    folder, target, ext = targets[platform]
    build = root / folder
    runtime = json.loads((root / ".shinki/runtime.json").read_text())
    runtime["target"] = target
    plugin = "shinki.emu.mahoyo"
    lib = ("" if platform == "win" else "lib") + "shinki_emu_mahoyo." + ext
    files = {
        lib: build / lib,
        "licenses/mahoyo/LICENSE": root / "LICENSE",
        "licenses/json/LICENSE": root / "build/vendor/json-LICENSE",
        "MODIFICATIONS.md": root / "MODIFICATIONS.md",
    }
    kit = root.parent / "CoreKit-gles"
    files["licenses/CoreKit/LICENSE-GPL-3.0"] = kit / "LICENSE-GPL-3.0"
    files["licenses/CoreKit/LICENSE-APACHE"] = kit / "LICENSE-APACHE"
    if platform == "win":
        for f in (
            "libEGL.dll",
            "libGLESv2.dll",
            "d3dcompiler_47.dll",
            "mahoyo_media.dll",
        ):
            files[f] = build / f
    else:
        files["libmahoyo_media.so"] = build / "libmahoyo_media.so"
    for loc in ("SC", "JP"):
        name = f"NotoSans{loc}-Variable.ttf"
        files[name] = kit / "Assets" / "Fonts" / name
        license = f"OFL-NotoSans{loc}.txt"
        files["licenses/fonts/" + license] = kit / "Assets" / "Fonts" / license
    manifest = dict(
        schema="shinki.emu.core_package.v2",
        plugin_id=plugin,
        version="0.2.0",
        abi="shinki.emu.native.c.v4",
        runtime=runtime,
        library=lib,
        files=[],
    )
    package = root / "build" / f"mahoyo-0.2.0-{platform}.zip"
    with zipfile.ZipFile(package, "w", zipfile.ZIP_DEFLATED, compresslevel=1) as z:
        for name, path in files.items():
            data = path.read_bytes()
            z.writestr(name, data)
            manifest["files"].append(
                dict(path=name, sha256=hashlib.sha256(data).hexdigest())
            )
        z.writestr("core.json", json.dumps(manifest, indent=2))
    print(package)
