#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""One-shot, copy-only, local OctoPrint 1.11.8 Linux companion for Aquila Part 2 safe-create/close firmware."""
import argparse
import fcntl
import hashlib
import json
import os
import re
import secrets
import stat
import struct
import sys
import termios
import time
import urllib.error
import urllib.request
from pathlib import Path

VERSION = "2.1.0"
SAFE_CAP = "Cap:AQUILA_BFT_SAFE_CLOSE:1"
NAME = re.compile(r"J[A-Z0-9]{1,7}\.GCO", re.ASCII)
DATA = 512

class Failure(Exception):
    pass

class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        raise Failure("OctoPrint API redirected; refusing to send credentials elsewhere")

def check_octoprint(port):
    if not 0 < port < 65536:
        raise Failure("invalid local API port")
    key = os.environ.get("OCTOPRINT_API_KEY", "")
    if not key:
        raise Failure("set OCTOPRINT_API_KEY to a local status-read application key")
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}), NoRedirect())
    def get(path):
        req = urllib.request.Request("http://127.0.0.1:%d/api/%s" % (port, path),
                                     headers={"X-Api-Key": key})
        with opener.open(req, timeout=4) as r:
            return json.loads(r.read(131073))
    if get("version").get("server") != "1.11.8":
        raise Failure("local server is not OctoPrint 1.11.8; no printer port opened")
    state = get("connection").get("current", {}).get("state")
    if state not in ("Closed", "Offline"):
        raise Failure("OctoPrint is %r, not cleanly disconnected; no printer port opened" % state)

def checksum(data):
    a = b = 0
    for c in data:
        a = (a + c) % 255
        b = (b + a) % 255
    return (b << 8) | a

def frame(seq, kind, body=b""):
    head = struct.pack("<BBH", seq, kind, len(body))
    data = head + struct.pack("<H", checksum(head)) + body
    return b"\xAD\xB5" + data + (struct.pack("<H", checksum(data)) if body else b"")

def compression_offer(line):
    """Return a supported (window, lookahead) or None; never infer from a bare version."""
    p = line.partition(":compression:")
    if not p[1]:
        return None
    m = re.fullmatch(r"heatshrink,(\d{1,2}),(\d{1,2})", p[2])
    if m:
        w, l = int(m[1]), int(m[2])
        # Heatshrink's supported parameters; this also bounds the streaming history.
        if 4 <= w <= 15 and 3 <= l < w:
            return w, l
    return None


def transfer_chunks(source, digest, cfg):
    """Yield (wire bytes, last fully represented source offset). Bounded buffers.

    Heatshrink uses MSB-first (1, literal byte) or (0, distance-1, length-1)
    tokens, no container header and zero padding at EOF. Never reset the bitstream
    or dictionary between input chunks. Compatible with the upstream ISC decoder.
    """
    count = 0
    if cfg is None:
        while True:
            data = source.read(DATA)
            if not data:
                return
            digest.update(data)
            count += len(data)
            yield data, count
    w, l = cfg
    window, max_match = 1 << w, 1 << l
    min_match = (1 + w + l) // 9 + 1
    history, output = b"", bytearray()
    pending = bits = 0
    while True:
        chunk = source.read(32768)
        if not chunk:
            break
        digest.update(chunk)
        buf = history + chunk
        i = len(history)
        while i < len(buf):
            upto = min(max_match, len(buf) - i)
            left, best, match = max(0, i - window), 0, -1
            # rfind on previous bytes avoids quadratic Python scans and never uses
            # an invalid future reference. Overlapping matches need not be emitted.
            if upto >= min_match:
                j = buf.rfind(buf[i:i+min_match], left, i)
                if j >= 0:
                    best, match = min_match, j
                    lo, hi = best + 1, min(upto, i-left)
                    while lo <= hi:
                        m = (lo + hi) // 2
                        j = buf.rfind(buf[i:i+m], left, i)
                        if j < 0:
                            hi = m - 1
                        else:
                            best, match, lo = m, j, m + 1
            if best:
                token, width, step = ((i-match-1) << l) | (best-1), 1+w+l, best
            else:
                token, width, step = 0x100 | buf[i], 9, 1
            last, count, i = count, count + step, i + step
            pending = (pending << width) | token
            bits += width
            while bits >= 8:
                bits -= 8
                output.append((pending >> bits) & 255)
                if len(output) == DATA:
                    yield bytes(output), (last if bits else count)
                    output.clear()
            pending &= (1 << bits) - 1
        history = buf[-window:]
    if bits:
        output.append(pending << (8-bits))
    if output:
        yield bytes(output), count


class Sender:
    def __init__(self, device):
        self.device = device
        self.seq = 0
        self.rx = bytearray()
        self.may_be_binary = False

    def line(self, deadline, allowed_results=()):
        while time.monotonic() < deadline:
            p = self.rx.find(b"\n")
            if p >= 0:
                text = bytes(self.rx[:p]).rstrip(b"\r").decode("ascii", errors="replace")
                del self.rx[:p + 1]
                if (text.startswith(("PFT:ioerror", "PFT:invalid", "PFT:fail", "PFT:busy",
                                     "PTF:", "Error:", "error:", "Resend:", "!!")) or
                    re.fullmatch(r"fe\d+", text) or text == "start"):
                    if text not in allowed_results:
                        raise Failure("firmware reported %r" % text)
                return text
            self.rx.extend(self.device.read(max(1, min(self.device.in_waiting, 4096))))
            if len(self.rx) > 16384 and b"\n" not in self.rx:
                raise Failure("invalid serial response")
        raise Failure("timed out waiting for a complete response; no blind resend")

    def ascii(self, command, seconds=10):
        self.device.write(command.encode("ascii") + b"\n")
        deadline = time.monotonic() + seconds
        lines = []
        while True:
            line = self.line(deadline)
            if re.fullmatch(r"ok(?: [^\n]*)?", line):
                return lines
            if re.fullmatch(r"(?:[a-z]{2})\d+(?:,.*)?", line) or line.startswith("PFT:"):
                raise Failure("unexpected binary response in ASCII mode: %r" % line)
            lines.append(line)

    def idle(self):
        report = self.ascii("M27")
        if "Not SD printing" not in report or any("SD printing byte" in l for l in report):
            raise Failure("SD not positively idle (may be paused/printing)")

    def ls(self):
        lines = self.ascii("M20", seconds=60)
        if lines.count("Begin file list") != 1 or lines.count("End file list") != 1:
            raise Failure("incomplete file listing or media not mounted; not reinitializing the card")
        start, end = lines.index("Begin file list"), lines.index("End file list")
        if start >= end:
            raise Failure("invalid file listing order")
        entries = {}
        for line in lines[start + 1:end]:
            match = re.fullmatch(r"(.+?)\s+(\d+)", line)
            if not match:
                raise Failure("unrecognized or incomplete M20 listing: %r" % line)
            name, size = match[1].upper().lstrip("/"), int(match[2])
            if name in entries:
                raise Failure("duplicate entry in M20 listing")
            entries[name] = size
        return entries

    def sync(self):
        self.device.write(frame(0, 1))
        deadline = time.monotonic() + 5
        while True:
            l = self.line(deadline)
            m = re.fullmatch(r"ss(\d+),(\d+),0\.1\.0", l)
            if m and int(m[1]) < 256 and int(m[2]) == DATA:
                self.seq = int(m[1])
                return
            if l.startswith("ss"):
                raise Failure("need protocol 0.1.0 and exactly 512-byte receiver; got " + l)

    def packet(self, kind, payload=b"", result=None, checked_errors=()):
        packet = frame(self.seq, kind, payload)
        for attempt in range(3):
            self.device.write(packet)
            deadline = time.monotonic() + 6
            while True:
                l = self.line(deadline)
                if l == "ok%d" % self.seq:
                    self.seq = (self.seq + 1) & 255
                    if result is None:
                        return
                    while True:
                        l = self.line(deadline, checked_errors)
                        if l in checked_errors or re.fullmatch(result, l):
                            return l
                        if l.startswith(("PFT:", "ok", "ss", "rs", "fe")):
                            raise Failure("unexpected result %r" % l)
                if l == "rs%d" % self.seq:
                    break  # Only the receiver's explicit rejection can cause a retry.
                if l.startswith(("ok", "ss", "PFT:", "rs", "fe")):
                    raise Failure("unexpected reply before packet acknowledgement: %r" % l)
        raise Failure("receiver rejected the same packet three times")

    def reject_and_leave(self, operation, result):
        # The matched OPEN ACK + PFT:fail proves no BFT file was opened. The
        # matched CLOSE ACK + PFT:ioerror proves file_close cleared active.
        # CONTROL/CLOSE calls transfer_abort on the firmware: never issue it
        # in any other failure state (especially busy or a late DATA error).
        try:
            self.packet(0x02)
            self.idle()  # prove the receiver now answers in ASCII, not just ACK
        except (Failure, OSError) as exc:
            raise Failure(f"{operation}: {result}; return to ASCII not verified: {exc}") from exc
        self.may_be_binary = False
        raise Failure(f"{operation}: {result}; returned to ASCII and confirmed idle")

    def copy(self, source, remote, total, progress):
        if not NAME.fullmatch(remote):
            raise Failure("name must be J + 1 to 7 uppercase letters/digits + .GCO (no paths or system files)")
        info = self.ascii("M115")
        if not (any(l.startswith("FIRMWARE_NAME:Marlin 2.1.3h-7Aquila-BLT ") and " MACHINE_TYPE:Aquila " in l
                    for l in info) and "Cap:BINARY_FILE_TRANSFER:1" in info and SAFE_CAP in info):
            raise Failure("not the identified Aquila BLT with binary transfer and safe-create/close capability; no upload")
        self.idle()
        before = self.ls()  # require already-mounted media; never reinitialize a card
        if remote in before:
            raise Failure("refusing existing destination; no upload")
        self.idle()
        self.may_be_binary = True
        mode = self.ascii("M28 B1")
        if not any(x.endswith("Switching to Binary Protocol") for x in mode):
            raise Failure("binary mode was not confirmed")
        self.sync()
        offer = self.packet(0x10, result=r"PFT:version:0\.1\.0(?::.*)?")
        cfg = compression_offer(offer)
        opened = self.packet(0x11, bytes((0, int(cfg is not None))) + b"/" + remote.encode("ascii") + b"\0",
                             r"PFT:success", ("PFT:fail",))
        if opened == "PFT:fail":
            self.reject_and_leave("file OPEN rejected", opened)
        size, last_notice = 0, 0
        digest = hashlib.sha256()
        threshold = max(1, min(65536, total // 200))
        for payload, source_offset in transfer_chunks(source, digest, cfg):
            self.packet(0x13, payload)
            size = source_offset
            # These bytes are represented by received/ACKed wire frames, not
            # proof of on-card commit. 100% is emitted by run_copy after verify.
            if progress and last_notice + threshold <= size < total:
                progress(size, total)
                last_notice = size
        # The receiver emits ACK *before* dispatch; even on the final data frame
        # a PFT:ioerror can still arrive before the sequential CLOSE ACK.
        closed = self.packet(0x12, result=r"PFT:success", checked_errors=("PFT:ioerror",))
        if closed == "PFT:ioerror":
            self.reject_and_leave("file CLOSE failed", closed)
        self.packet(0x02)
        after = self.ls()
        self.may_be_binary = False
        if after.get(remote) != size:
            raise Failure("post-close M20 did not confirm exact destination and byte count")
        if any(after.get(old) != old_size for old, old_size in before.items()):
            raise Failure("pre-existing SD listing changed unexpectedly; investigate before printing")
        return size, digest.hexdigest()

def run_copy(path, port, remote, *, check_server, progress=None):
    """Copy an already-sliced file. Caller MUST attest idle, disconnected OctoPrint.

    check_server() must raise unless local OctoPrint 1.11.8 is cleanly offline.
    Public result is (verified source byte count, SHA-256 of transmitted source).
    """
    path = Path(path)
    if not NAME.fullmatch(remote):
        raise Failure("invalid destination: use J + 1 to 7 uppercase letters/digits + .GCO, no path")
    if path.suffix.lower() not in (".gco", ".gcode"):
        raise Failure("only already sliced .gco or .gcode inputs are accepted")
    with path.open("rb") as source:
        info = os.fstat(source.fileno())
        if not stat.S_ISREG(info.st_mode) or not 0 < info.st_size < (1 << 32):
            raise Failure("input must be a nonempty regular file smaller than 4 GiB")
        check_server()
        if not stat.S_ISCHR(os.stat(port).st_mode):
            raise Failure("not a character device")
        import serial  # pyserial==3.5; the stream encoder uses only stdlib
        p = serial.Serial(port=None, baudrate=115200, timeout=0.12, write_timeout=3,
                          exclusive=True, xonxoff=False, rtscts=False, dsrdtr=False)
        p.port = str(port)
        p.dtr = p.rts = False
        if progress:
            progress(0, info.st_size)
        p.open()
        try:
            fcntl.ioctl(p.fileno(), termios.TIOCEXCL)
            try:
                sender = Sender(p)
                try:
                    size, digest = sender.copy(source, remote, info.st_size, progress)
                except (Exception, KeyboardInterrupt) as exc:
                    if sender.may_be_binary:
                        raise Failure(f"{exc or type(exc).__name__}; receiver mode/ownership not verified. "
                                      "No blind CLOSE, ABORT, or reset; reconnect may fail until "
                                      "the receiver is back in ASCII mode") from exc
                    raise
            finally:
                # On Linux a tty may retain TIOCEXCL until *all* descriptors
                # close. Clear it while pySerial's exclusive flock is still held.
                fcntl.ioctl(p.fileno(), termios.TIOCNXCL)
        finally:
            p.close()
        if size != info.st_size or os.fstat(source.fileno()).st_mtime_ns != info.st_mtime_ns:
            raise Failure("source changed during upload; do not use the result")
    if progress:
        progress(size, size)
    return size, digest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path, help="already sliced local .gcode/.gco file")
    parser.add_argument("--port", required=True, help="local serial character device")
    parser.add_argument("--api-port", type=int, default=5000, help="loopback OctoPrint HTTP port")
    parser.add_argument("--idle-confirmed", action="store_true",
                        help="operator confirmed no active, paused or recoverable job, no other owner")
    parser.add_argument("--name", help="unused uppercase J-prefixed .GCO name (default: generate a new name)")
    parser.add_argument("--progress-lines", action="store_true", help="emit machine-readable PROGRESS and RESULT lines")
    args = parser.parse_args()
    remote = args.name if args.name is not None else (
        "J" + "".join(secrets.choice("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") for _ in range(7)) + ".GCO")
    try:
        if not NAME.fullmatch(remote):
            raise Failure("invalid destination: use J + 1 to 7 uppercase letters/digits + .GCO, no path")
        if not args.idle_confirmed:
            raise Failure("verify no active, paused or recoverable job and supply --idle-confirmed")
        notice = (lambda done, total: print(f"PROGRESS {done} {total}", flush=True)) if args.progress_lines else None
        size, digest = run_copy(args.file, args.port, remote, check_server=lambda: check_octoprint(args.api_port), progress=notice)
        if args.progress_lines:
            print(f"RESULT {remote}", flush=True)
        print(f"VERIFIED M20: /{remote} {size} bytes. Transmitted SHA-256: {digest}. "
              "Not an SD readback hash. No print started.")
        return 0
    except (Failure, OSError, ValueError, ImportError, KeyboardInterrupt) as exc:
        print(f"FAILED: {exc or type(exc).__name__}. No successful upload claimed. "
              f"If transfer had begun, /{remote} may be partial; do not print it. "
              "Do not start another job until idle operation is restored.", file=sys.stderr)
        return 1
if __name__ == "__main__":
    sys.exit(main())
