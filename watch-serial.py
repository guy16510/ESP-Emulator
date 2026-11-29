import os
import select
import sys
import termios
import time

port = "/dev/cu.usbmodem101"
deadline = time.monotonic() + 18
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
