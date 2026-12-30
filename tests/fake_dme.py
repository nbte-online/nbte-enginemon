"""A strict stand-in for the car's gateway and engine unit, for the engine log's tests and the emulator.

It answers only 22 with one identifier it knows and the fault list 19 02 0C, refuses an unknown identifier with
7F 22 31 and any other service with 7F xx 11, and remembers every request, so a test can prove that nothing else
was sent. Run on its own for the
emulator: python3 tests/fake_dme.py [--port 6801] [--unit mevd17|mg1]
"""
import argparse
import math
import socket
import struct
import threading
import time

UNITS = {k: bytes.fromhex(v) for k, v in {"bx8": "0F1D22", "mevd17": "0F17F0", "mg1": "0F2424", "msd": "0F13E0",
                                     "diesel": "0F17B0", "other": "0F28E0", "unknown": "0FFFF0"}.items()}


def values(unit, t):
    """{did: bytes} at second t: a warm engine at idle whose eccentric angle slowly drifts from its target.
    The numbers are the same in every unit, the identifiers and scales are the unit's own."""
    u16, s16 = (lambda v: struct.pack(">H", round(v))), (lambda v: struct.pack(">h", round(v)))
    wave = math.sin(t / 3)
    rpm = 700 + 8 * wave
    if unit == "diesel":
        return {0x427F: u16(rpm * 65535 / 6000), 0x4232: u16(0), 0x4F7A: b"\0", 0x428D: u16((14.21 - 6) * 4000),
                0x461B: u16(19200), 0x4517: u16(19800), 0x4B5E: u16(1450 + 20 * wave)}
    if unit == "msd":
        return {0x4807: u16(rpm), 0x480B: b"\0", 0x5881: b"\0", 0x460B: u16((14.21 - 6) * 4000), 0x4300: b"\xbb",
                0x4402: s16(980), 0x4A7A: u16(48 * 655.36), 0x4A7B: u16(51 * 655.36), 0x4808: u16(700), 0x4510: b"\x64"}
    mg1 = unit == "mg1"
    deg = 64 if mg1 else 128
    return {0x4807: s16(rpm * 2) if mg1 else u16(rpm * 4), 0x480B: u16(0), 0x5881: b"\0", 0x5853: u16(14210),
            0x4300: s16((92 + 273) * 10) if mg1 else b"\xbb", 0x4402: u16((98 + 48) / .75),
            0x586F: s16(1450 + 20 * wave), 0x4602: u16(1210 + 6 * wave), 0x4603: u16(1210),
            0x452A: s16(905), 0x452B: s16(1105), 0x452C: s16(903), 0x452E: s16(1108),
            0x589E: u16(385), 0x58A2: u16(385 - min(20, t / 60)), 0x5877: u16(143),
            0x587B: s16(1.2 * 163.84), 0x58BB: s16((1.3 + .1 * wave) * 163.84), 0x58CC: s16(5 * 327.68),
            0x4510: b"\0", 0x4511: b"\0", 0x4512: b"\0", 0x4513: b"\0",
            0x581A: s16(-10.5 * deg), 0x581B: s16(-10 * deg), 0x581C: s16(4.25 * deg), 0x581D: s16(4 * deg),
            0x4A7A: s16(48 * 327.68) if mg1 else u16(48 * 655.36),
            0x4A7B: s16(51 * 327.68) if mg1 else u16(51 * 655.36)}


class FakeDme:
    """values: {did: bytes} instead of the running engine; silent: identifiers that get no answer at all"""

    def __init__(self, unit="mevd17", port=0, host="127.0.0.1", fixed=None, silent=(), faults=("1B0A082F",)):
        self.unit, self.fixed, self.silent = unit, fixed or {}, set(silent)
        self.faults = list(faults)                                             # code and status byte, hex
        self.requests, self.t0 = [], time.time()
        self.s = socket.socket()
        self.s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.s.bind((host, port))
        self.s.listen(4)
        self.port = self.s.getsockname()[1]
        threading.Thread(target=self._accept, daemon=True).start()

    def close(self):
        self.s.close()

    def _accept(self):
        while True:
            try:
                c, _ = self.s.accept()
            except OSError:
                return
            threading.Thread(target=self._serve, args=(c,), daemon=True).start()

    def _serve(self, c):
        f = c.makefile("rb")
        try:
            while True:
                head = f.read(6)
                if len(head) < 6:
                    return
                n, ctl = struct.unpack(">IH", head)
                body = f.read(n)
                if ctl != 1:
                    continue
                src, dst, req = body[0], body[1], body[2:]
                self.requests.append((dst, bytes(req)))
                c.sendall(struct.pack(">IH", n, 2) + body)                     # the gateway's own acknowledgement
                reply = self.answer(dst, req)
                if reply is not None:
                    c.sendall(struct.pack(">IHBB", len(reply) + 2, 1, dst, src) + reply)
        except OSError:
            pass
        finally:
            c.close()

    def answer(self, dst, req):
        if dst != 0x12:
            return None
        if req == b"\x19\x02\x0c":
            return b"\x59\x02\xff" + bytes.fromhex("".join(self.faults))
        if not req or req[0] != 0x22:
            return bytes([0x7F, req[0] if req else 0, 0x11])
        if len(req) != 3:
            return b"\x7f\x22\x13"
        did = req[1] << 8 | req[2]
        if did in self.silent:
            return None
        data = UNITS[self.unit] if did == 0xF150 else self.fixed.get(
            did, values(self.unit, time.time() - self.t0).get(did))
        return b"\x7f\x22\x31" if data is None else b"\x62" + req[1:3] + data


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--port", type=int, default=6801)
    ap.add_argument("--unit", choices=sorted(UNITS), default="mevd17")
    a = ap.parse_args()
    print("fake engine unit on port", FakeDme(a.unit, a.port).port, flush=True)
    while True:
        time.sleep(3600)
