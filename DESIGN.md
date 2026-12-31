# UsbRelayBoard - design

For the maintainer. The use of the DLL is described in [README.md](README.md) and `UsbRelayBoard.h`.

## Files

| File | Role |
|---|---|
| `UsbRelayBoard.h` | Public interface, in C |
| `UsbRelayBoard.cpp` | The whole DLL |
| `UsbRelayBoard.rc` | Version of the DLL |
| `UsbRelayTest\UsbRelayTest.c` | Test program for a real board, and example in C |
| `SelfTest\SelfTest.cpp` | Automatic test, without board |
| `examples\Relay.cs`, `examples\relay.py` | Examples in C# and Python |
| `make-dist.ps1` | Release zip. `UsbRelayTest.c` is in its `examples` folder. |

## Protocol of the board

There is no documentation from the manufacturer. The protocol was determined by analysing
`USB_RELAY_DEVICE.dll`, for interoperability with the boards. The code here is a separate implementation, which contains
no code of that DLL.

A board is a HID device with VID 16C0 and PID 05DF. These numbers are shared by many unrelated devices, so the
product name is checked too: `USBRelay` followed by the number of relays, from 1 to 8.

All the exchanges are feature reports of 9 bytes. Byte 0 is the report number, always 0.

**Report read** (`HidD_GetFeature`):

| Bytes | Content |
|---|---|
| 1 to 5 | Serial number, printable characters |
| 6 | 0 |
| 7 | Not used |
| 8 | State: bit 0 = relay 1, 1 = ON |

**Report sent** (`HidD_SetFeature`), the other bytes being 0:

| Command | Byte 1 | Byte 2 |
|---|---|---|
| One relay ON | FF | Relay, from 1 |
| One relay OFF | FD | Relay, from 1 |
| All ON | FE | 0 |
| All OFF | FC | 0 |

The board does not acknowledge the commands. The state is read back after each one and compared.

## Choices

- **Same functions as `USB_RELAY_DEVICE.dll`**, so that either DLL can be used by a program.
  `usb_relay_list_serial_numbers` was added for the languages where linked lists are inconvenient. It gives all the
  serial numbers in one call: a board plugged or unplugged between two calls cannot shift an index.
- **Differences:** `usb_relay_device_open` gives an independent handle, still valid when the list is freed. An invalid
  relay number always returns 2. The state bits of relays which do not exist are cleared.
- **Handle:** pointer to a `Device`, which starts with the public structure. An element of the list is a `Device`
  whose file is closed: it can be read, but commands on it return an error.
- **Other HID devices:** they are only opened without access right, to read their VID and PID.
- **No global data,** and no C++ exception leaves the DLL.
- **Windows 7:** `_WIN32_WINNT` is 0x0601, the C runtime is static. Do not move to a later toolset without checking
  that it still supports Windows 7.

## Self-test

`SelfTest.exe` loads the DLL and replaces, in its import table, the functions of Windows used to find and access
the HID devices. Five fictitious devices are then seen: a mouse, boards with 8 and 2 relays, an unrelated device with
the same VID and PID, and a board which does not answer. An unplugged board and a board which ignores the commands are
simulated too.

`SelfTest.exe <path of USB_RELAY_DEVICE.dll>` (32 bits) runs the common tests on the other DLL. The commands sent are
printed, so that both outputs can be compared: they are identical.

## Known limitations

- Two boards with the same serial number cannot be told apart by `usb_relay_device_open_with_serial_number`.
- The 64-bit version has never been tried with a real board.
- Boards with less than 8 relays, unplugging and the commands on all the relays were only tested by the self-test.
