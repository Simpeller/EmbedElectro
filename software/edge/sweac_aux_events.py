"""CM4 AUX event decoder and callback dispatch for one complete telemetry frame."""
from binascii import crc_hqx
from collections.abc import Callable
from dataclasses import dataclass
from struct import unpack_from


@dataclass(frozen=True)
class AuxEvent:
    sequence: int
    port: int
    edge: int
    destinations: int
    event_id: int
    timestamp_ms: int


def decode_aux_event(frame: bytes) -> AuxEvent:
    if len(frame) != 32 or frame[:5] != b"\xa5\x5a\x01\x01\x15":
        raise ValueError("invalid AUX telemetry envelope")
    if crc_hqx(frame[2:-2], 0xffff) != int.from_bytes(frame[-2:], "little"):
        raise ValueError("invalid AUX telemetry CRC")
    if frame[9:11] != b"E\x01":
        raise ValueError("invalid AUX event schema")
    port, edge, destinations, event_id, timestamp_ms = unpack_from("<BBBQQ", frame, 11)
    if (not 1 <= port <= 6 or edge not in (1, 2) or not destinations & 4
            or destinations & ~7 or not event_id):
        raise ValueError("invalid AUX event payload")
    return AuxEvent(int.from_bytes(frame[5:9], "little"), port, edge,
                    destinations, event_id, timestamp_ms)


class AuxCaptureDispatch:
    """Dispatch an edge using a local CM4 allowlist.

    Supply a fresh instance when the commissioned link starts a new STM32
    session. Capture returns True only when the camera confirms acquisition.
    This interface never dispatches an STM32 output request.
    """

    def __init__(self, camera_ports: frozenset[int],
                 capture: Callable[[AuxEvent], bool],
                 log: Callable[[AuxEvent, str], None]) -> None:
        if not camera_ports <= frozenset(range(1, 7)):
            raise ValueError("invalid camera port")
        self._camera_ports = camera_ports
        self._capture = capture
        self._log = log
        self._last_event_id = 0

    def dispatch(self, frame: bytes) -> bool:
        event = decode_aux_event(frame)
        if event.event_id <= self._last_event_id:
            return False
        self._last_event_id = event.event_id
        self._log(event, "input_detected")
        if event.port not in self._camera_ports or not event.destinations & 1:
            return True
        self._log(event, "capture_requested")
        try:
            acknowledged = self._capture(event)
        except Exception:
            self._log(event, "capture_failed")
            raise
        self._log(event, "capture_acknowledged" if acknowledged else "capture_unconfirmed")
        return True
