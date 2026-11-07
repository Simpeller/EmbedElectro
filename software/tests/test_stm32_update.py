"""Host-only tests for signed package + STM32 ROM state machine (NOT board tests)."""
import base64
import hashlib
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).parents[1] / 'edge'))
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from stm32_rom import BootError, FLASH_BASE, MAX_IMAGE, Rom
from stm32_update import UpdateManager, validate


class FakeSerial:
    def __init__(self, drop_after=None, corrupt=False):
        self.memory = bytearray(b'\xff' * MAX_IMAGE)
        self.responses = bytearray()
        self.state = 'sync'
        self.address = 0
        self.drop_after = drop_after
        self.writes = 0
        self.corrupt = corrupt
        self.closed = False
        self.erase_count = 0

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.closed = True

    def flush(self):
        pass

    def reset_input_buffer(self):
        self.responses.clear()

    def read(self, count):
        if self.drop_after is not None and self.writes >= self.drop_after:
            return b''
        result = bytes(self.responses[:count]); del self.responses[:count]
        return result

    def write(self, data):
        self.writes += 1
        if self.drop_after is not None and self.writes >= self.drop_after:
            return len(data)
        if data == b'\x7f':
            self.responses += b'\x79'
            self.state = 'command'
        elif self.state == 'command' and len(data) == 2 and data[1] == data[0] ^ 255:
            self.op = data[0]
            self.responses += b'\x79'
            if self.op == 0:
                self.responses += bytes((5, 0x31, 0, 2, 0x11, 0x31, 0x44, 0x79))
            if self.op == 2:
                self.responses += bytes((1, 4, 0x69, 0x79))
            self.state = ('address' if self.op in (0x11, 0x31)
                          else 'data' if self.op == 0x44 else 'command')
        elif self.op == 0x44 and data == b'\xff\xff\x00':
            self.memory[:] = b'\xff' * MAX_IMAGE
            self.erase_count += 1
            self.responses += b'\x79'
            self.state = 'command'
        elif self.state == 'address':
            self.address = int.from_bytes(data[:4], 'big') - FLASH_BASE
            self.responses += b'\x79'
            self.state = 'data'
        elif self.op == 0x31:
            n = data[0] + 1
            self.memory[self.address:self.address + n] = data[1:1 + n]
            self.responses += b'\x79'
            self.state = 'command'
        elif self.op == 0x11:
            n = data[0] + 1
            self.responses += b'\x79'
            result = bytes(self.memory[self.address:self.address + n])
            self.responses += (b'\x00' + result[1:] if self.corrupt else result)
            self.state = 'command'
        else:
            raise AssertionError(f'unexpected ROM packet {data!r}')
        return len(data)


class Pins:
    def __init__(self):
        self.boot_active = False; self.reset_active = False; self.inhibited = False
    def boot(self, value): self.boot_active = value
    def reset(self, value): self.reset_active = value
    def inhibit(self): self.inhibited = True; self.reset(True)
    def select_cm4(self): pass


def signed(private, image=b'\x00' * 256, version=1):
    manifest = dict(target='STM32G474RET6', version=version, size=len(image), sha256=hashlib.sha256(image).hexdigest())
    payload = dict(manifest=manifest, image=base64.b64encode(image).decode('ascii'))
    canonical = json.dumps(payload, sort_keys=True, separators=(',', ':'), ensure_ascii=True).encode('ascii')
    payload['signature'] = base64.b64encode(private.sign(canonical)).decode('ascii')
    return json.dumps(payload).encode()


class UpdateTests(unittest.TestCase):
    def setUp(self):
        self.private = Ed25519PrivateKey.generate()
        self.public = self.private.public_key()
        self.root = tempfile.TemporaryDirectory()
        self.addCleanup(self.root.cleanup)
        self.pins = Pins()
        self.fake = FakeSerial()
        self.manager = UpdateManager(self.root.name, self.public, self.pins, lambda: self.fake)

    def test_signed_update_success(self):
        self.manager.stage(signed(self.private))
        with patch('stm32_update.time.sleep'):
            self.assertTrue(self.manager.recover())
        self.assertEqual(self.fake.erase_count, 1)
        self.assertFalse(self.pins.boot_active)
        self.assertTrue(self.pins.inhibited)
        self.assertEqual(self.manager._state(), {'version': 1, 'pending': False})

    def test_rejected_image_before_erase(self):
        tampered = json.loads(signed(self.private)); tampered['manifest']['sha256'] = '0' * 64
        with self.assertRaises(ValueError): self.manager.stage(json.dumps(tampered).encode())
        self.assertEqual(self.fake.erase_count, 0)
        with self.assertRaises(Exception): self.manager.stage(signed(Ed25519PrivateKey.generate()))
        self.assertEqual(self.fake.erase_count, 0)

    def test_bad_readback_and_retry(self):
        self.fake.corrupt = True
        self.manager.stage(signed(self.private, b'\xa5' * 256))
        with patch('stm32_update.time.sleep'):
            with self.assertRaises(BootError): self.manager.recover()
        self.assertTrue(self.pins.reset_active)
        self.assertTrue(self.pins.boot_active)
        self.assertTrue(self.manager._state()['pending'])
        self.fake.corrupt = False
        with patch('stm32_update.time.sleep'):
            self.assertTrue(self.manager.recover())
        self.assertEqual(self.fake.erase_count, 2)

    def test_uart_loss_and_power_restart(self):
        self.fake.drop_after = 7  # interrupt after erase, before completed programming
        self.manager.stage(signed(self.private, b'\x12' * 512))
        with patch('stm32_update.time.sleep'):
            with self.assertRaises(BootError): self.manager.recover()
        self.assertTrue(self.manager._state()['pending'])
        self.assertTrue(self.pins.reset_active)
        # Reconstruct the service after simulated power loss; load persisted signed package.
        new_pins = Pins(); new_serial = FakeSerial()
        restored = UpdateManager(self.root.name, self.public, new_pins, lambda: new_serial)
        with patch('stm32_update.time.sleep'):
            self.assertTrue(restored.recover())
        self.assertEqual(new_serial.erase_count, 1)
        self.assertTrue(new_pins.inhibited)

    def test_prevent_replay(self):
        self.manager.stage(signed(self.private))
        with patch('stm32_update.time.sleep'): self.manager.recover()
        with self.assertRaises(ValueError): self.manager.stage(signed(self.private))


if __name__ == '__main__': unittest.main()
