"""Build Android packages using the original VM and the locked Cargo producer."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def main():
    targets = ["aarch64-linux-android", "x86_64-linux-android"]
    if sys.argv[1:] == ["--inventory"]:
        if os.environ.get("GITHUB_EVENT_NAME") == "pull_request":
            targets = targets[:1]
        print("targets=" + json.dumps(targets))
        return
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--target", required=True, choices=targets)
    parser.add_argument("--mode", required=True, choices=["standalone"])
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    kit = Path(os.environ.get("MAHOYO_COREKIT", ROOT.parent / "corekit")).resolve()
    env = dict(os.environ, MAHOYO_COREKIT=str(kit))

    def run(*cmd, **kwargs):
        subprocess.run(cmd, cwd=ROOT, env=env, check=True, **kwargs)

    # Run the unchanged synthetic upstream VM tests on the host, not on the target.
    vm = out / ("vm-tests.exe" if os.name == "nt" else "vm-tests")
    run(os.environ.get("CXX_FOR_BUILD", "g++"), "-std=c++17", "-include", "algorithm",
        "tests/vm_tests.cpp", "runtime/vm/machine.cpp", "runtime/vm/machine_state.cpp", "-o", vm)
    run(vm)
    run(sys.executable, "shinki/prepare.py")
    messages = out / "cargo.jsonl"
    with messages.open("wb") as log:
        run("cargo", "build", "--locked", "--release", "--lib", "--target", args.target,
            "--message-format=json", stdout=log)
    # Select the actual Cargo cdylib, never a stale file from a prior build.
    libraries = []
    with messages.open(encoding="utf-8") as log:
        for line in log:
            event = json.loads(line)
            if (event["reason"] == "compiler-artifact"
                    and event["target"]["name"] == "shinki_emu_mahoyo"
                    and "cdylib" in event["target"]["crate_types"]):
                libraries.extend(path for path in event["filenames"] if path.endswith(".so"))
    library, = libraries
    host = "windows-x86_64" if os.name == "nt" else "linux-x86_64"
    tools = Path(env["ANDROID_NDK_HOME"]) / "toolchains/llvm/prebuilt" / host / "bin"
    nm = tools / ("llvm-nm.exe" if os.name == "nt" else "llvm-nm")
    symbols = subprocess.check_output([nm, "-D", "--defined-only", library], text=True)
    if not any(line.endswith(" T shinki_emu_query") for line in symbols.splitlines()):
        raise ValueError("missing native CoreKit query export")


if __name__ == "__main__":
    main()
