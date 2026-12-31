/* UsbRelayBoard.h : control of the USB HID relay boards (USBRelay1 to USBRelay8)
 *
 * Copyright (c) 2026 Laurent Haas - F6FVY - MIT License, see LICENSE.txt
 *
 * Plain C interface, __cdecl, usable from most languages. 32 and 64 bits.
 *
 * - The relays are numbered from 1.
 * - "open" energizes a relay (ON), "close" releases it (OFF). These names are those of
 *   USB_RELAY_DEVICE.dll, which this DLL can replace.
 * - A handle must not be used by several threads at the same time.
 */

#ifndef USB_RELAY_BOARD_H
#define USB_RELAY_BOARD_H

#include <stdint.h>

#ifdef USBRELAYBOARD_EXPORTS
#define URB_API __declspec(dllexport)
#else
#define URB_API __declspec(dllimport)
#endif

#define URB_CALL __cdecl

/* Results of the commands */
#define USB_RELAY_OK			0
#define USB_RELAY_ERROR			1	/* Board unplugged, or state not confirmed by the board */
#define USB_RELAY_BAD_INDEX		2	/* This relay does not exist on the board */

/* Length of a serial number, without the final 0 */
#define USB_RELAY_SERIAL_LENGTH	5

#ifdef __cplusplus
extern "C" {
#endif

/* A board found by usb_relay_device_enumerate. Read only. */
struct usb_relay_device_info
{
	const char *serial_number;
	const char *device_path;
	int type;							/* Number of relays */
	struct usb_relay_device_info *next;	/* NULL for the last one */
};

/* Not required by this DLL. Always return 0. */
URB_API int URB_CALL usb_relay_init(void);
URB_API int URB_CALL usb_relay_exit(void);

/* Version of the interface: 2. The version of the DLL is in its file properties. */
URB_API int URB_CALL usb_relay_device_lib_version(void);

/* ---- Boards present ---- */

/* Serial numbers of the boards present, separated by a space, with a final 0.
 * Returns the number of boards, or -1 if the buffer is too small (6 bytes per board are needed).
 * With a NULL buffer, only returns the number of boards.
 * Not available in USB_RELAY_DEVICE.dll. */
URB_API int URB_CALL usb_relay_list_serial_numbers(char *buffer, unsigned int size);

/* The same as a linked list, to be freed with usb_relay_device_free_enumerate.
 * NULL if there is no board. */
URB_API struct usb_relay_device_info * URB_CALL usb_relay_device_enumerate(void);
URB_API void URB_CALL usb_relay_device_free_enumerate(struct usb_relay_device_info *list);
URB_API struct usb_relay_device_info * URB_CALL usb_relay_device_next_dev(struct usb_relay_device_info *device);

/* ---- Connection ---- */

/* Return a handle, to be closed with usb_relay_device_close, or 0 on failure.
 * The handle remains valid when the list is freed. The relays are not changed. */
URB_API intptr_t URB_CALL usb_relay_device_open_with_serial_number(const char *serial_number, unsigned int length);
URB_API intptr_t URB_CALL usb_relay_device_open(struct usb_relay_device_info *device);

/* The relays are left as they are */
URB_API void URB_CALL usb_relay_device_close(intptr_t handle);

/* These two also accept an element of the list. The string belongs to the handle, or to the list. */
URB_API int URB_CALL usb_relay_device_get_num_relays(intptr_t handle);
URB_API const char * URB_CALL usb_relay_device_get_id_string(intptr_t handle);

/* ---- Relays ----
 * After each command, the state is read back on the board: USB_RELAY_OK means that it is confirmed. */

URB_API int URB_CALL usb_relay_device_open_one_relay_channel(intptr_t handle, int index);	/* ON */
URB_API int URB_CALL usb_relay_device_close_one_relay_channel(intptr_t handle, int index);	/* OFF */
URB_API int URB_CALL usb_relay_device_open_all_relay_channel(intptr_t handle);				/* ON */
URB_API int URB_CALL usb_relay_device_close_all_relay_channel(intptr_t handle);				/* OFF */

/* State of the relays: bit 0 = relay 1, 1 = ON. Returns USB_RELAY_OK or USB_RELAY_ERROR. */
URB_API int URB_CALL usb_relay_device_get_status(intptr_t handle, unsigned int *status);

/* The same state as a result, or -1 on error */
URB_API int URB_CALL usb_relay_device_get_status_bitmap(intptr_t handle);

#ifdef __cplusplus
}
#endif

#endif
