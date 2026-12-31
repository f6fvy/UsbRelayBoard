// Use of UsbRelayBoard.dll from C#
//
// Relay.exe                   List the boards and the state of their relays
// Relay.exe on 3 [serial]     Switch relay 3 ON (relays are numbered from 1)
// Relay.exe off 3 [serial]
//
// The platform of the program must be x86 or x64, not "Any CPU", and the DLL of the same
// platform must be next to the program:
//   csc /platform:x64 Relay.cs

using System;
using System.Runtime.InteropServices;
using System.Text;

static class UsbRelayBoard
{
    const string Dll = "UsbRelayBoard.dll";
    const CallingConvention Cdecl = CallingConvention.Cdecl;

    // The handles are IntPtr: they have 64 bits in a 64-bit program

    [DllImport(Dll, CallingConvention = Cdecl, CharSet = CharSet.Ansi)]
    public static extern int usb_relay_list_serial_numbers(StringBuilder buffer, uint size);

    [DllImport(Dll, CallingConvention = Cdecl, CharSet = CharSet.Ansi)]
    public static extern IntPtr usb_relay_device_open_with_serial_number(string serialNumber, uint length);

    [DllImport(Dll, CallingConvention = Cdecl)]
    public static extern void usb_relay_device_close(IntPtr handle);

    [DllImport(Dll, CallingConvention = Cdecl)]
    public static extern int usb_relay_device_get_num_relays(IntPtr handle);

    [DllImport(Dll, CallingConvention = Cdecl)]
    public static extern int usb_relay_device_open_one_relay_channel(IntPtr handle, int index);     // ON

    [DllImport(Dll, CallingConvention = Cdecl)]
    public static extern int usb_relay_device_close_one_relay_channel(IntPtr handle, int index);    // OFF

    [DllImport(Dll, CallingConvention = Cdecl)]
    public static extern int usb_relay_device_open_all_relay_channel(IntPtr handle);                // ON

    [DllImport(Dll, CallingConvention = Cdecl)]
    public static extern int usb_relay_device_close_all_relay_channel(IntPtr handle);               // OFF

    [DllImport(Dll, CallingConvention = Cdecl)]
    public static extern int usb_relay_device_get_status(IntPtr handle, out uint status);

    // Serial numbers of the boards present
    public static string[] FindBoards()
    {
        StringBuilder buffer = new StringBuilder(256);

        if (usb_relay_list_serial_numbers(buffer, (uint) buffer.Capacity) < 0)
            throw new InvalidOperationException("Too many boards");

        return buffer.ToString().Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
    }
}

static class Program
{
    static int Main(string[] args)
    {
        int relay = 0;
        bool command = args.Length > 0;

        if (command && (args.Length < 2 || args.Length > 3 || (args[0] != "on" && args[0] != "off")
            || !int.TryParse(args[1], out relay)))
        {
            Console.WriteLine("Relay.exe [on|off <relay> [serial]]");
            return 2;
        }

        string[] serials = UsbRelayBoard.FindBoards();
        Console.WriteLine("{0} bits, boards found: {1}", IntPtr.Size * 8,
            serials.Length > 0 ? string.Join(" ", serials) : "none");

        if (args.Length == 3)
            serials = new[] { args[2] };
        else if (command && serials.Length > 1)
        {
            Console.WriteLine("Add the serial number");
            return 1;
        }

        int result = serials.Length > 0 ? 0 : 1;

        foreach (string serial in serials)
        {
            IntPtr handle = UsbRelayBoard.usb_relay_device_open_with_serial_number(serial, (uint) serial.Length);

            if (handle == IntPtr.Zero)
            {
                Console.WriteLine("{0}: cannot be opened", serial);
                result = 1;
                continue;
            }

            try
            {
                if (command)
                {
                    int ret = args[0] == "on"
                        ? UsbRelayBoard.usb_relay_device_open_one_relay_channel(handle, relay)
                        : UsbRelayBoard.usb_relay_device_close_one_relay_channel(handle, relay);
                    Console.WriteLine("{0}: {1} {2}: {3}", serial, args[0], relay, ret == 0 ? "OK" : "FAILED");
                    result |= ret;
                }

                uint status;

                if (UsbRelayBoard.usb_relay_device_get_status(handle, out status) != 0)
                {
                    Console.WriteLine("{0}: the state cannot be read", serial);
                    result = 1;
                    continue;
                }

                for (int i = 0; i < UsbRelayBoard.usb_relay_device_get_num_relays(handle); i++)
                    Console.WriteLine("{0}: relay {1} {2}", serial, i + 1, (status >> i & 1) != 0 ? "ON" : "OFF");
            }
            finally
            {
                UsbRelayBoard.usb_relay_device_close(handle);
            }
        }

        return result;
    }
}
