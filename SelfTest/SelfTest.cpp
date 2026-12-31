// SelfTest.cpp : test of the DLL without any board
//
// SelfTest.exe [dll]
//
// The functions of Windows that the DLL imports to find and access the HID devices are replaced
// in memory by fictitious ones, with five devices. The code of the DLL itself is the real one.
// Another DLL with the same functions (USB_RELAY_DEVICE.dll) can be given, to compare the traces.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <stdio.h>
#include <string>
#include "../UsbRelayBoard.h"

struct FakeDevice
{
	USHORT nVid, nPid;
	const wchar_t* pszProduct;
	const char* pszSerial;		// NULL: the reports cannot be read
	BYTE nState;
};

static FakeDevice g_devices[] =
{
	{ 0x046D, 0xC077, L"USB Mouse", NULL, 0 },
	{ 0x16C0, 0x05DF, L"USBRelay8", "BITFT", 0x05 },
	{ 0x16C0, 0x05DF, L"Other thing", "OTHER", 0 },		// These numbers are shared by many devices
	{ 0x16C0, 0x05DF, L"USBRelay2", "ABCDE", 0x02 },
	{ 0x16C0, 0x05DF, L"USBRelay4", NULL, 0 },
};

static const int DEVICES = _countof(g_devices);
static const INT_PTR FIRST_HANDLE = 0x7F001000;
static int g_nPresent = DEVICES;
static int g_nOpen = 0, g_nLists = 0, g_nFailures = 0;
static bool g_bUnplugged = false, g_bStuck = false;
static bool g_bOther = false;	// Another DLL: only the common functions are tested

static void Check(const char* pszWhat, bool bOk)
{
	printf("%s %s\n", bOk ? "OK  " : "FAIL", pszWhat);
	g_nFailures += !bOk;
}

static FakeDevice* Find(HANDLE hFile)
{
	INT_PTR n = ((INT_PTR) hFile - FIRST_HANDLE) / 8;
	return n >= 0 && n < DEVICES ? &g_devices[n] : NULL;
}

static HDEVINFO WINAPI FakeGetClassDevs(const GUID*, PCWSTR, HWND, DWORD) { g_nLists++; return (HDEVINFO) 0x1234; }
static BOOL WINAPI FakeDestroyList(HDEVINFO) { g_nLists--; return TRUE; }

static BOOL WINAPI FakeEnum(HDEVINFO, PSP_DEVINFO_DATA, const GUID*, DWORD dwIndex, PSP_DEVICE_INTERFACE_DATA pData)
{
	if (pData->cbSize != sizeof(SP_DEVICE_INTERFACE_DATA))
	{
		Check("cbSize of SP_DEVICE_INTERFACE_DATA", false);
		return FALSE;
	}

	pData->Reserved = dwIndex;
	return (int) dwIndex < g_nPresent;
}

static BOOL WINAPI FakeDetail(HDEVINFO, PSP_DEVICE_INTERFACE_DATA pData, PSP_DEVICE_INTERFACE_DETAIL_DATA_W pDetail,
	DWORD dwSize, PDWORD pdwRequired, PSP_DEVINFO_DATA)
{
	wchar_t szPath[32];
	swprintf_s(szPath, L"\\\\?\\fake#%d", (int) pData->Reserved);
	DWORD dwNeeded = (DWORD) (offsetof(SP_DEVICE_INTERFACE_DETAIL_DATA_W, DevicePath) + (wcslen(szPath) + 1) * sizeof(wchar_t));

	if (pdwRequired)
		*pdwRequired = dwNeeded;

	if (pDetail == NULL || dwSize < dwNeeded)
	{
		::SetLastError(ERROR_INSUFFICIENT_BUFFER);
		return FALSE;
	}

	// As Windows does: 6 in 32 bits, 8 in 64 bits
	if (pDetail->cbSize != (sizeof(void*) == 8 ? 8 : 6))
	{
		Check("cbSize of SP_DEVICE_INTERFACE_DETAIL_DATA", false);
		return FALSE;
	}

	wcscpy_s(pDetail->DevicePath, wcslen(szPath) + 1, szPath);
	return TRUE;
}

static HANDLE WINAPI FakeCreateFile(LPCWSTR pszPath, DWORD dwAccess, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE)
{
	int n = -1;

	// The mouse is reserved by Windows: no read nor write access
	if (swscanf_s(pszPath, L"\\\\?\\fake#%d", &n) != 1 || n < 0 || n >= g_nPresent || g_bUnplugged || (n == 0 && dwAccess != 0))
		return INVALID_HANDLE_VALUE;

	g_nOpen++;
	return (HANDLE) (FIRST_HANDLE + n * 8);
}

static BOOL WINAPI FakeCloseHandle(HANDLE hFile)
{
	if (Find(hFile) == NULL)
		return ::CloseHandle(hFile);

	g_nOpen--;
	return TRUE;
}

static BOOLEAN WINAPI FakeAttributes(HANDLE hFile, PHIDD_ATTRIBUTES pAttributes)
{
	pAttributes->VendorID = Find(hFile)->nVid;
	pAttributes->ProductID = Find(hFile)->nPid;
	return TRUE;
}

static BOOLEAN WINAPI FakeProduct(HANDLE hFile, PVOID pBuffer, ULONG nSize)
{
	return wcscpy_s((wchar_t*) pBuffer, nSize / sizeof(wchar_t), Find(hFile)->pszProduct) == 0;
}

static BOOLEAN WINAPI FakeGetFeature(HANDLE hFile, PVOID pBuffer, ULONG nSize)
{
	FakeDevice* p = Find(hFile);
	BYTE* pReport = (BYTE*) pBuffer;

	if (g_bUnplugged || p->pszSerial == NULL || nSize != 9 || pReport[0] != 0)
		return FALSE;

	memcpy(pReport + 1, p->pszSerial, 6);
	pReport[7] = 0;
	pReport[8] = p->nState;
	return TRUE;
}

static BOOLEAN WINAPI FakeSetFeature(HANDLE hFile, PVOID pBuffer, ULONG nSize)
{
	FakeDevice* p = Find(hFile);
	const BYTE* pReport = (const BYTE*) pBuffer;
	printf("     sent to %s:", p->pszSerial);

	for (ULONG i = 0; i < nSize; i++)
		printf(" %02X", pReport[i]);

	printf("\n");

	if (g_bUnplugged)
		return FALSE;

	if (g_bStuck)
		return TRUE;

	BYTE nAll = (BYTE) ((1 << (p->pszProduct[8] - '0')) - 1);
	BYTE nBit = (BYTE) (1 << (pReport[2] - 1));

	switch (pReport[1])
	{
		case 0xFF: p->nState |= nBit; break;
		case 0xFD: p->nState &= ~nBit; break;
		case 0xFE: p->nState = nAll; break;
		case 0xFC: p->nState = 0; break;
	}

	return TRUE;
}

static const struct { const char* pszName; void* pFake; } g_fakes[] =
{
	{ "SetupDiGetClassDevsW", (void*) FakeGetClassDevs },
	{ "SetupDiDestroyDeviceInfoList", (void*) FakeDestroyList },
	{ "SetupDiEnumDeviceInterfaces", (void*) FakeEnum },
	{ "SetupDiGetDeviceInterfaceDetailW", (void*) FakeDetail },
	{ "CreateFileW", (void*) FakeCreateFile },
	{ "CloseHandle", (void*) FakeCloseHandle },
	{ "HidD_GetAttributes", (void*) FakeAttributes },
	{ "HidD_GetProductString", (void*) FakeProduct },
	{ "HidD_GetFeature", (void*) FakeGetFeature },
	{ "HidD_SetFeature", (void*) FakeSetFeature },
};

// Replaces the functions in the import table of the DLL
static int Patch(HMODULE hDll)
{
	BYTE* pBase = (BYTE*) hDll;
	IMAGE_NT_HEADERS* pNt = (IMAGE_NT_HEADERS*) (pBase + ((IMAGE_DOS_HEADER*) pBase)->e_lfanew);
	IMAGE_IMPORT_DESCRIPTOR* pImport = (IMAGE_IMPORT_DESCRIPTOR*)
		(pBase + pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
	int nPatched = 0;

	for (; pImport->Name; pImport++)
	{
		IMAGE_THUNK_DATA* pName = (IMAGE_THUNK_DATA*) (pBase + pImport->OriginalFirstThunk);
		IMAGE_THUNK_DATA* pFunction = (IMAGE_THUNK_DATA*) (pBase + pImport->FirstThunk);

		for (; pName->u1.AddressOfData; pName++, pFunction++)
		{
			if (IMAGE_SNAP_BY_ORDINAL(pName->u1.Ordinal))
				continue;

			const char* pszName = (const char*) ((IMAGE_IMPORT_BY_NAME*) (pBase + pName->u1.AddressOfData))->Name;

			for (const auto& fake : g_fakes)
			{
				if (strcmp(pszName, fake.pszName) != 0)
					continue;

				DWORD dwOld;
				::VirtualProtect(&pFunction->u1.Function, sizeof(void*), PAGE_READWRITE, &dwOld);
				pFunction->u1.Function = (ULONG_PTR) fake.pFake;
				::VirtualProtect(&pFunction->u1.Function, sizeof(void*), dwOld, &dwOld);
				nPatched++;
			}
		}
	}

	return nPatched;
}

static HMODULE g_hDll;
#define FN(name) ((decltype(&name)) ::GetProcAddress(g_hDll, #name))

static void TestCommon()
{
	Check("lib_version", FN(usb_relay_device_lib_version)() == 2);
	Check("init", FN(usb_relay_init)() == 0);

	std::string strFound;
	usb_relay_device_info* pList = FN(usb_relay_device_enumerate)();

	for (usb_relay_device_info* p = pList; p; p = FN(usb_relay_device_next_dev)(p))
	{
		char sz[64];
		sprintf_s(sz, "%s:%d ", FN(usb_relay_device_get_id_string)((intptr_t) p), FN(usb_relay_device_get_num_relays)((intptr_t) p));
		strFound += sz;
		Check("the structure agrees with the functions", strcmp(p->serial_number, FN(usb_relay_device_get_id_string)((intptr_t) p)) == 0
			&& p->type == FN(usb_relay_device_get_num_relays)((intptr_t) p));
	}

	printf("     found: %s\n", strFound.c_str());
	Check("only the two valid boards are found", strFound == "BITFT:8 ABCDE:2 ");
	FN(usb_relay_device_free_enumerate)(pList);

	Check("unknown serial number", FN(usb_relay_device_open_with_serial_number)("ZZZZZ", 5) == 0);
	intptr_t h = FN(usb_relay_device_open_with_serial_number)("BITFT", 5);
	Check("open", h != 0);

	if (h == 0)
		return;

	unsigned int nStatus = 0;
	Check("8 relays", FN(usb_relay_device_get_num_relays)(h) == 8);
	Check("initial state", FN(usb_relay_device_get_status)(h, &nStatus) == 0 && nStatus == 0x05);
	Check("bitmap", FN(usb_relay_device_get_status_bitmap)(h) == 0x05);

	for (int i = 1; i <= 8; i++)
	{
		g_devices[1].nState = 0;
		Check("one relay ON", FN(usb_relay_device_open_one_relay_channel)(h, i) == 0 && g_devices[1].nState == (1 << (i - 1)));
		g_devices[1].nState = 0xFF;
		Check("one relay OFF", FN(usb_relay_device_close_one_relay_channel)(h, i) == 0 && g_devices[1].nState == (0xFF & ~(1 << (i - 1))));
	}

	Check("all ON", FN(usb_relay_device_open_all_relay_channel)(h) == 0 && g_devices[1].nState == 0xFF);
	Check("all OFF", FN(usb_relay_device_close_all_relay_channel)(h) == 0 && g_devices[1].nState == 0);
	Check("bitmap, all OFF", FN(usb_relay_device_get_status_bitmap)(h) == 0);
	Check("relay 9 refused", FN(usb_relay_device_open_one_relay_channel)(h, 9) != 0 && g_devices[1].nState == 0);
	Check("relay 0 refused", FN(usb_relay_device_open_one_relay_channel)(h, 0) != 0 && g_devices[1].nState == 0);

	g_bStuck = true;
	Check("command not executed by the board: error", FN(usb_relay_device_open_one_relay_channel)(h, 1) == 1);
	Check("same for all", FN(usb_relay_device_open_all_relay_channel)(h) == 1);
	g_bStuck = false;

	g_bUnplugged = true;
	Check("board unplugged: command", FN(usb_relay_device_open_one_relay_channel)(h, 1) == 1);
	Check("board unplugged: state", FN(usb_relay_device_get_status)(h, &nStatus) != 0);
	Check("board unplugged: bitmap", FN(usb_relay_device_get_status_bitmap)(h) < 0);
	g_bUnplugged = false;
	FN(usb_relay_device_close)(h);

	// Board with 2 relays
	h = FN(usb_relay_device_open_with_serial_number)("ABCDE", 5);
	Check("2 relays", h && FN(usb_relay_device_get_num_relays)(h) == 2);
	Check("2 relays: all ON", FN(usb_relay_device_open_all_relay_channel)(h) == 0 && g_devices[3].nState == 0x03);
	Check("2 relays: relay 2 OFF", FN(usb_relay_device_close_one_relay_channel)(h, 2) == 0 && g_devices[3].nState == 0x01);
	FN(usb_relay_device_close)(h);

	Check("exit", FN(usb_relay_exit)() == 0);
	Check("all the handles are closed", g_nOpen == 0 && g_nLists == 0);
}

static void TestOwn()
{
	auto pfnList = FN(usb_relay_list_serial_numbers);
	char sz[32] = "x";
	Check("list", pfnList(sz, sizeof(sz)) == 2 && strcmp(sz, "BITFT ABCDE") == 0);
	Check("list, exact size", pfnList(sz, 12) == 2 && strcmp(sz, "BITFT ABCDE") == 0);
	sz[11] = '#';
	Check("list, too small", pfnList(sz, 11) == -1 && sz[11] == '#');
	Check("list, size 0", pfnList(sz, 0) == -1);
	Check("list, count only", pfnList(NULL, 0) == 2);
	g_nPresent = 1;
	Check("no board: empty list", pfnList(sz, sizeof(sz)) == 0 && sz[0] == 0);
	Check("no board: NULL", FN(usb_relay_device_enumerate)() == NULL);
	g_nPresent = DEVICES;

	usb_relay_device_info* pList = FN(usb_relay_device_enumerate)();
	intptr_t h = FN(usb_relay_device_open)(pList);
	Check("a command on an element of the list is refused", FN(usb_relay_device_open_all_relay_channel)((intptr_t) pList) == 1);
	FN(usb_relay_device_free_enumerate)(pList);
	Check("the handle remains valid without the list", strcmp(FN(usb_relay_device_get_id_string)(h), "BITFT") == 0
		&& FN(usb_relay_device_open_one_relay_channel)(h, 3) == 0);
	Check("invalid relays: 2", FN(usb_relay_device_open_one_relay_channel)(h, 0) == 2
		&& FN(usb_relay_device_close_one_relay_channel)(h, 9) == 2 && FN(usb_relay_device_open_one_relay_channel)(h, -1) == 2);
	FN(usb_relay_device_close)(h);

	h = FN(usb_relay_device_open_with_serial_number)("ABCDE", 5);
	Check("relay 3 of 2", FN(usb_relay_device_open_one_relay_channel)(h, 3) == 2);
	g_devices[3].nState = 0xFE;
	Check("bits without relay are ignored", FN(usb_relay_device_get_status_bitmap)(h) == 0x02);
	FN(usb_relay_device_close)(h);

	Check("NULL arguments", FN(usb_relay_device_open_with_serial_number)(NULL, 5) == 0
		&& FN(usb_relay_device_open_with_serial_number)("BIT", 3) == 0 && FN(usb_relay_device_open)(NULL) == 0
		&& FN(usb_relay_device_open_one_relay_channel)(0, 1) == 1 && FN(usb_relay_device_close_all_relay_channel)(0) == 1
		&& FN(usb_relay_device_get_status)(0, NULL) == 1 && FN(usb_relay_device_get_status_bitmap)(0) == -1
		&& FN(usb_relay_device_get_num_relays)(0) == 0 && FN(usb_relay_device_get_id_string)(0) == NULL
		&& FN(usb_relay_device_next_dev)(NULL) == NULL);
	FN(usb_relay_device_close)(0);
	FN(usb_relay_device_free_enumerate)(NULL);
	Check("all the handles are closed", g_nOpen == 0 && g_nLists == 0);
}

int main(int argc, char** argv)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	g_bOther = argc > 1;
	g_hDll = ::LoadLibraryA(g_bOther ? argv[1] : "UsbRelayBoard.dll");

	if (g_hDll == NULL)
	{
		printf("The DLL cannot be loaded, error %u\n", ::GetLastError());
		return 1;
	}

	Check("functions replaced", Patch(g_hDll) >= _countof(g_fakes));
	TestCommon();

	if (!g_bOther)
		TestOwn();

	printf("%d bits, failures: %d\n", (int) sizeof(void*) * 8, g_nFailures);
	return g_nFailures != 0;
}
