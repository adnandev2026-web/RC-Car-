#!/usr/bin/env python3
"""
USB-to-Bluetooth Serial Bridge for Arduino UNO Joystick -> NodeMCU RC Car (HC-05).
Reads commands from Arduino UNO USB serial and forwards them to /dev/rfcomm0 (Car HC-05),
and forwards 'C' heartbeat back to the Arduino UNO.
"""

import glob
import sys
import time

try:
    import serial
except ImportError:
    print("pyserial not installed. Run: sudo pacman -S python-pyserial")
    sys.exit(1)

BAUD = 9600


def find_arduino_port():
    ports = sorted(glob.glob("/dev/ttyACM*") + glob.glob("/dev/ttyUSB*"))
    return ports[0] if ports else None


def main():
    arduino_port = sys.argv[1] if len(sys.argv) > 1 else find_arduino_port()
    bt_port = sys.argv[2] if len(sys.argv) > 2 else "/dev/rfcomm0"

    if not arduino_port:
        print("No Arduino USB port found (/dev/ttyACM* or /dev/ttyUSB*).")
        print("Plug in the Arduino UNO via USB and try again.")
        sys.exit(1)

    print(f"Opening Arduino USB: {arduino_port} @ {BAUD}")
    print(f"Opening Car BT:      {bt_port} @ {BAUD}")

    uno = serial.Serial(arduino_port, BAUD, timeout=0.05)
    car = serial.Serial(bt_port, BAUD, timeout=0.05)
    time.sleep(2.0)  # Wait for Arduino UNO auto-reset on serial open
    print("Bridge active! Move joystick to drive the RC car. Press Ctrl+C to stop.")

    try:
        while True:
            if uno.in_waiting:
                data = uno.read(uno.in_waiting)
                car.write(data)
            if car.in_waiting:
                data = car.read(car.in_waiting)
                uno.write(data)
            time.sleep(0.01)
    except KeyboardInterrupt:
        print("\nStopping bridge (sending S)...")
        car.write(b"S\n")
    finally:
        uno.close()
        car.close()


if __name__ == "__main__":
    main()
