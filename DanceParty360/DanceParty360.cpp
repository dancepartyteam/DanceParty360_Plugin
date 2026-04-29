//-----------------------------------------------------------------------------
//  DanceParty 360
//
//  Dev:
//			Byrom
// 
//-----------------------------------------------------------------------------

#include "stdafx.h"
#include "CoreHooks.h"
#include "Utilities.h"

const char* DP360Vers = "1.0.1";
HANDLE hDP360 = NULL;

// Replace with UDP server info
in_addr lsp_ip = { 185, 14, 92, 137 }; // 185.14.92.137
INT lsp_port = 19030;
const char lsp_description[XTITLE_SERVER_MAX_SERVER_INFO_LEN] = "UBILSP1"; // This should match the server name returned by the http side


HANDLE hXam;
BOOL bRunContinuous = TRUE;
BOOL bLoopHasComplete = FALSE;
BOOL bIsDevkit; // Set on plugin load
DWORD LastTitleId;

DWORD JustDance3 = 0x55530888;
DWORD JustDance4 = 0x555308B5;
DWORD JustDance2014 = 0x555308C1;
DWORD JustDance2015 = 0x555308CD; // SUPPORTED
DWORD JustDance2016 = 0x555308D3;
DWORD JustDance2017 = 0x555308D5;
DWORD JustDance2018 = 0x555308D7;
DWORD JustDance2019 = 0x555308D9;

#define LI_R3_1 0x38600001

VOID Initialise()
{
	hXam = GetModuleHandle(MODULE_XAM);

	// Sets a mount point based on where the plugin was loaded from
	if (MountPath(MOUNT_POINT, GetMountPath()) != 0) // Unused atm but can be used to write log files or access .ini files
	{
		Byrom_Dbg("Failed to set mount point!");
		return;
	}

	// Patch to enable insecure sockets for all titles without hook or sockpatch
	// Replace all xam calls to XexCheckExecutablePrivilege for insecure sockets with li r3 1 (38 60 00 01)
	if (bIsDevkit)
	{
		Byrom_Dbg("Applying patches to always allow insecure socket priv!");
		// 17489 Devkit 
		if (*(DWORD*)0x81861668 == 0x484ADD65) *(DWORD*)0x81861668 = LI_R3_1; // CXnSock::setsockopt
		if (*(DWORD*)0x818E526C == 0x4842A161) *(DWORD*)0x818E526C = LI_R3_1; // CXHttpConnection::Open
		if (*(DWORD*)0x819AEB0C == 0x483608C1) *(DWORD*)0x819AEB0C = LI_R3_1; // XampXAuthIsLocalSocketAllowed
	}
	else
	{
		Byrom_Dbg("Applying patches to always allow insecure socket priv!");
		// 17559 Retail
		if (*(DWORD*)0x817450D4 == 0x4832D181) *(DWORD*)0x817450D4 = LI_R3_1; // CXnSock::setsockopt
		if (*(DWORD*)0x81774590 == 0x482FDCC5) *(DWORD*)0x81774590 = LI_R3_1; // CXHttpConnection::Open
		if (*(DWORD*)0x81810084 == 0x482621D1) *(DWORD*)0x81810084 = LI_R3_1; // XampXAuthIsLocalSocketAllowed
	}

	

	while (bRunContinuous)
	{

		DWORD TitleID = XamGetCurrentTitleId();

		if (TitleID != LastTitleId)
		{
			LastTitleId = TitleID; // Set the last title id  to the current title id so we don't loop rechecking

			if (TitleID == JustDance2015) // JUST DANCE 2015
			{
				RegisterActiveServer(lsp_ip, lsp_port, lsp_description);

				PLDR_DATA_TABLE_ENTRY PLDR_JDxex = (PLDR_DATA_TABLE_ENTRY)*XexExecutableModuleHandle;
				switch (PLDR_JDxex->TimeDateStamp)
				{
				case 0x5425665B: //Name: default.xex, Timestamp : 5425665B, TID : 555308CD, MID : 116A37DF, Vers : 0.0.1.6,
				{
					Byrom_Dbg("Just Dance 2015 detected! Initialising patches & hooks...");

					// Replace with custom domain to handle http side. 
					// HTTP only NO HTTPS!
					// Ensure this is never longer than the original string!
					strcpy((char*)0x82060D60, "http://{env}hrbr-dev.ryuatelier.org/{version}\0"); // Originally: https://{env}api-ubiservices.ubi.com/{version}

					// Could resolve and use hooks here but this is easier
					*(QWORD*)0x82b22a40 = 0x386000004E800020; // Fake XNetConnect Success
					*(QWORD*)0x82b22a50 = 0x386000024E800020; // Fake XNetGetConnectStatus Connected

					SetupNetDllHooks();

					XNotify(L"DanceParty Initialised!");
					break;
				}
				default:
				{
					Byrom_Dbg("Unsupported Just Dance 2015 xex! TimeDateStamp: 0x%X", PLDR_JDxex->TimeDateStamp); // Print the timestamp so we can support this xex later if required.

					break;
				}
				}
			}
		}
		Sleep(500); // Add a slight delay to the check loop
	}
	bLoopHasComplete = TRUE;
}


BOOL APIENTRY DllMain(HANDLE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
	switch (ul_reason_for_call)
	{
	case DLL_PROCESS_ATTACH:
		hDP360 = hModule; // Store the handle for later use
		if (IsTrayOpen())
		{
			Byrom_Dbg("Plugin load aborted! Disc tray is open");
			bLoopHasComplete = TRUE; // Make sure we set this so we don't get stuck in a sleep loop when we unload (DLL_PROCESS_DETACH) in a sec.
			*(WORD*)((DWORD)hDP360 + 64) = 1;
			return FALSE;
		}

		bIsDevkit = *(DWORD*)0x8E038610 & 0x8000 ? FALSE : TRUE; // Simple devkit check
		Byrom_Dbg("v%s loaded! Running on %s kernel", DP360Vers, bIsDevkit ? "Devkit" : "Retail");
		ThreadMe((LPTHREAD_START_ROUTINE)Initialise);

		break;
	case DLL_THREAD_ATTACH:
		break;
	case DLL_THREAD_DETACH:
		break;
	case DLL_PROCESS_DETACH:
		bRunContinuous = FALSE; // Exit the continuous loop
		while (!bLoopHasComplete) // Wait for loop to complete
			Sleep(100);

		Sleep(500);
		Byrom_Dbg("Unloaded!");
		break;

	}
	return TRUE;
}
