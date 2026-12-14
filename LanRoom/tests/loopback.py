"""Black-box tests against the real CLI, using only the Python standard library."""

import contextlib
import queue
import re
import socket
import subprocess
import sys
import threading
import time
from pathlib import Path

EXE = str(Path(sys.argv[1]).resolve())
IP = "127.0.0.1"


def check(condition, message):
    if not condition:
        raise AssertionError(message)


class Client:
    def __init__(self, *args):
        self.process = subprocess.Popen(
            [EXE, *args], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace"
        )
        self.lines = queue.Queue()
        self.history = []
        self.reader = threading.Thread(target=self._read, daemon=True)
        self.reader.start()

    def _read(self):
        for line in self.process.stdout:
            self.lines.put(line.rstrip())
        self.lines.put(None)

    def send(self, command):
        self.process.stdin.write(command + "\n")
        self.process.stdin.flush()

    def expect(self, pattern, timeout=4):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            try:
                line = self.lines.get(timeout=max(0, deadline - time.monotonic()))
            except queue.Empty:
                break
            if line is None:
                break
            self.history.append(line)
            if re.search(pattern, line):
                return line
        raise AssertionError(f"Expected {pattern!r}, recent output: {self.history[-10:]}")

    def close(self):
        if self.process.poll() is None:
            try:
                self.send("quit")
                self.process.wait(timeout=2)
            except (BrokenPipeError, subprocess.TimeoutExpired):
                self.process.kill()
                self.process.wait()
        self.reader.join(timeout=1)
        self.process.stdin.close()
        self.process.stdout.close()


def same(host, guest, pattern):
    left = host.expect(pattern)
    right = guest.expect(pattern)
    check(left == right, f"Snapshots disagree: {left} / {right}")
    return left


def enter_battle(host, guest):
    host.send("pick A")
    same(host, guest, "P1=A/idle")
    guest.send("pick B")
    same(host, guest, "P2=B/idle")
    host.send("ready")
    same(host, guest, "P1=A/ready")
    guest.send("ready")
    same(host, guest, "P2=B/ready")
    guest.send("pick A")
    same(host, guest, "P2=A/idle")
    host.send("start")
    host.expect("NOTICE not_ready")
    guest.send("unready")
    guest.send("pick B")
    same(host, guest, "P2=B/idle")
    guest.send("ready")
    same(host, guest, "P2=B/ready")
    guest.send("unready")
    same(host, guest, "P2=B/idle")
    guest.send("ready")
    same(host, guest, "P2=B/ready")
    guest.send("start")
    guest.expect("NOTICE host_only")
    host.send("start")
    room = same(host, guest, "ROOM playing")
    left = host.expect("BATTLE .*turn=P1")
    right = guest.expect("BATTLE .*turn=P1")
    check("101 " in left and "201 " not in left, left)
    check("201 " in right and "101 " not in right, right)
    return room, left, right


def rejected(client, command, error, room, view):
    client.send(command)
    client.expect("NOTICE " + error)
    client.send("status")
    check(client.expect("ROOM ") == room, "Rejected action changed revision")
    check(client.expect("BATTLE ") == view, "Rejected action changed battle")


def wire_tests(host, port):
    with socket.create_connection((IP, int(port)), timeout=3) as sock:
        sock.sendall(b"JOIN 99 practice-1\n")
        check(sock.recv(256).startswith(b"ERR version_mismatch"), "Version mismatch")
    host.expect("NOTICE version_mismatch")
    with socket.create_connection((IP, int(port)), timeout=3) as sock:
        sock.sendall(b"JOIN 1 prac")
        time.sleep(0.08)
        sock.sendall(b"tice-1\nPICK B\nREADY 1\nSTART\n")
        host.expect("P2=B/ready")
        with sock.makefile("rb") as stream:
            replies = [stream.readline() for _ in range(4)]
        check(replies[-1] == b"ERR host_only\n", replies)
        sock.sendall(b"x" * 65537)
        host.expect("NOTICE line_too_long")
    with socket.create_connection((IP, int(port)), timeout=3):
        host.expect("NOTICE join_timeout", timeout=7)
    print("PASS version, split/coalesced messages, host permissions, size and handshake limits")


def stale_and_timeout(host, port):
    with socket.create_connection((IP, int(port)), timeout=3) as sock:
        sock.sendall(b"JOIN 1 practice-1\nPICK B\nREADY 1\n")
        host.expect("P2=B/ready")
        host.send("ready")
        host.expect("P1=A/ready")
        host.send("start")
        room = host.expect("ROOM playing")
        old_revision = re.search(r"rev=(\d+)", room).group(1)
        host.send("end")
        current = host.expect("ROOM playing")
        view = host.expect("turn=P2")
        sock.sendall(f"ACT {old_revision} play 202 enemy\n".encode())
        with sock.makefile("rb") as stream:
            for _ in range(12):
                if stream.readline() == b"ERR stale_action\n":
                    break
            else:
                raise AssertionError("Old command was not rejected")
        host.send("status")
        check(host.expect("ROOM playing") == current, "Stale command advanced room")
        check(host.expect("BATTLE ") == view, "Stale command changed battle")
        host.expect("NOTICE peer_timeout", timeout=15)
    print("PASS stale action rejected and silent peer removed during battle")


def main():
    with contextlib.ExitStack() as stack:
        def spawn(*args):
            client = Client(*args)
            stack.callback(client.close)
            return client

        host = spawn("host", "0")
        port = host.expect("HOST port=").split("=")[-1]
        host.expect("ROOM waiting")
        spawn("host", port).expect("ERROR listen_failed")
        spawn("join", "not_an_ip", port).expect("ERROR connect_failed")
        wire_tests(host, port)
        guest = spawn("join", IP, port)
        same(host, guest, "ROOM lobby")
        spawn("join", IP, port).expect("NOTICE room_full")
        guest.send("ready")
        guest.expect("NOTICE pick_first")
        room, left, right = enter_battle(host, guest)
        print("PASS join, full room, pick, ready, unready, character change, private views")
        rejected(guest, "play 202 enemy", "not_your_turn", room, right)
        rejected(host, "play 201 enemy", "not_your_card", room, left)
        rejected(host, "play 101 other", "bad_target", room, left)
        rejected(host, "start", "not_ready", room, left)
        host.send("play 102 enemy")
        room = same(host, guest, "ROOM playing")
        left = host.expect("enemy=6 .*energy=0,2")
        guest.expect("enemy=6 .*energy=0,2")
        rejected(host, "play 101 enemy", "low_energy", room, left)
        host.send("end")
        same(host, guest, "ROOM playing")
        for client in (host, guest):
            client.expect("turn=P2")
        guest.send("play 202 enemy")
        same(host, guest, "ROOM finished")
        same(host, guest, "result=WIN")
        print("PASS rejected actions keep revision, hand and energy; synchronized victory")
        guest.close()
        host.expect("ROOM waiting .*P1=A/idle P2=empty")
        replacement = spawn("join", IP, port)
        same(host, replacement, "ROOM lobby")
        # The host kept its character. Force a real change before reusing the setup.
        host.send("pick B")
        same(host, replacement, "P1=B/idle")
        enter_battle(host, replacement)
        for step in range(6):
            (host if step % 2 == 0 else replacement).send("end")
            same(host, replacement, "ROOM finished" if step == 5 else "ROOM playing")
        same(host, replacement, "result=LOSE")
        replacement.process.kill()
        host.expect("ROOM waiting .*P2=empty")
        stale_and_timeout(host, port)
        third = spawn("join", IP, port)
        same(host, third, "ROOM lobby")
        host.close()
        third.expect("ROOM offline")
        print("PASS room reuse, synchronized loss, abrupt client exit and host exit")


if __name__ == "__main__":
    main()
