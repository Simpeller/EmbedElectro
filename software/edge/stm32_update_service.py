"""Mutual-TLS local CM4 update endpoint; no cloud identity service is implied."""
import argparse
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
import ssl

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey
from stm32_update import UpdateManager
from stm32_rom import BootError, MAX_IMAGE


class BoardGpio:
    """libgpiod v1 GPIO22->BOOT0 gate, GPIO23->NRST open-drain transistor.

    Assumes verified PCB hardware; failure to acquire GPIO prevents service start.
    """
    def __init__(self, chip='/dev/gpiochip0'):
        import gpiod
        self.chip = gpiod.Chip(chip)
        self.boot_line = self.chip.get_line(22)
        self.reset_line = self.chip.get_line(23)
        self.boot_line.request(consumer='sweac-stm32-boot', type=gpiod.LINE_REQ_DIR_OUT, default_vals=[0])
        self.reset_line.request(consumer='sweac-stm32-reset', type=gpiod.LINE_REQ_DIR_OUT, default_vals=[0])

    def boot(self, active):
        self.boot_line.set_value(int(active))

    def reset(self, active):
        self.reset_line.set_value(int(active))

    def inhibit(self):
        # On this uncommissioned board MCU interlocks always inhibit loads.
        # NRST forces all default-OFF hardware gates off even if Linux stops.
        self.reset(True)

    def select_cm4(self):
        # No software bypass: plugged service harness must force SERVICE_ID low
        # and take priority in the passive UART mux.
        pass


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--key', required=True, help='provisioned Ed25519 PUBLIC key file, raw 32 bytes')
    ap.add_argument('--tls-cert', required=True)
    ap.add_argument('--tls-key', required=True)
    ap.add_argument('--client-ca', required=True)
    ap.add_argument('--serial', default='/dev/serial0')
    ap.add_argument('--state-dir', default='/var/lib/sweac-stm32-update')
    ap.add_argument('--listen', default='0.0.0.0')
    ap.add_argument('--port', type=int, default=8443)
    opts = ap.parse_args()
    from serial import Serial
    key = Ed25519PublicKey.from_public_bytes(Path(opts.key).read_bytes())
    gpio = BoardGpio()
    manager = UpdateManager(opts.state_dir, key, gpio,
                            lambda: Serial(opts.serial, baudrate=115200, parity='E', bytesize=8,
                                           stopbits=1, timeout=2, write_timeout=2))
    try:
        manager.recover()  # pending persisted package: retry entire mass-erase/write/readback
    except Exception as exc:
        print('recovery failed, keeping reset asserted:', repr(exc), flush=True)

    class Handler(BaseHTTPRequestHandler):
        def do_POST(self):
            if self.path not in ('/v1/stm32/update', '/v1/stm32/retry'):
                self.send_error(404)
                return
            try:
                if self.path.endswith('retry'):
                    if self.headers.get('Content-Length', '0') != '0':
                        raise ValueError('retry has no body')
                else:
                    length = int(self.headers['Content-Length'])
                    if not 1 <= length <= 2 * MAX_IMAGE:
                        raise ValueError('package too large')
                    data = self.rfile.read(length)
                    if len(data) != length:
                        raise ValueError('truncated package')
                    manager.stage(data)
                manager.recover()
                self.send_response(200)
                self.end_headers()
                self.wfile.write(b'verified image written; commissioning still inhibited\n')
            except (ValueError, BootError, ssl.SSLError) as exc:
                self.send_error(400, str(exc))
            except Exception as exc:
                self.send_error(503, 'update failed; board stays in reset/ROM recovery')
                print('update failure:', repr(exc), flush=True)

    context = ssl.create_default_context(ssl.Purpose.CLIENT_AUTH)
    context.load_cert_chain(opts.tls_cert, opts.tls_key)
    context.load_verify_locations(cafile=opts.client_ca)
    context.verify_mode = ssl.CERT_REQUIRED
    with HTTPServer((opts.listen, opts.port), Handler) as server:
        server.socket = context.wrap_socket(server.socket, server_side=True)
        server.serve_forever()


if __name__ == '__main__':
    main()
