"""Generate verified nlohmann/json inputs for the independent build."""

from pathlib import Path
import hashlib
import urllib.request

root = Path(__file__).resolve().parents[1] / "build/vendor"
root.mkdir(parents=True, exist_ok=True)
for path, name, digest in [
    (
        "single_include/nlohmann/json.hpp",
        "json.hpp",
        "9bea4c8066ef4a1c206b2be5a36302f8926f7fdc6087af5d20b417d0cf103ea6",
    ),
    (
        "LICENSE.MIT",
        "json-LICENSE",
        "86b998c792894ccb911a1cb7994f7a9652894e7a094c0b5e45be2f553f45cf14",
    ),
]:
    output = root / name
    if output.exists():
        data = output.read_bytes()
    else:
        with urllib.request.urlopen(
            "https://raw.githubusercontent.com/nlohmann/json/v3.11.3/" + path,
            timeout=45,
        ) as source:
            data = source.read()
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError("Unexpected file digest for " + name)
    if not output.exists():
        output.write_bytes(data)
