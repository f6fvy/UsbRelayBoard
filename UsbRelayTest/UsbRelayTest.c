/* UsbRelayTest.c : test of UsbRelayBoard.dll with a real board, and example in C
 *
 * Without argument, the state of the boards is read and no relay is changed.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../UsbRelayBoard.h"

static int Usage(void)
{
	printf("UsbRelayTest                            List the boards and the state of their relays\n"
		"UsbRelayTest on|off <relay>|all [serial]  Switch a relay (numbered from 1), or all of them\n");
	return 2;
}

static int PrintState(intptr_t handle)
{
	unsigned int status = 0;
	int i;

	if (usb_relay_device_get_status(handle, &status) != USB_RELAY_OK)
	{
		printf("  The state cannot be read\n");
		return 1;
	}

	for (i = 0; i < usb_relay_device_get_num_relays(handle); i++)
		printf("  Relay %d: %s\n", i + 1, status & (1u << i) ? "ON" : "OFF");

	return 0;
}

static int ListBoards(void)
{
	struct usb_relay_device_info *list = usb_relay_device_enumerate();
	struct usb_relay_device_info *p;
	int ret = list ? 0 : 1;

	if (list == NULL)
		printf("No board found\n");

	for (p = list; p; p = p->next)
	{
		intptr_t handle = usb_relay_device_open(p);
		printf("Board %s, %d relays\n  %s\n", p->serial_number, p->type, p->device_path);

		if (handle == 0)
		{
			printf("  Cannot be opened\n");
			ret = 1;
			continue;
		}

		ret |= PrintState(handle);
		usb_relay_device_close(handle);
	}

	usb_relay_device_free_enumerate(list);
	return ret;
}

int main(int argc, char **argv)
{
	char serial[USB_RELAY_SERIAL_LENGTH + 1] = "";
	intptr_t handle;
	int on, all, relay, ret;

	printf("UsbRelayTest, %d bits\n", (int) sizeof(void*) * 8);

	if (argc == 1)
		return ListBoards();

	if (argc < 3 || argc > 4 || (strcmp(argv[1], "on") != 0 && strcmp(argv[1], "off") != 0))
		return Usage();

	on = strcmp(argv[1], "on") == 0;
	all = strcmp(argv[2], "all") == 0;
	relay = atoi(argv[2]);

	if (!all && relay < 1)
		return Usage();

	if (argc == 4)
		strncpy_s(serial, sizeof(serial), argv[3], _TRUNCATE);
	else
	{
		int count = usb_relay_list_serial_numbers(NULL, 0);

		if (count != 1 || usb_relay_list_serial_numbers(serial, sizeof(serial)) != 1)
		{
			printf(count == 0 ? "No board found\n" : "%d boards found: add the serial number\n", count);
			return 1;
		}
	}

	handle = usb_relay_device_open_with_serial_number(serial, (unsigned int) strlen(serial));

	if (handle == 0)
	{
		printf("Board %s not found\n", serial);
		return 1;
	}

	if (all)
		ret = on ? usb_relay_device_open_all_relay_channel(handle) : usb_relay_device_close_all_relay_channel(handle);
	else
		ret = on ? usb_relay_device_open_one_relay_channel(handle, relay) : usb_relay_device_close_one_relay_channel(handle, relay);

	printf("Board %s, %s %s: %s\n", serial, argv[1], argv[2], ret == USB_RELAY_OK ? "OK"
		: ret == USB_RELAY_BAD_INDEX ? "FAILED (no such relay)" : "FAILED (not confirmed by the board)");
	PrintState(handle);
	usb_relay_device_close(handle);
	return ret;
}
