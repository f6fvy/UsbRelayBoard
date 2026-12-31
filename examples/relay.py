"""Use of UsbRelayBoard.dll from Python, without any package to install.

python relay.py                 list the boards and the state of their relays
python relay.py on 3 [serial]   switch relay 3 ON (relays are numbered from 1)
python relay.py off 3 [serial]
"""

import ctypes
import os
import sys

BITS = ctypes.sizeof(ctypes.c_void_p) * 8


def load():
    """Load the DLL which matches Python: x86 or x64 folder, next to this folder."""
    folder = "x64" if BITS == 64 else "x86"
    here = os.path.dirname(os.path.abspath(__file__))
    dll = ctypes.CDLL(os.environ.get("USBRELAYBOARD_DLL")
                      or os.path.join(here, "..", folder, "UsbRelayBoard.dll"))
    # Required in 64 bits: without it, Python would cut the handles to 32 bits
    handle = ctypes.c_ssize_t
    dll.usb_relay_list_serial_numbers.argtypes = [ctypes.c_char_p, ctypes.c_uint]
    dll.usb_relay_device_open_with_serial_number.argtypes = [ctypes.c_char_p, ctypes.c_uint]
    dll.usb_relay_device_open_with_serial_number.restype = handle
    dll.usb_relay_device_close.argtypes = [handle]
    dll.usb_relay_device_close.restype = None
    dll.usb_relay_device_get_num_relays.argtypes = [handle]
    dll.usb_relay_device_get_status_bitmap.argtypes = [handle]
    dll.usb_relay_device_open_one_relay_channel.argtypes = [handle, ctypes.c_int]
    dll.usb_relay_device_close_one_relay_channel.argtypes = [handle, ctypes.c_int]
    return dll


def main(args):
    dll = load()
    buffer = ctypes.create_string_buffer(256)
    if dll.usb_relay_list_serial_numbers(buffer, len(buffer)) < 0:
        sys.exit("Too many boards")
    serials = buffer.value.decode("ascii").split()
    print(f"Python {BITS} bits, boards found: {' '.join(serials) or 'none'}")

    if args:
        if len(args) not in (2, 3) or args[0] not in ("on", "off") or not args[1].isdigit():
            sys.exit(__doc__)
        if len(args) == 3:
            serials = [args[2]]
        elif len(serials) != 1:
            sys.exit("Add the serial number" if serials else 1)

    for serial in serials:
        handle = dll.usb_relay_device_open_with_serial_number(serial.encode("ascii"), len(serial))
        if not handle:
            sys.exit(f"{serial}: cannot be opened")
        try:
            if args:
                command = (dll.usb_relay_device_open_one_relay_channel if args[0] == "on"
                           else dll.usb_relay_device_close_one_relay_channel)
                print(f"{serial}: {args[0]} {args[1]}:", "OK" if command(handle, int(args[1])) == 0 else "FAILED")
            state = dll.usb_relay_device_get_status_bitmap(handle)
            if state < 0:
                sys.exit(f"{serial}: the state cannot be read")
            count = dll.usb_relay_device_get_num_relays(handle)
            print(f"{serial}:", " ".join(f"{i + 1}={'ON' if state >> i & 1 else 'OFF'}" for i in range(count)))
        finally:
            dll.usb_relay_device_close(handle)


if __name__ == "__main__":
    main(sys.argv[1:])
