#include "stdafx.h"
#include "DanceParty360.h"
#include "Utilities.h"

XTITLE_SERVER_INFO activeServer;
WORD activeServerPort;

int NetDll_socketHook(XNCALLER_TYPE n, int af, int type, int protocol)
{
	/*
	int s = NetDll_socket(n, af, type, protocol); 
	if (n == 1 && protocol == 6) {
		BOOL b = TRUE;
		NetDll_setsockopt(n, s, SOL_SOCKET, 0x5801, (char*)&b, sizeof(BOOL));
	}
	*/
	
	int result = NetDll_socket(n, af, type, protocol);
	if (protocol == IPPROTO_UDP)
	{
		Byrom_Dbg("[NetDll_socketHook] Setting sockopt SO_GRANTINSECURE!");
		BOOL b = TRUE;
		if (NetDll_setsockopt(n, result, SOL_SOCKET, SO_GRANTINSECURE, (char*)&b, sizeof(BOOL)) != 0) // REQUIRED FOR RGH/JTAG!!!!!! Works without on Devkit (likely due to XNET_STARTUP_BYPASS_SECURITY)
			Byrom_Dbg("[NetDll_socketHook] NetDll_setsockopt SO_GRANTINSECURE FAILED!");
	}

	return result;
}

int NetDll_connectHook(XNCALLER_TYPE n, SOCKET s, const sockaddr* name, int namelen)
{
	if (n == 1) {
		((SOCKADDR_IN*)name)->sin_addr.S_un.S_addr = activeServer.inaServer.S_un.S_addr;
		((SOCKADDR_IN*)name)->sin_port = activeServerPort;
	}

	return NetDll_connect(n, s, name, namelen);
}

int NetDll_XNetStartupHook(XNCALLER_TYPE xnc, XNetStartupParams* xnsp)
{
	xnsp->cfgFlags |= XNET_STARTUP_BYPASS_SECURITY; // Pointless for RGH/JTAG but whatever...
	return NetDll_XNetStartup(xnc, xnsp);
}

int NetDll_XNetUnregisterInAddrHook(XNCALLER_TYPE xnc, IN_ADDR address) {
	if (address.S_un.S_addr == activeServer.inaServer.S_un.S_addr) 
	{
		return 0;
	}

	return NetDll_XNetUnregisterInAddr(xnc, address);
}

int NetDll_XNetServerToInAddrHook(XNCALLER_TYPE n, IN_ADDR address_in, DWORD title_id, IN_ADDR* address_out) {
	/*if (n == 1 && address_in.S_un.S_addr == activeServer.inaServer.S_un.S_addr
		) {
		// Skip the actual bollocks, assume sockpatch is enabled and just copy the IP.
		// If the game manually checks for a secure 0. address, this will die.
		// We'll solve that if it happens.
		address_out->S_un.S_addr = address_in.S_un.S_addr;
		return 0;
	}

	return NetDll_XNetServerToInAddr(n, address_in, title_id, address_out);
	*/

	*address_out = address_in;// Copy regular ip struct into the new struct without any converting

	//Byrom_Dbg("[NetDll_XNetServerToInAddr] Called! Secure IN_ADDR = S_un_b = %u.%u.%u.%u", address_out->S_un.S_un_b.s_b1, address_out->S_un.S_un_b.s_b2, address_out->S_un.S_un_b.s_b3, address_out->S_un.S_un_b.s_b4);
	return 0;
}

HANDLE lsp_enum_handle;
int enumeration_index;

int XamCreateEnumeratorHandleHook(DWORD user_index, HXAMAPP app_id, DWORD open_message, DWORD close_message, DWORD extra_size, DWORD item_count, DWORD flags, PHANDLE out_handle)
{
	int result = XamCreateEnumeratorHandle(user_index, app_id, open_message, close_message, extra_size, item_count, flags, out_handle);

	if (open_message == 0x58039) {
		lsp_enum_handle = *out_handle;
		enumeration_index = 0;
	}

	return result;

}


void RegisterActiveServer(in_addr address, WORD port, const char description[XTITLE_SERVER_MAX_SERVER_INFO_LEN]) {
	activeServer.inaServer.S_un.S_addr = address.S_un.S_addr;
	activeServerPort = port;
	memcpy(activeServer.szServerInfo, description, XTITLE_SERVER_MAX_SERVER_INFO_LEN);
}

int XamEnumerateHook(
	HANDLE hEnum,
	DWORD dwFlags,
	PDWORD pvBuffer,
	DWORD cbBuffer,
	PDWORD pcItemsReturned,
	PXOVERLAPPED pOverlapped
)
{
	if (
		hEnum == lsp_enum_handle
	) {
		//Byrom_Dbg("XamEnumerateHook(%d, %d, %d, %d, %d, %d)", hEnum, dwFlags, pvBuffer, cbBuffer, pcItemsReturned, pOverlapped);
		//Byrom_Dbg("XamEnumerateHook with handle %d", hEnum);
		//Byrom_Dbg("This is enumeration %d", enumeration_index);

		if (cbBuffer < sizeof(XTITLE_SERVER_INFO)) {
			Byrom_Dbg("XamEnumerateHook The buffer is too small! %d < %d", cbBuffer, sizeof(XTITLE_SERVER_INFO));
			return ERROR_INSUFFICIENT_BUFFER;
		}

		Byrom_Dbg("Copying LSP info from %X to buffer %X", &activeServer, pvBuffer);
		Byrom_Dbg("[Server Info] IP: %u.%u.%u.%u Description: %s", 
			activeServer.inaServer.S_un.S_un_b.s_b1,
			activeServer.inaServer.S_un.S_un_b.s_b2,
			activeServer.inaServer.S_un.S_un_b.s_b3,
			activeServer.inaServer.S_un.S_un_b.s_b4,
			activeServer.szServerInfo);
		memcpy(pvBuffer, &activeServer, sizeof(XTITLE_SERVER_INFO));

		int errorCode = enumeration_index == 0 ? 0 : ERROR_NO_MORE_FILES;

		enumeration_index = 1;

		if (pOverlapped) {
			/*Byrom_Dbg("overlapped with low = %d, high = %d, context = %d, error = %d, event = %d",
				pOverlapped->InternalLow,
				pOverlapped->InternalHigh,
				pOverlapped->InternalContext,
				pOverlapped->dwExtendedError,
				pOverlapped->hEvent
			);*/

			pOverlapped->InternalLow = errorCode;
			pOverlapped->InternalHigh = 1;
			pOverlapped->InternalContext = (ULONG_PTR)GetCurrentThread();
			pOverlapped->dwExtendedError = 0;

			/*Byrom_Dbg("Set overlapped to low = %d, high = %d, context = %d, error = %d, event = %d",
				pOverlapped->InternalLow,
				pOverlapped->InternalHigh,
				pOverlapped->InternalContext,
				pOverlapped->dwExtendedError,
				pOverlapped->hEvent
			);*/


			if (pOverlapped->hEvent) {
				Byrom_Dbg("Resetting event...");

				ResetEvent(pOverlapped->hEvent);
			}


			if (pOverlapped->hEvent) {
				Byrom_Dbg("Setting event...");

				SetEvent(pOverlapped->hEvent);
			}

			Byrom_Dbg("XamEnumerateHook finished!");

			return ERROR_IO_PENDING;
		}

		return errorCode;
	}

	return XamEnumerate(hEnum, dwFlags, pvBuffer, cbBuffer, pcItemsReturned, pOverlapped);
}

VOID SetupNetDllHooks()
{
	PatchModuleImport((PLDR_DATA_TABLE_ENTRY)*XexExecutableModuleHandle, "xam.xex", 12, (DWORD)NetDll_connectHook); // connect
	PatchModuleImport((PLDR_DATA_TABLE_ENTRY)*XexExecutableModuleHandle, "xam.xex", 3, (DWORD)NetDll_socketHook); // socket
	PatchModuleImport((PLDR_DATA_TABLE_ENTRY)*XexExecutableModuleHandle, "xam.xex", 51, (DWORD)NetDll_XNetStartupHook);
	PatchModuleImport((PLDR_DATA_TABLE_ENTRY)*XexExecutableModuleHandle, "xam.xex", 58, (DWORD)NetDll_XNetServerToInAddrHook);
	PatchModuleImport((PLDR_DATA_TABLE_ENTRY)*XexExecutableModuleHandle, "xam.xex", 63, (DWORD)NetDll_XNetUnregisterInAddrHook);

	PatchModuleImport((PLDR_DATA_TABLE_ENTRY)*XexExecutableModuleHandle, "xam.xex", 590, (DWORD)XamCreateEnumeratorHandleHook);
	PatchModuleImport((PLDR_DATA_TABLE_ENTRY)*XexExecutableModuleHandle, "xam.xex", 592, (DWORD)XamEnumerateHook);

}
