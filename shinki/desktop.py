"""Acquire pinned desktop inputs. Only the redistributable x64 ANGLE DLL is staged."""
import hashlib
from pathlib import Path
import re
import shutil
import subprocess
import tarfile
import urllib.request
import zipfile

VENDOR = Path(__file__).resolve().parents[1] / "build/vendor"


def download(name, url, sha):
    VENDOR.mkdir(exist_ok=True, parents=True)
    path = VENDOR / name
    if not path.exists():
        with urllib.request.urlopen(url, timeout=120) as response:
            data = response.read()
        if hashlib.sha256(data).hexdigest() != sha:
            raise ValueError(f"Unexpected digest for {name}")
        path.write_bytes(data)
    if hashlib.sha256(path.read_bytes()).hexdigest() != sha:
        raise ValueError(f"Unexpected digest for {name}")
    return path


def angle():
    version = "2.1.27548.20260419"
    package = "avalonia.angle.windows.natives"
    dll = download("angle.zip",
        f"https://api.nuget.org/v3-flatcontainer/{package}/{version}/{package}.{version}.nupkg",
        "76d67901097e9173d155efc4c2b7d2c8e3122f2c2e0415028eb0c88478a386f9")
    headers = download("angle-headers.zip",
        "https://api.nuget.org/v3-flatcontainer/angle.windowsstore/2.1.14/angle.windowsstore.2.1.14.nupkg",
        "566f78d4fab2086e694dc8f1edcdb498ee549dade8a198ca95246cfdd0632e98")
    out = VENDOR / "angle"
    out.mkdir(exist_ok=True)
    with zipfile.ZipFile(headers) as archive:
        for name in archive.namelist():
            if name.startswith("Include/") and name.endswith(".h"):
                archive.extract(name, out)
        (out / "headers-LICENSE").write_bytes(archive.read("LICENSE"))
    image = out / "av_libglesv2.dll"
    with zipfile.ZipFile(dll) as archive:
        image.write_bytes(archive.read("runtimes/win-x64/native/" + image.name))
        (out / "LICENSE").write_bytes(archive.read("LICENSE"))
    exports = subprocess.check_output(["dumpbin", "/nologo", "/exports", image], text=True)
    names = re.findall(r"^\s+\d+\s+[0-9A-F]+\s+[0-9A-F]+\s+((?:gl|EGL_)\w+)\s*$",
                       exports, re.MULTILINE)
    if not {"glDrawArrays", "EGL_Initialize"}.issubset(names):
        raise ValueError("Expected ANGLE entry points missing")
    (out / "angle.def").write_text("LIBRARY " + image.name + "\nEXPORTS\n" + "\n".join(names) + "\n")
    subprocess.run(["lib.exe", "/nologo", "/machine:x64", "/def:angle.def",
                    "/out:av_libglesv2.lib"], cwd=out, check=True)
    return image


def ffmpeg():
    source = download("ffmpeg.tar.xz", "https://ffmpeg.org/releases/ffmpeg-7.1.3.tar.xz",
                      "f0bf043299db9e3caacb435a712fc541fbb07df613c4b893e8b77e67baf3adbe")
    dest = VENDOR / "ffmpeg"
    src = VENDOR / "ffmpeg-7.1.3"
    with tarfile.open(source) as archive:
        archive.extractall(VENDOR, filter="data")
    subprocess.run(["./configure", f"--prefix={dest}", "--disable-shared", "--enable-static",
                    "--enable-pic", "--disable-autodetect", "--disable-network", "--disable-doc",
                    "--disable-programs", "--disable-avdevice", "--disable-avfilter",
                    "--disable-swresample", "--disable-everything", "--enable-protocol=file",
                    "--enable-demuxer=mov,asf,avi,mpegps,mpegts,matroska",
                    "--enable-decoder=h264,mpeg4,mpeg2video,wmv3,vc1,vp9",
                    "--enable-parser=h264,mpeg4video,mpegvideo,vc1,vp9"], cwd=src, check=True)
    subprocess.run(["make", "-j3", "install"], cwd=src, check=True)
    shutil.copyfile(src / "COPYING.LGPLv2.1", dest / "COPYING.LGPLv2.1")
