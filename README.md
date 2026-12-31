# UsbRelayBoard

DLL for Windows (32 and 64 bits) which controls the low-cost USB relay boards with 1 to 8 relays, such as the
HW-554. These boards need no driver: they are HID devices which identify themselves as `USBRelay1` to `USBRelay8`
(VID 16C0, PID 05DF).

Windows 7 SP1 or later, nothing to install. The DLL has a plain C interface, which most languages can call.

> **State of the tests:** the 32-bit version was tried with a real board with 8 relays, on Windows 7 SP1. The 64-bit
> version was only checked with simulated boards.

## Content of the zip

| File | Use |
|---|---|
| `x86\UsbRelayBoard.dll`, `.lib` | For 32-bit programs, on any Windows |
| `x64\UsbRelayBoard.dll`, `.lib` | For 64-bit programs |
| `UsbRelayBoard.h` | Declarations for C and C++, with the description of each function |
| `x86\UsbRelayTest.exe`, `x64\UsbRelayTest.exe` | Test program |
| `examples\UsbRelayTest.c` | Example in C: source of the test program |
| `examples\Relay.cs` | Example in C# |
| `examples\relay.py` | Example in Python |
| `DESIGN.md` | Protocol of the board and design of the DLL |
| `LICENSE.txt` | MIT license |

A program must use the DLL with the same number of bits as itself, whatever the Windows version.

## Test program

To be run from a command prompt. The relays are numbered from 1.

| Command | Effect |
|---|---|
| `UsbRelayTest` | Lists the boards and the state of their relays. **No relay is changed.** |
| `UsbRelayTest on 3` | Relay 3 ON |
| `UsbRelayTest off 3` | Relay 3 OFF |
| `UsbRelayTest on all`, `UsbRelayTest off all` | All the relays |

With several boards, add the serial number at the end: `UsbRelayTest on 3 ABCDE`.

## Use in a program

```c
#include "UsbRelayBoard.h"

char serial[USB_RELAY_SERIAL_LENGTH + 1];

if (usb_relay_list_serial_numbers(serial, sizeof(serial)) == 1)
{
	intptr_t handle = usb_relay_device_open_with_serial_number(serial, USB_RELAY_SERIAL_LENGTH);

	if (handle)
	{
		int ret = usb_relay_device_open_one_relay_channel(handle, 3);	/* Relay 3 ON */
		usb_relay_device_close(handle);
	}
}
```

- **"open" means ON and "close" means OFF**. The names of the
  functions are those of `USB_RELAY_DEVICE.dll`.
- A command returns 0 only if the board confirms the new state.
- Closing the handle, or the end of the program, leaves the relays as they are.
- The calling convention is `cdecl`: `CallingConvention.Cdecl` in C#, `CDLL` in Python. VB6 and 32-bit VBA cannot
  use it.
- In 64 bits, a handle has 64 bits: declare it as `IntPtr` in C#, `c_ssize_t` in Python.
- A handle must not be used by several threads at the same time.

## Replacing USB_RELAY_DEVICE.dll

The 17 functions of this DLL are there, with the same names and parameters. A 32-bit program which uses it can be
tried with `x86\UsbRelayBoard.dll` renamed to `USB_RELAY_DEVICE.dll`.

## Build

Visual Studio 2022, v143 toolset: open `UsbRelayBoard.sln`. `make-dist.ps1` builds both versions, runs the
self-test and makes the zip in `dist`. The protocol and the design are described in [DESIGN.md](DESIGN.md).

## License

MIT, see [LICENSE.txt](LICENSE.txt): free use, also in commercial programs, provided that the copyright notice and the
license text are kept. No warranty.
