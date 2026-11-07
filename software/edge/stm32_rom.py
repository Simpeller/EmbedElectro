"""ST AN3155 USART ROM transport; STM32G474 PA9/PA10, 8E1 after 0x7f sync.

No application UART framing is used here. Not a target-board validation.
"""
from __future__ import annotations

import hashlib
import struct

ACK = b'\x79'
FLASH_BASE = 0x08000000
MAX_IMAGE = 512 * 1024  # STM32G474RET6, constrain signed image address window


def checksum(data: bytes) -> int:
    value = 0
    for byte in data:
        value ^= byte
    return value


class BootError(RuntimeError):
    pass


class Rom:
    def __init__(self, serial):
        self.serial = serial

    def exact(self, count: int) -> bytes:
        result = bytearray()
        while len(result) < count:
            data = self.serial.read(count - len(result))
            if not data:
                raise BootError('UART timeout or loss of link')
            result.extend(data)
        return bytes(result)

    def ack(self) -> None:
        if self.exact(1) != ACK:
            raise BootError('STM32 ROM NACK/unexpected response')

    def send(self, data: bytes) -> None:
        if self.serial.write(data) != len(data):
            raise BootError('UART short write')
        self.serial.flush()

    def sync(self) -> None:
        self.serial.reset_input_buffer()
        self.send(b'\x7f')  # parity-even configured by caller; ROM autobaud
        self.ack()

    def command(self, opcode: int) -> None:
        self.send(bytes((opcode, opcode ^ 0xff)))
        self.ack()

    def address(self, address: int) -> None:
        packet = struct.pack('>I', address)
        self.send(packet + bytes((checksum(packet),)))
        self.ack()

    def identity_and_commands(self) -> int:
        self.command(0x00)  # Get; N = number of bytes following minus one
        n = self.exact(1)[0]
        response = self.exact(n + 1)
        self.ack()
        if not {0x02, 0x11, 0x31, 0x44}.issubset(response[1:]):
            raise BootError('required ROM commands absent')
        self.command(0x02)
        n = self.exact(1)[0]
        if n != 1:
            raise BootError('invalid chip-ID response')
        chip = int.from_bytes(self.exact(2), 'big')
        self.ack()
        return chip

    def erase(self) -> None:
        self.command(0x44)
        self.send(b'\xff\xff\x00')  # Extended Erase special global mass erase
        self.ack()  # serial timeout must accommodate full erase

    def write(self, address: int, data: bytes) -> None:
        if not 1 <= len(data) <= 256 or len(data) % 8 or address % 8:
            raise ValueError('STM32G4 flash writes must be aligned and <=256 bytes')
        self.command(0x31)
        self.address(address)
        payload = bytes((len(data) - 1,)) + data
        self.send(payload + bytes((checksum(payload),)))
        self.ack()

    def read(self, address: int, length: int) -> bytes:
        if not 1 <= length <= 256:
            raise ValueError('read length must be 1..256')
        self.command(0x11)
        self.address(address)
        self.send(bytes((length - 1, (length - 1) ^ 0xff)))
        self.ack()
        return self.exact(length)

    def program_verified(self, image: bytes, expected_chip: int) -> None:
        if not image or len(image) > MAX_IMAGE:
            raise BootError('image outside flash address window')
        self.sync()
        chip = self.identity_and_commands()
        if chip != expected_chip:
            raise BootError(f'unexpected STM32 chip ID: {chip:#06x}')
        self.erase()
        padded = image + b'\xff' * ((-len(image)) % 8)
        for offset in range(0, len(padded), 256):
            self.write(FLASH_BASE + offset, padded[offset:offset + 256])
        digest = hashlib.sha256()
        for offset in range(0, len(image), 256):
            digest.update(self.read(FLASH_BASE + offset, min(256, len(image) - offset)))
        if digest.digest() != hashlib.sha256(image).digest():
            raise BootError('flash readback SHA-256 mismatch; do not start application')
