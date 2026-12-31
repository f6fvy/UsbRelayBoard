// UsbRelayBoard.cpp : control of the USB HID relay boards
//
// Copyright (c) 2026 Laurent Haas - F6FVY - MIT License, see LICENSE.txt
//
// The protocol is described in DESIGN.md. No global data: nothing to initialize.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <string>
#include <vector>
#include "UsbRelayBoard.h"

namespace
{
	const USHORT BOARD_VID = 0x16C0;
	const USHORT BOARD_PID = 0x05DF;
	const wchar_t PRODUCT_NAME[] = L"USBRelay";		// Followed by the number of relays
	const int MAX_RELAYS = 8;

	// Feature report: byte 0 is the report number, always 0
	const int REPORT_SIZE = 9;

	const BYTE CMD_ONE_ON = 0xFF;
	const BYTE CMD_ONE_OFF = 0xFD;
	const BYTE CMD_ALL_ON = 0xFE;
	const BYTE CMD_ALL_OFF = 0xFC;

	// An element of the list (hFile is then closed), or an open board
	struct Device : usb_relay_device_info
	{
		HANDLE hFile = INVALID_HANDLE_VALUE;
		std::wstring strPath;
		std::string strPathA;
		char szSerial[USB_RELAY_SERIAL_LENGTH + 1] = "";

		Device() { serial_number = szSerial; device_path = ""; type = 0; next = NULL; }
		~Device() { Close(); }

		void Close()
		{
			if (hFile != INVALID_HANDLE_VALUE)
				::CloseHandle(hFile);

			hFile = INVALID_HANDLE_VALUE;
		}

		BYTE Mask() const { return (BYTE) ((1 << type) - 1); }

	private:
		Device(const Device&);
		Device& operator=(const Device&);
	};

	Device* FromHandle(intptr_t handle)
	{
		return static_cast<Device*>(reinterpret_cast<usb_relay_device_info*>(handle));
	}

	intptr_t ToHandle(Device* pDevice)
	{
		return reinterpret_cast<intptr_t>(static_cast<usb_relay_device_info*>(pDevice));
	}

	HANDLE OpenPath(const std::wstring& strPath, DWORD dwAccess)
	{
		return ::CreateFileW(strPath.c_str(), dwAccess, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
	}

	// Without any access right: the other HID devices of the computer are not disturbed
	bool HasBoardIds(const std::wstring& strPath)
	{
		HANDLE hFile = OpenPath(strPath, 0);

		if (hFile == INVALID_HANDLE_VALUE)
			return false;

		HIDD_ATTRIBUTES attributes = { sizeof(attributes) };
		bool bOk = ::HidD_GetAttributes(hFile, &attributes)
			&& attributes.VendorID == BOARD_VID && attributes.ProductID == BOARD_PID;
		::CloseHandle(hFile);
		return bOk;
	}

	std::vector<std::wstring> FindBoardPaths()
	{
		std::vector<std::wstring> paths;
		GUID guid;
		::HidD_GetHidGuid(&guid);
		HDEVINFO hInfo = ::SetupDiGetClassDevsW(&guid, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);

		if (hInfo == INVALID_HANDLE_VALUE)
			return paths;

		SP_DEVICE_INTERFACE_DATA data = { sizeof(data) };

		for (DWORD i = 0; ::SetupDiEnumDeviceInterfaces(hInfo, NULL, &guid, i, &data); i++)
		{
			DWORD dwSize = 0;
			::SetupDiGetDeviceInterfaceDetailW(hInfo, &data, NULL, 0, &dwSize, NULL);

			if (dwSize < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W))
				continue;

			std::vector<BYTE> buffer(dwSize);
			SP_DEVICE_INTERFACE_DETAIL_DATA_W* pDetail = (SP_DEVICE_INTERFACE_DETAIL_DATA_W*) buffer.data();
			pDetail->cbSize = sizeof(*pDetail);		// 6 in 32 bits, 8 in 64 bits

			if (::SetupDiGetDeviceInterfaceDetailW(hInfo, &data, pDetail, dwSize, NULL, NULL) && HasBoardIds(pDetail->DevicePath))
				paths.push_back(pDetail->DevicePath);
		}

		::SetupDiDestroyDeviceInfoList(hInfo);
		return paths;
	}

	bool ReadReport(HANDLE hFile, BYTE (&report)[REPORT_SIZE])
	{
		ZeroMemory(report, REPORT_SIZE);
		return ::HidD_GetFeature(hFile, report, REPORT_SIZE) && report[0] == 0;
	}

	// Number of relays, from the product name. 0 if this is not a relay board.
	int ReadRelayCount(HANDLE hFile)
	{
		wchar_t szProduct[128] = L"";

		if (!::HidD_GetProductString(hFile, szProduct, sizeof(szProduct) - sizeof(wchar_t)))
			return 0;

		const size_t nLen = _countof(PRODUCT_NAME) - 1;

		if (wcslen(szProduct) != nLen + 1 || wcsncmp(szProduct, PRODUCT_NAME, nLen) != 0)
			return 0;

		int nRelays = szProduct[nLen] - L'0';
		return nRelays >= 1 && nRelays <= MAX_RELAYS ? nRelays : 0;
	}

	// Serial number: bytes 1 to 5, printable characters, then 0
	bool ReadSerial(HANDLE hFile, char (&szSerial)[USB_RELAY_SERIAL_LENGTH + 1])
	{
		BYTE report[REPORT_SIZE];

		if (!ReadReport(hFile, report) || report[1 + USB_RELAY_SERIAL_LENGTH] != 0)
			return false;

		for (int i = 0; i < USB_RELAY_SERIAL_LENGTH; i++)
		{
			if (report[1 + i] <= ' ' || report[1 + i] > '~')
				return false;

			szSerial[i] = (char) report[1 + i];
		}

		szSerial[USB_RELAY_SERIAL_LENGTH] = 0;
		return true;
	}

	// NULL if the device cannot be opened, or is not a relay board
	Device* OpenBoard(const std::wstring& strPath)
	{
		Device* pDevice = new Device;

		try
		{
			pDevice->strPath = strPath;

			for (wchar_t c : strPath)
				pDevice->strPathA += c < 0x80 ? (char) c : '?';

			pDevice->device_path = pDevice->strPathA.c_str();
		}
		catch (...)
		{
			delete pDevice;
			throw;
		}

		pDevice->hFile = OpenPath(strPath, GENERIC_READ | GENERIC_WRITE);

		if (pDevice->hFile != INVALID_HANDLE_VALUE)
		{
			pDevice->type = ReadRelayCount(pDevice->hFile);

			if (pDevice->type > 0 && ReadSerial(pDevice->hFile, pDevice->szSerial))
				return pDevice;
		}

		delete pDevice;
		return NULL;
	}

	void FreeList(usb_relay_device_info* pList)
	{
		while (pList)
		{
			usb_relay_device_info* pNext = pList->next;
			delete static_cast<Device*>(pList);
			pList = pNext;
		}
	}

	bool ReadState(Device* pDevice, BYTE& nState)
	{
		BYTE report[REPORT_SIZE];

		if (pDevice == NULL || pDevice->hFile == INVALID_HANDLE_VALUE || !ReadReport(pDevice->hFile, report))
			return false;

		nState = report[REPORT_SIZE - 1] & pDevice->Mask();
		return true;
	}

	// Sends a command, then checks on the board that the relays of nMask are in the state asked for
	int SendCommand(Device* pDevice, BYTE nCommand, BYTE nRelay, BYTE nMask, bool bOn)
	{
		if (pDevice == NULL || pDevice->hFile == INVALID_HANDLE_VALUE)
			return USB_RELAY_ERROR;

		BYTE report[REPORT_SIZE] = { 0, nCommand, nRelay };
		BYTE nState = 0;

		if (!::HidD_SetFeature(pDevice->hFile, report, REPORT_SIZE) || !ReadState(pDevice, nState))
			return USB_RELAY_ERROR;

		return (nState & nMask) == (bOn ? nMask : 0) ? USB_RELAY_OK : USB_RELAY_ERROR;
	}

	int SetOne(intptr_t handle, int nIndex, bool bOn)
	{
		Device* pDevice = FromHandle(handle);

		if (pDevice == NULL)
			return USB_RELAY_ERROR;

		if (nIndex < 1 || nIndex > pDevice->type)
			return USB_RELAY_BAD_INDEX;

		return SendCommand(pDevice, bOn ? CMD_ONE_ON : CMD_ONE_OFF, (BYTE) nIndex, (BYTE) (1 << (nIndex - 1)), bOn);
	}

	int SetAll(intptr_t handle, bool bOn)
	{
		Device* pDevice = FromHandle(handle);

		if (pDevice == NULL)
			return USB_RELAY_ERROR;

		return SendCommand(pDevice, bOn ? CMD_ALL_ON : CMD_ALL_OFF, 0, pDevice->Mask(), bOn);
	}
}

int usb_relay_init(void) { return 0; }
int usb_relay_exit(void) { return 0; }
int usb_relay_device_lib_version(void) { return 2; }

usb_relay_device_info* usb_relay_device_enumerate(void)
{
	usb_relay_device_info* pList = NULL;
	usb_relay_device_info** ppLast = &pList;

	// No C++ exception (out of memory) may leave the DLL
	try
	{
		for (const std::wstring& strPath : FindBoardPaths())
		{
			Device* pDevice = OpenBoard(strPath);

			if (pDevice == NULL)
				continue;

			pDevice->Close();
			*ppLast = pDevice;
			ppLast = &pDevice->next;
		}
	}
	catch (...)
	{
		FreeList(pList);
		return NULL;
	}

	return pList;
}

void usb_relay_device_free_enumerate(usb_relay_device_info* list)
{
	FreeList(list);
}

usb_relay_device_info* usb_relay_device_next_dev(usb_relay_device_info* device)
{
	return device ? device->next : NULL;
}

int usb_relay_list_serial_numbers(char* buffer, unsigned int size)
{
	usb_relay_device_info* pList = usb_relay_device_enumerate();
	int nCount = 0;
	unsigned int nPos = 0;
	bool bTooSmall = buffer && size == 0;

	if (buffer && size > 0)
		buffer[0] = 0;

	for (usb_relay_device_info* p = pList; p; p = p->next)
	{
		nCount++;

		if (buffer == NULL || bTooSmall)
			continue;

		// The space or the final 0 comes after each serial number
		if (size - nPos < USB_RELAY_SERIAL_LENGTH + 1)
		{
			bTooSmall = true;
			continue;
		}

		if (nPos > 0)
			buffer[nPos - 1] = ' ';

		memcpy(buffer + nPos, p->serial_number, USB_RELAY_SERIAL_LENGTH + 1);
		nPos += USB_RELAY_SERIAL_LENGTH + 1;
	}

	FreeList(pList);
	return bTooSmall ? -1 : nCount;
}

intptr_t usb_relay_device_open_with_serial_number(const char* serial_number, unsigned int length)
{
	if (serial_number == NULL || length != USB_RELAY_SERIAL_LENGTH)
		return 0;

	try
	{
		for (const std::wstring& strPath : FindBoardPaths())
		{
			Device* pDevice = OpenBoard(strPath);

			if (pDevice && memcmp(pDevice->szSerial, serial_number, length) == 0)
				return ToHandle(pDevice);

			delete pDevice;
		}
	}
	catch (...)
	{
	}

	return 0;
}

intptr_t usb_relay_device_open(usb_relay_device_info* device)
{
	if (device == NULL)
		return 0;

	try
	{
		return ToHandle(OpenBoard(static_cast<Device*>(device)->strPath));
	}
	catch (...)
	{
		return 0;
	}
}

void usb_relay_device_close(intptr_t handle)
{
	delete FromHandle(handle);
}

int usb_relay_device_get_num_relays(intptr_t handle)
{
	Device* pDevice = FromHandle(handle);
	return pDevice ? pDevice->type : 0;
}

const char* usb_relay_device_get_id_string(intptr_t handle)
{
	Device* pDevice = FromHandle(handle);
	return pDevice ? pDevice->szSerial : NULL;
}

int usb_relay_device_open_one_relay_channel(intptr_t handle, int index) { return SetOne(handle, index, true); }
int usb_relay_device_close_one_relay_channel(intptr_t handle, int index) { return SetOne(handle, index, false); }
int usb_relay_device_open_all_relay_channel(intptr_t handle) { return SetAll(handle, true); }
int usb_relay_device_close_all_relay_channel(intptr_t handle) { return SetAll(handle, false); }

int usb_relay_device_get_status(intptr_t handle, unsigned int* status)
{
	BYTE nState = 0;

	if (status == NULL || !ReadState(FromHandle(handle), nState))
		return USB_RELAY_ERROR;

	*status = nState;
	return USB_RELAY_OK;
}

int usb_relay_device_get_status_bitmap(intptr_t handle)
{
	BYTE nState = 0;
	return ReadState(FromHandle(handle), nState) ? nState : -1;
}
