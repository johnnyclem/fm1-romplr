#!/usr/bin/env python3
"""Run fm1_install against an FM-1 whose MIDI interface macOS did not publish.

host/usbmidi opens the class-compliant MIDI interface directly. This file
does not list CoreMIDI ports: on macOS 26 that makes MIDIServer take the
interface and publish nothing, and then the reopen after the loader reboot
fails with e00002c5. The upgrade command is still sent only by fm1_install,
after its own confirmation. This file does not pass --yes.
"""
import queue
import subprocess
import sys
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "third_party" / "fm1-base" / "tools"))

import fm1_install  # noqa: E402
import fm1ports  # noqa: E402

HELPER = ROOT / "build" / "usbmidi"
PORT = "FM-1 USB"


class UsbLink:
    def __init__(self):
        self.proc = subprocess.Popen(
            [str(HELPER)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
        first = self.proc.stdout.readline().strip()
        if first != "OPEN":
            self.proc.kill()
            raise OSError("USB MIDI interface did not open")
        self.q = queue.Queue()
        self.dead = threading.Event()
        self.thread = threading.Thread(target=self._rx, daemon=True)
        self.thread.start()
        time.sleep(0.05)

    def _rx(self):
        try:
            for line in self.proc.stdout:
                line = line.strip()
                if line.startswith("R "):
                    self.q.put(bytes.fromhex(line[2:]))
                elif line == "GONE":
                    break
        except Exception:
            pass
        self.dead.set()

    @property
    def lost(self):
        return self.dead.is_set() or self.proc.poll() is not None

    def send(self, pkt):
        if self.lost:
            return False
        try:
            self.proc.stdin.write("W " + pkt.hex() + "\n")
            self.proc.stdin.flush()
            return True
        except Exception:
            self.dead.set()
            return False

    def read(self, timeout):
        try:
            return self.q.get(timeout=max(timeout, 0))
        except queue.Empty:
            return None

    def drain(self):
        while True:
            try:
                self.q.get_nowait()
            except queue.Empty:
                return

    def close(self):
        try:
            if self.proc.poll() is None:
                self.proc.stdin.write("Q\n")
                self.proc.stdin.flush()
                self.proc.wait(timeout=1)
        except Exception:
            pass
        if self.proc.poll() is None:
            self.proc.kill()


class UsbBackend:
    """The raw USB MIDI interface, and nothing else.

    Listing CoreMIDI makes MIDIServer claim the FM-1's MIDI interface and
    then publish no port. This backend never imports mido.
    """

    def __init__(self):
        self.answered = set()
        self.asking = fm1ports.Asking()
        self.link = None
        self._claim(2.0)

    def _claim(self, wait):
        if self.link and not self.link.lost:
            return True
        deadline = time.monotonic() + wait
        while True:
            try:
                self.link = UsbLink()
                return True
            except OSError:
                self.link = None
                if time.monotonic() >= deadline:
                    return False
                time.sleep(0.25)

    def input_names(self):
        if not self._claim(0.3):
            return []
        return [PORT]

    def output_names(self):
        return self.input_names()

    def open(self, in_name, out_name):
        if in_name == PORT:
            if not self._claim(2.0):
                raise OSError("USB MIDI interface did not open")
            link, self.link = self.link, None
            return link
        return fm1_install.MidoLink(self, in_name, out_name)

    def hello(self, skip, asking):
        return []


if __name__ == "__main__":
    sys.exit(fm1_install.main(backend=UsbBackend()))
