import sys
import unittest
from binascii import crc_hqx
from pathlib import Path
from struct import pack

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "edge"))
from sweac_aux_events import AuxCaptureDispatch, decode_aux_event


def event_frame(port, event_id, destinations=5):
    body = b"\x01\x01\x15" + pack("<I", event_id)
    body += b"E\x01" + pack("<BBBQQ", port, 1, destinations, event_id, 106)
    return b"\xa5\x5a" + body + pack("<H", crc_hqx(body, 0xffff))


class AuxEventsTest(unittest.TestCase):
    def test_six_simultaneous_inputs_and_acknowledgements(self):
        captured = []
        log = []

        def capture(event):
            captured.append(event.port)
            return event.port != 6

        dispatch = AuxCaptureDispatch(frozenset(range(1, 7)), capture,
                                     lambda event, state: log.append((event.port, state)))
        for port in range(1, 7):
            frame = event_frame(port, port)
            self.assertEqual(decode_aux_event(frame).timestamp_ms, 106)
            self.assertTrue(dispatch.dispatch(frame))
            self.assertFalse(dispatch.dispatch(frame))
        self.assertEqual(captured, [1, 2, 3, 4, 5, 6])
        self.assertEqual(log[-1], (6, "capture_unconfirmed"))
        self.assertIn((5, "capture_acknowledged"), log)
        with self.assertRaises(ValueError):
            dispatch.dispatch(frame[:-1] + bytes([frame[-1] ^ 1]))

    def test_camera_requires_local_port_permission(self):
        dispatch = AuxCaptureDispatch(frozenset({1}), lambda _: self.fail("unexpected capture"),
                                     lambda *_: None)
        self.assertTrue(dispatch.dispatch(event_frame(2, 1)))
        self.assertTrue(dispatch.dispatch(event_frame(1, 2, destinations=4)))
