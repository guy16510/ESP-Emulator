import os
import select
import sys
import termios
import time

import argparse

parser = argparse.ArgumentParser(description="Capture ESP32 serial telemetry at 115200 baud (POSIX).")
parser.add_argument("--port", default="/dev/cu.usbmodem101")
parser.add_argument("--seconds", type=float, default=18)
args = parser.parse_args()
port = args.port
deadline = time.monotonic() + args.seconds
while time.monotonic() < deadline:
    try:
        fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    except FileNotFoundError:
        time.sleep(0.2)
        continue
    try:
        options = termios.tcgetattr(fd)
        options[0] = options[1] = options[3] = 0
        options[4] = options[5] = termios.B115200
        termios.tcsetattr(fd, termios.TCSANOW, options)
        while time.monotonic() < deadline:
            if select.select([fd], [], [], 0.25)[0]:
                data = os.read(fd, 4096)
                if not data:
                    break
                sys.stdout.write(data.decode(errors="replace"))
                sys.stdout.flush()
    except OSError:
        pass
    finally:
        os.close(fd)
