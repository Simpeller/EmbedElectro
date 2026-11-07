"""SW-EAC SBC-side *local analytics* foundation. Does not control SSRs.

No cloud issuer, MCU serial driver, secure-key provisioner or production OTA backend
is delivered here. Live commands must remain DISABLED until those are built and
validated on the actual PCB; this module can emit only advisory results.
"""
from collections import deque
from dataclasses import dataclass
from hashlib import sha256
import hmac
import json
import math
import os
import shutil
import struct
import sys
import tempfile
from pathlib import Path
from typing import Deque


@dataclass(frozen=True)
class Reading:
    timestamp_ms: int
    turbidity_ntu: float
    conductivity_us_cm: float
    temperature_c: float


class AnomalyEngine:
    """Baseline trends/outliers, not a trained ML model or safety interlock."""

    def __init__(self, max_age_ms: int = 1000) -> None:
        self.history: Deque[Reading] = deque(maxlen=32)
        self.max_age_ms = max_age_ms

    def observe(self, reading: Reading, now_ms: int) -> dict:
        reasons: list[str] = []
        values = (reading.turbidity_ntu, reading.conductivity_us_cm,
                  reading.temperature_c)
        if any(not math.isfinite(v) for v in values):
            return {"safe_for_decisions": False, "advice": ["nonfinite_sensor"]}
        if reading.timestamp_ms < 0 or now_ms < 0 or reading.timestamp_ms > now_ms or now_ms - reading.timestamp_ms > self.max_age_ms:
            return {"safe_for_decisions": False, "advice": ["stale_sensor"]}
        if self.history and reading.timestamp_ms <= self.history[-1].timestamp_ms:
            return {"safe_for_decisions": False, "advice": ["nonmonotonic_sample"]}
        # Provisional probe operating domains, not user-approved site setpoints.
        if not 0 <= values[0] <= 400:
            reasons.append("turbidity_out_of_probe_range")
        if not 5 <= values[1] <= 200_000:
            reasons.append("conductivity_out_of_probe_range")
        # Atlas conductivity probe specifies 0..100 C; the turbidity probe's
        # published operating environment ends at 50 C. Use their overlap.
        if not 0 <= values[2] <= 50:
            reasons.append("temperature_out_of_probe_range")
        if len(self.history) >= 8:
            previous = [r.turbidity_ntu for r in self.history]
            avg = sum(previous) / len(previous)
            variance = sum((x - avg) ** 2 for x in previous) / len(previous)
            if abs(values[0] - avg) > max(5.0, 5.0 * math.sqrt(variance)):
                reasons.append("turbidity_outlier")
            if (self.history[-1].timestamp_ms - self.history[0].timestamp_ms > 0 and
                    previous[-1] - previous[0] > 20):
                reasons.append("rising_turbidity_trend")
        self.history.append(reading)
        return {"safe_for_decisions": not reasons, "advice": reasons,
                "sample_count": len(self.history)}


def prototype_grant_mac(key: bytes, boot_nonce: bytes, seq: int,
                        lease_ms: int, mask: int) -> bytes:
    """Compatibility fixture for portable C policy engine; NOT a token issuer.

    Security review must replace this prototype shared-key authorization with a
    provisioned issuer/Microcontroller trust anchor before field deployment.
    """
    if (len(key) != 32 or len(boot_nonce) != 16 or boot_nonce == bytes(16)
            or not 0 <= seq < 2**32 or not 0 < lease_ms <= 500
            or not 0 <= mask <= 31):
        raise ValueError("invalid grant parameters")
    body = b"\x01" + boot_nonce + struct.pack(">IHB", seq, lease_ms, mask)
    return hmac.new(key, body, sha256).digest()


def run_advisory_stream(source, log) -> None:
    engine = AnomalyEngine()
    for line in source:
        try:
            payload = json.loads(line)
            reading = Reading(**payload["reading"])
            now_ms = int(payload["now_ms"])
            analysis = engine.observe(reading, now_ms)
            report = {"reading": payload["reading"] if all(math.isfinite(v) for v in
                      (reading.turbidity_ntu, reading.conductivity_us_cm,
                       reading.temperature_c)) else None,
                      "analysis": analysis,
                      "output_mask": 0, "actuation_enabled": False}
        except (KeyError, TypeError, ValueError, json.JSONDecodeError) as exc:
            report = {"error": str(exc), "output_mask": 0,
                      "actuation_enabled": False}
        text = json.dumps(report, separators=(",", ":"), allow_nan=False)
        print(text, file=log, flush=True)


# ---------------------------------------------------------------------------
# Trained-model upload port (CM4 side).
#
# Transport: the CM4 Gigabit Ethernet port, J9 RJ45 (TRJG0926HENL) — SSH/SCP
# only, no new board connector. Example from the training workstation:
#   scp model.tflite model.json sweac@<cm4-ip>:/var/lib/sweac/incoming/
#   ssh sweac@<cm4-ip> python3 /opt/sweac/sweac_edge.py install-model \
#       /var/lib/sweac/incoming/model.tflite /var/lib/sweac/incoming/model.json
# model.json: {"name": str, "version": str, "sha256": "<64 hex>",
#              "format": "tflite"|"onnx", "inputs": [...], "outputs": [...]}
# A model is ADVISORY ONLY: it never writes an SSR output or MCU grant.
# ---------------------------------------------------------------------------
MODEL_FORMATS = {"tflite", "onnx"}
MAX_MODEL_BYTES = 256 * 1024 * 1024


def _file_sha256(path: Path) -> str:
    digest = sha256()
    with open(path, "rb") as fh:
        for block in iter(lambda: fh.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def validate_model_manifest(manifest: dict) -> dict:
    for key in ("name", "version", "sha256", "format"):
        if not isinstance(manifest.get(key), str) or not manifest[key]:
            raise ValueError(f"manifest field '{key}' missing")
    if manifest["format"] not in MODEL_FORMATS:
        raise ValueError("unsupported model format")
    digest = manifest["sha256"].lower()
    if len(digest) != 64 or any(c not in "0123456789abcdef" for c in digest):
        raise ValueError("manifest sha256 must be 64 hex characters")
    for part in (manifest["name"], manifest["version"]):
        if "/" in part or "\\" in part or part in (".", ".."):
            raise ValueError("name/version must be plain identifiers")
    return {**manifest, "sha256": digest}


def install_model(model_file, manifest_file, models_dir) -> Path:
    """Verify and atomically install an uploaded model.

    The model is copied to a staging directory, its SHA-256 is checked
    against the manifest, then 'current' is switched with an atomic rename.
    The previous 'current' becomes 'previous' for rollback. Any failure
    leaves the active model untouched.
    """
    model_file, manifest_file, models_dir = (Path(model_file), Path(manifest_file),
                                             Path(models_dir))
    manifest = validate_model_manifest(json.loads(manifest_file.read_text()))
    size = model_file.stat().st_size
    if not 0 < size <= MAX_MODEL_BYTES:
        raise ValueError("model size out of range")
    models_dir.mkdir(parents=True, exist_ok=True)
    stage = Path(tempfile.mkdtemp(prefix=".stage-", dir=models_dir))
    try:
        target = stage / f"model.{manifest['format']}"
        shutil.copyfile(model_file, target)
        if _file_sha256(target) != manifest["sha256"]:
            raise ValueError("model sha256 does not match manifest")
        (stage / "model.json").write_text(json.dumps(manifest, indent=2))
        release = models_dir / f"{manifest['name']}-{manifest['version']}"
        if release.exists():
            raise ValueError("this model version is already installed")
        os.rename(stage, release)
    except BaseException:
        shutil.rmtree(stage, ignore_errors=True)
        raise
    current = models_dir / "current"
    previous = models_dir / "previous"
    old = os.readlink(current) if current.is_symlink() else None
    link_tmp = models_dir / ".current.tmp"
    if link_tmp.is_symlink() or link_tmp.exists():
        link_tmp.unlink()
    os.symlink(release.name, link_tmp)
    os.replace(link_tmp, current)
    if old:
        prev_tmp = models_dir / ".previous.tmp"
        if prev_tmp.is_symlink() or prev_tmp.exists():
            prev_tmp.unlink()
        os.symlink(old, prev_tmp)
        os.replace(prev_tmp, previous)
    return release


def rollback_model(models_dir) -> Path:
    models_dir = Path(models_dir)
    current, previous = models_dir / "current", models_dir / "previous"
    if not previous.is_symlink():
        raise ValueError("no previous model to roll back to")
    old_current = os.readlink(current) if current.is_symlink() else None
    target = os.readlink(previous)
    tmp = models_dir / ".current.tmp"
    if tmp.is_symlink() or tmp.exists():
        tmp.unlink()
    os.symlink(target, tmp)
    os.replace(tmp, current)
    if old_current:
        tmp = models_dir / ".previous.tmp"
        if tmp.is_symlink() or tmp.exists():
            tmp.unlink()
        os.symlink(old_current, tmp)
        os.replace(tmp, previous)
    return models_dir / target


if __name__ == "__main__":
    models_root = os.environ.get("SWEAC_MODELS_DIR", "/var/lib/sweac/models")
    if len(sys.argv) == 4 and sys.argv[1] == "install-model":
        print(install_model(sys.argv[2], sys.argv[3], models_root))
        sys.exit(0)
    if len(sys.argv) == 2 and sys.argv[1] == "rollback-model":
        print(rollback_model(models_root))
        sys.exit(0)
    # Input JSON line: {"now_ms": 1, "reading": {"timestamp_ms":1,
    # "turbidity_ntu":1, "conductivity_us_cm":200, "temperature_c":20}}
    # Errors and anomalies are logged; this process NEVER writes an SSR output.
    run_advisory_stream(sys.stdin, sys.stdout)
