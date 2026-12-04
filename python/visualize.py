#!/usr/bin/env python3

import threading
import time
from collections import deque

import matplotlib.pyplot as plt
import serial
from matplotlib.animation import FuncAnimation

MAX_LIST_LEN = 500

SERIAL_PORT = "/dev/cu.usbmodem1303"
BAUD = 115200

LABELS = ["target", "left", "right"]
data = [deque(maxlen=MAX_LIST_LEN) for _ in LABELS]
lock = threading.Lock()
sent_at = 0.0


def read_serial(port):
    while True:
        line = port.readline().decode(errors="ignore").strip()
        if line.startswith("D "):
            try:
                values = [int(v) for v in line.split()[2:]]
            except ValueError:
                continue
            if len(values) == 3:
                with lock:
                    for series, value in zip(data, values):
                        series.append(value)
            continue
        if line.startswith("$"):
            try:
                values = [int(v) for v in line[1:].split(",")]
            except ValueError:
                continue
            if len(values) != 5:
                continue
            with lock:
                for series, value in zip(data, values):
                    series.append(value)
        elif line:
            print(f"echo: {line}  ({time.time() - sent_at:.3f} s)")


def send_input(port):
    global sent_at
    while True:
        text = input()
        sent_at = time.time()
        port.write((text + "\n").encode())


def main():
    port = serial.Serial(SERIAL_PORT, BAUD)
    threading.Thread(target=read_serial, args=(port,), daemon=True).start()
    threading.Thread(target=send_input, args=(port,), daemon=True).start()

    fig, ax = plt.subplots()
    lines = [ax.plot([], [], label=name)[0] for name in LABELS]
    ax.set_xlim(0, MAX_LIST_LEN)
    ax.set_ylim(-200, 250)
    ax.set_xlabel("sample (40 ms each)")
    ax.set_ylabel("RPM")
    ax.legend(loc="upper left")

    def update(_frame):
        with lock:
            for line, series in zip(lines, data):
                line.set_data(range(len(series)), list(series))
        return lines

    animation = FuncAnimation(fig, update, interval=50, cache_frame_data=False)
    plt.show()
    return animation


if __name__ == "__main__":
    main()
