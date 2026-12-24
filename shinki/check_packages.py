"""Verify local v2 artifact names, manifests and file digests. No release or upload."""

from pathlib import Path
import json
import hashlib
import zipfile

root = Path(__file__).resolve().parents[1]
out = root / "build"
summary = {}
for p in sorted(out.glob("mahoyo-*.zip")):
    with zipfile.ZipFile(p) as z:
        m = json.loads(z.read("core.json"))
        assert m["schema"] == "shinki.emu.core_package.v2"
        assert m["abi"] == "shinki.emu.native.c.v4"
        assert m["plugin_id"] == "shinki.emu.mahoyo"
        assert m["runtime"]["implementations"] == [
            {"plugin_id": m["plugin_id"], "family_id": "hunex-gge"}
        ]
        names = [f["path"] for f in m["files"]]
        assert len(set(names)) == len(names)
        assert sorted(names + ["core.json"]) == sorted(z.namelist())
        assert m["library"] in names and m["library"].startswith(
            ("libshinki_emu_", "shinki_emu_")
        )
        assert not any(
            Path(name).suffix.lower()
            in (".hfa", ".chs", ".sud", ".whs", ".mp4", ".mzp", ".ctd")
            for name in names
        )
        for f in m["files"]:
            assert hashlib.sha256(z.read(f["path"])).hexdigest() == f["sha256"], f[
                "path"
            ]
        summary[p.name] = dict(
            sha256=hashlib.sha256(p.read_bytes()).hexdigest(),
            bytes=p.stat().st_size,
            target=m["runtime"]["target"],
        )
if not summary:
    raise RuntimeError("No packaged cores")
(out / "package-check.json").write_text(json.dumps(summary, indent=2) + "\n")
print(len(summary), "packages verified")
