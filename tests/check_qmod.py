"""Run with python tests/check_qmod.py after qpm2 qmod zip."""
import json
from pathlib import Path
from zipfile import ZipFile

root = Path(__file__).resolve().parents[1]
config = json.loads((root / "qpm2.json").read_text())
lock = json.loads((root / "qpm2.shared.json").read_text())
game = lock["restoredDependencies"]["bs-cordl"]["restoredEnv"]

with ZipFile(root / config["qmod"]["output"]) as archive:
    assert archive.testzip() is None
    manifest = json.loads(archive.read("mod.json"))
    assert manifest["name"] == "BeatCam"
    assert manifest["id"] == config["id"]
    assert manifest["version"] == config["version"]
    assert manifest["packageId"] == game["QMOD_GAME_ID"]
    assert manifest["packageVersion"] == game["QMOD_GAME_VERSION"]
    assert manifest["modloader"] == "Scotland2"
    assert manifest["lateModFiles"] == ["libbeatcam.so"]
    assert "libVirtualCameraSystem.so" in manifest["libraryFiles"]
    for name in ("libbeatcam.so", "libVirtualCameraSystem.so"):
        binary = archive.read(name)
        assert binary == (root / "build" / name).read_bytes(), f"Stale {name}"
        assert binary[:6] == b"\x7fELF\x02\x01" and binary[18:20] == b"\xb7\x00", name
    print("Verified BeatCam QMOD for", manifest["packageVersion"])
