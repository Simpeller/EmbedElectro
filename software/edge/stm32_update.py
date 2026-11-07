"""Signed staged STM32G474 updater. No network command can authorize actuator operation."""
from __future__ import annotations

import base64
import hashlib
import json
import os
from pathlib import Path
import tempfile
import time

from stm32_rom import BootError, MAX_IMAGE, Rom

CHIP_ID = 0x469
TARGET = 'STM32G474RET6'


def _sync_directory(path: Path):
    fd = os.open(str(path), os.O_RDONLY)
    try:
        os.fsync(fd)
    finally:
        os.close(fd)


def atomic(path: Path, data: bytes):
    path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    fd, tmp = tempfile.mkstemp(dir=path.parent)
    try:
        with os.fdopen(fd, 'wb') as stream:
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        os.chmod(tmp, 0o600)
        os.replace(tmp, path)
        _sync_directory(path.parent)
    finally:
        if os.path.exists(tmp):
            os.unlink(tmp)


def validate(package: bytes, public_key, last_version: int = 0):
    """Canonical JSON signed with Ed25519; binary carried as strict base64.

    Signature covers target, version, sha256, size and image (no unsigned metadata).
    Signing key is provisioned by operator; NEVER generated or embedded here.
    """
    if len(package) > 2 * MAX_IMAGE:
        raise ValueError('oversize upload')
    doc = json.loads(package)
    if not isinstance(doc, dict) or set(doc) != {'manifest', 'image', 'signature'}:
        raise ValueError('invalid package shape')
    manifest = doc['manifest']
    if (not isinstance(manifest, dict) or set(manifest) !=
            {'target', 'version', 'size', 'sha256'}):
        raise ValueError('invalid signed manifest')
    if manifest['target'] != TARGET or type(manifest['version']) is not int or manifest['version'] <= last_version:
        raise ValueError('wrong target or rollback version')
    try:
        image = base64.b64decode(doc['image'], validate=True)
        signature = base64.b64decode(doc['signature'], validate=True)
    except (ValueError, TypeError) as exc:
        raise ValueError('invalid encoding') from exc
    if not image or len(image) > MAX_IMAGE or type(manifest['size']) is not int or manifest['size'] != len(image):
        raise ValueError('invalid image length')
    if manifest['sha256'] != hashlib.sha256(image).hexdigest():
        raise ValueError('invalid image hash')
    canonical = json.dumps({'manifest': manifest, 'image': doc['image']}, sort_keys=True, separators=(',', ':'), ensure_ascii=True).encode('ascii')
    public_key.verify(signature, canonical)  # cryptography Ed25519, raises on forged signature
    return manifest, image


class UpdateManager:
    """gpio interface: boot(bool), reset(bool), select_cm4(), inhibit().

    boot(True) drives BOOT0 high. reset(True) drives NRST low. inhibit()
    forces all local permission outputs off; physical gates must fail off at reset.
    """
    def __init__(self, state_dir, key, gpio, serial_factory):
        self.dir = Path(state_dir)
        self.key = key
        self.gpio = gpio
        self.serial_factory = serial_factory

    def _state(self):
        path = self.dir / 'state.json'
        return json.loads(path.read_text()) if path.exists() else {'version': 0, 'pending': False}

    def stage(self, package: bytes):
        state = self._state()
        if state.get('pending'):
            raise BootError('pending update must be recovered first')
        manifest, _ = validate(package, self.key, state['version'])
        atomic(self.dir / 'pending.json', package)
        atomic(self.dir / 'state.json', json.dumps({'version': state['version'], 'pending': True}).encode())
        return manifest

    def recover(self):
        state = self._state()
        if not state.get('pending'):
            return False
        self.gpio.inhibit()
        package = (self.dir / 'pending.json').read_bytes()
        manifest, image = validate(package, self.key, state['version'])
        self.gpio.select_cm4()  # physical service ID has priority over CM4
        self.gpio.boot(True)
        self.gpio.reset(True)
        try:
            time.sleep(0.05)
            self.gpio.reset(False)
            time.sleep(0.12)
            with self.serial_factory() as serial:
                Rom(serial).program_verified(image, CHIP_ID)
            # Readback succeeded; commit version BEFORE releasing reset into user flash.
            atomic(self.dir / 'state.json', json.dumps({'version': manifest['version'], 'pending': False}).encode())
            self.gpio.reset(True)
            self.gpio.boot(False)
            time.sleep(0.05)
            self.gpio.reset(False)
            return True
        except Exception:
            self.gpio.reset(True)
            self.gpio.boot(True)  # retain ROM recovery, not partially written user flash
            raise
        # No automatic permission grant. MCU commissioning remains inhibited.
