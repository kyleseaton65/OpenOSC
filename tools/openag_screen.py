#!/usr/bin/env python3
"""OpenAG Meter remote screen: show the meter's live screen on a PC over Wi-Fi.

On the meter: Settings > Wireless Module > Power on, pick a Wi-Fi mode, and turn on
Wi-Fi options > Wi-Fi SCPI. Then run, with the address the meter shows (IPv4 address):

    python tools/openag_screen.py 192.168.4.1

Uses only the Python standard library. It reads the live screen (DISP:DATA?, a 320x240 BMP)
over the raw SCPI socket on TCP port 5025, about once a second. Close the window to stop.
"""

import argparse
import socket
import struct
import sys
import tkinter as tk


def read_exact(sock, count):
    data = bytearray()
    while len(data) < count:
        chunk = sock.recv(count - len(data))
        if not chunk:
            raise ConnectionError("the meter closed the connection")
        data.extend(chunk)
    return bytes(data)


def screen(sock):
    """One DISP:DATA? reply: an IEEE 488.2 definite block holding a BMP."""
    sock.sendall(b"DISP:DATA?\n")
    if read_exact(sock, 1) != b"#":
        raise ValueError("unexpected reply to DISP:DATA?")
    digits = int(read_exact(sock, 1))
    size = int(read_exact(sock, digits))
    data = read_exact(sock, size)
    read_exact(sock, 1)  # The newline after the block.
    return data


def bmp_to_ppm(bmp):
    """A 24- or 32-bit, or 16-bit RGB565, uncompressed BMP as a binary PPM for Tk."""
    offset = struct.unpack_from("<I", bmp, 10)[0]
    width, height = struct.unpack_from("<ii", bmp, 18)
    bits = struct.unpack_from("<H", bmp, 28)[0]
    compression = struct.unpack_from("<I", bmp, 30)[0]
    flip = height > 0
    height = abs(height)
    stride = (width * bits // 8 + 3) & ~3
    out = bytearray()
    for row in range(height):
        y = height - 1 - row if flip else row
        line = bmp[offset + y * stride: offset + y * stride + width * bits // 8]
        if bits == 16:  # RGB565 (BI_BITFIELDS) or RGB555 (BI_RGB).
            for i in range(width):
                v = line[2 * i] | line[2 * i + 1] << 8
                if compression == 3:
                    r, g, b = (v >> 11) & 31, (v >> 5) & 63, v & 31
                    out += bytes((r * 255 // 31, g * 255 // 63, b * 255 // 31))
                else:
                    r, g, b = (v >> 10) & 31, (v >> 5) & 31, v & 31
                    out += bytes((r * 255 // 31, g * 255 // 31, b * 255 // 31))
        else:
            step = bits // 8
            for i in range(width):
                b, g, r = line[i * step: i * step + 3]
                out += bytes((r, g, b))
    return b"P6 %d %d 255\n" % (width, height) + bytes(out)


def main():
    parser = argparse.ArgumentParser(description="Show the OpenAG Meter's screen over Wi-Fi.")
    parser.add_argument("address", nargs="?", default="192.168.4.1", help="the meter's IPv4 address")
    parser.add_argument("--port", type=int, default=5025)
    parser.add_argument("--zoom", type=int, default=3, help="window scale (default 3)")
    parser.add_argument("--interval", type=int, default=800, help="milliseconds between frames")
    options = parser.parse_args()

    try:
        sock = socket.create_connection((options.address, options.port), timeout=10)
    except OSError as error:
        sys.exit(f"Could not reach {options.address}:{options.port} ({error}). "
                 "Is Wi-Fi SCPI on, and is this PC on the meter's network?")
    root = tk.Tk()
    root.title(f"OpenAG Meter - {options.address}")
    label = tk.Label(root, bg="black")
    label.pack()
    status = tk.Label(root, text="Connecting...", anchor="w")
    status.pack(fill="x")
    state = {"image": None}

    def tick():
        try:
            ppm = bmp_to_ppm(screen(sock))
            image = tk.PhotoImage(data=ppm, format="PPM").zoom(options.zoom)
            label.configure(image=image)
            state["image"] = image
            status.configure(text=f"Live from {options.address}")
        except Exception as error:  # Keep the window; show why the frame failed.
            status.configure(text=f"Error: {error}")
        root.after(options.interval, tick)

    root.after(10, tick)
    root.mainloop()
    sock.close()


if __name__ == "__main__":
    main()
