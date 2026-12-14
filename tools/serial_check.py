"""Bounded, passive serial capture; optional explicit diagnostic command."""
import argparse
import time
from pathlib import Path
import serial

parser = argparse.ArgumentParser()
parser.add_argument('--port', required=True)
parser.add_argument('--seconds', type=float, default=15)
parser.add_argument('--command', default='')
parser.add_argument('--output', required=True)
parser.add_argument('--reset', action='store_true', help='Reset via RTS before capturing boot output')
args = parser.parse_args()
lines = []
with serial.Serial(args.port, 115200, timeout=0.3) as device:
    if args.reset:
        device.dtr = False
        device.rts = True
        time.sleep(0.1)
        device.rts = False
    if args.command:
        device.write(args.command.encode('ascii'))
    until = time.monotonic() + args.seconds
    while time.monotonic() < until:
        data = device.readline()
        if data:
            text = data.decode('utf-8', errors='replace').rstrip()
            print(text, flush=True)
            lines.append(text)
Path(args.output).write_text('\n'.join(lines) + '\n', encoding='utf-8')
