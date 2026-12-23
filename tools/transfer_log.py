"""Finds out what slows the transfers to NetCE, from what Linux counts for each connection. For web_helper.py --log."""
import socket
import struct
import threading
import time

# From struct tcp_info in linux/tcp.h: name, position, and size in bytes.
FIELDS = {"unacked": (24, 4), "last_window": (228, 4), "rtt": (68, 4), "resent": (100, 4), "acked": (120, 8), "unsent": (144, 4),
          "packets": (156, 4), "window_full": (176, 8)}
STEP = 0.01  # Seconds between two looks.
MARK = 0.25  # Seconds between two numbers in the printed progress.


def look(connection):
    data = connection.getsockopt(socket.IPPROTO_TCP, socket.TCP_INFO, 256)
    if len(data) < 232:
        raise OSError("This Linux is too old for --log")
    return {name: struct.unpack_from("<Q" if size == 8 else "<I", data, at)[0] for name, (at, size) in FIELDS.items()}


class TransferLog(threading.Thread):
    """Start it before sending. It ends when NetCE has everything, or has hung up, and then prints one line."""

    def __init__(self, connection, name):
        super().__init__(daemon=True)
        self.connection, self.name, self.sent = connection, name, None
        self.first = look(connection)
        self.start()

    def run(self):
        begin = moved = time.monotonic()
        last, pause, delays, windows, progress = self.first, 0, [], [], []
        while time.monotonic() - begin < 60:
            try:
                now = look(self.connection)
            except OSError:  # Closed.
                break
            passed = time.monotonic()
            if now["acked"] < last["acked"]:  # NetCE has hung up, so everything is back at 0.
                break
            if now["acked"] > last["acked"]:
                pause, moved = max(pause, passed - moved), passed
            last = now
            delays.append(now["rtt"] / 1000)
            windows.append(now["last_window"])
            if passed - begin >= MARK * (len(progress) + 1):
                progress.append(f"{(now['acked'] - self.first['acked']) / 1024:.1f}")
            if self.sent and not now["unacked"] and not now["unsent"]:
                break
            time.sleep(STEP)
        change = {name: last[name] - self.first[name] for name in FIELDS}
        if delays:
            print(f"    transfer of {self.name}: {change['acked'] / 1024:.1f} KB arrived in {moved - begin:.2f} s, "
                  f"{change['resent']} of {change['packets']} packets were sent again, delay {min(delays):.0f} to {max(delays):.0f} ms, "
                  f"longest pause {pause:.2f} s, NetCE's window {min(windows)} to {max(windows)} bytes and full for "
                  f"{change['window_full'] / 1e6:.2f} s, KB every {MARK} s: {' '.join(progress)}", flush=True)
