"""Verify the D04 display version and generated package manifest without building binaries."""
from pathlib import Path
import re
import sys
import tempfile

sys.path.insert(0, "ihu")
import manifest

config = manifest.read_conf("app.conf")
assert config["VersionName"] == "Lysview Dual 2.0.2-D04"
assert config["VersionTag"] == "2.0.2-D04"
assert config["PackageID"] == "0x000000B9"
assert config["Version"] == "15"

with tempfile.TemporaryDirectory() as folder:
    output = Path(folder) / "ManifestFile.ini"
    manifest.write_manifest(config, str(output))
    text = output.read_bytes().decode("utf-16")
    assert re.search(r'^ApplicationVersion\s*=\s*15$', text, re.M)
    assert re.search(r'^BuildVersion = "vLysview Dual 2\.0\.2-D04"$', text, re.M)

print("PASS: D04 display version and generated manifest identity")
