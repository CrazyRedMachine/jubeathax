#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define DEBUG 0
extern "C" {
// This file is in the Windows DDK available from Microsoft.
#include <hidsdi.h>
#include <setupapi.h>
}

#include "io_hidbridge.h"

#define VID 0x6a62 //"jb"
#define PID 0x494F //"IO"
#define REPORTID_BOARD_UPDATE_MSG 0x07

static HANDLE g_device_handle;

typedef struct __attribute__((packed, aligned(1))) packed_data_s {
    uint8_t report_id;
    uint32_t note_data;
    cell_state_t cell_state;
    union {
        uint8_t raw[60] = {0};
        float ratio;
        scoredata_t *scoredata;
        uint32_t score;
    };
} packed_data_t;

static GUID hidclass_guid = {0x745a17a0, 0x74d3, 0x11d0, {0xb6, 0xfe, 0x00, 0xa0, 0xc9, 0x0f, 0x57, 0xda}};

static BOOLEAN get_device_path(char *lPath, uint16_t vid, uint16_t pid, int8_t mi)
{
    const GUID *guid = &hidclass_guid;
    HidD_GetHidGuid(&hidclass_guid);
// Get device interface info set handle
// for all devices attached to system
    HDEVINFO hDevInfo = SetupDiGetClassDevs(guid, NULL, NULL,  DIGCF_PRESENT | DIGCF_DEVICEINTERFACE); // Function class devices.
    if(hDevInfo == INVALID_HANDLE_VALUE)
        return FALSE;

// Retrieve a context structure for a device interface of a device information set.
    BYTE                             buf[1024];
    PSP_DEVICE_INTERFACE_DETAIL_DATA pspdidd = (PSP_DEVICE_INTERFACE_DETAIL_DATA)buf;
    SP_DEVICE_INTERFACE_DATA         spdid;
    SP_DEVINFO_DATA                  spdd;
    DWORD                            dwSize;
	char vidstr[64];
	char mistr[64];
	
	(void) pid; /* not used for now */
	//sprintf(vidpidstr, "vid_%04x&pid_%04x&mi_%02x", vid, pid, mi);
sprintf(vidstr, "vid_%04x&", vid);
if (mi != -1) sprintf(mistr, "&mi_%02x", mi);

	#if DEBUG == 1
printf("looking for substring %s in device path\r\n", vidstr);	
	#endif
    spdid.cbSize = sizeof(SP_DEVICE_INTERFACE_DATA);

// Iterate through all the interfaces and try to match one based on
// the device number.    
    for(DWORD i = 0; SetupDiEnumDeviceInterfaces(hDevInfo, NULL,guid, i, &spdid); i++)
    {
    // Get the device path.
        dwSize = 0;
        SetupDiGetDeviceInterfaceDetail(hDevInfo, &spdid, NULL, 0, &dwSize, NULL);
        if(dwSize == 0 || dwSize > sizeof(buf))
            continue;
        
        pspdidd->cbSize = sizeof(*pspdidd);
        ZeroMemory((PVOID)&spdd, sizeof(spdd));
        spdd.cbSize = sizeof(spdd);
        if(!SetupDiGetDeviceInterfaceDetail(hDevInfo, &spdid, pspdidd,
                                            dwSize, &dwSize, &spdd))
            continue;
        
	#if DEBUG == 1
printf("checking path %s... ", pspdidd->DevicePath);	
	#endif
	
        /* check if the device contains our wanted vid/pid */
 //       if ( strstr( pspdidd->DevicePath, vidpidstr ) == NULL )
        if ( strstr( pspdidd->DevicePath, vidstr ) == NULL || ((mi!= -1) && strstr( pspdidd->DevicePath, mistr ) == NULL) )
        {
			#if DEBUG == 1
			printf("that's not it.\r\n");
			#endif
            continue;
        }
#if DEBUG == 1
        printf("\r\nDevice found at %s\r\n", pspdidd->DevicePath);
#endif
        //copy devpath into lPath
        strcpy(lPath, pspdidd->DevicePath);
        SetupDiDestroyDeviceInfoList(hDevInfo);
        return TRUE;
     }
    SetupDiDestroyDeviceInfoList(hDevInfo);
    return FALSE;
}

/**
 * Initialize the g_hid_handle global variable
 * It will attempt to read paths from devicepath.dat file if it exists until it finds one which works.
 *
 * @return 0 on success, -1 on error
 */
int hid_open_device(HANDLE *device_handle, uint16_t vid, uint16_t pid, uint8_t mi){
    static uint8_t err_count = 0;
    char path[256];
	
    if (!get_device_path(path, vid, pid, mi))
    {
#if DEBUG == 1
        printf("\r\nDevice not detected (vid %04x pid %04x mi %02x).\r\n",vid,pid,mi);
#endif
        err_count++;
        if (err_count > 2){
            printf("Could not init device after multiple attempts. Exiting.\r\n");
            exit(1);
        }
        return -1;
    }
#if DEBUG == 1
        printf("\r\nDevice found (vid %04x pid %04x mi %02x).\r\n",vid,pid,mi);
#endif
    *device_handle = CreateFile(path, GENERIC_READ|GENERIC_WRITE, FILE_SHARE_READ|FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    
    if ( *device_handle == INVALID_HANDLE_VALUE )
    {
        printf("Could not open detected device (err = %lx).\r\n", GetLastError());
        return -1;
    }
    return 0;
}



int hid_set_feature_report_raw(HANDLE device_handle, const uint8_t *buf, uint8_t report_id, uint8_t nb_bytes)
{
    DWORD     bytesWritten = 0;
#if DEBUG == 1
	fprintf(stderr, "buf first byte %02x\n", buf[0]);
#endif	
	if (buf[0] != report_id)
		return -1;
	
    /* send HID Report */
	BOOL ret = HidD_SetFeature(device_handle, (uint8_t *)buf, nb_bytes);
	
#if DEBUG == 1
	if (ret) fprintf(stderr,"Feature report set successfully.\n");
	else fprintf(stderr,"Feature report failure with err = %ld\r\n", GetLastError());
#endif
	return 0; //best effort
}

//"Ju Pico": vid 0xcaba pid 0x0021

#pragma #region "EXPORTED FUNCTIONS"
extern "C" __declspec(dllexport) int io_plugin_get_api_version()
{
    return 1;
}

extern "C" __declspec(dllexport) uint32_t io_plugin_get_input()
{
    return 0;
}

extern "C" __declspec(dllexport) bool io_plugin_open_input()
{
    return false;
}

extern "C" __declspec(dllexport) bool io_plugin_open_output()
{
    return (hid_open_device(&g_device_handle, VID, PID, -1) == 0);
}

extern "C" __declspec(dllexport) bool io_plugin_init()
{
    return true;
}

extern "C" __declspec(dllexport) bool io_plugin_deinit()
{
    if (g_device_handle != NULL)
        CloseHandle(g_device_handle);

    return true;
}

extern "C" __declspec(dllexport) bool io_plugin_board_update(uint32_t note_data, cell_state_t new_status,
                                                             void *extra_data)
{
    /* pack the call data and send it as a feature report */
    packed_data_t packed_data = {0};
    packed_data.report_id = REPORTID_BOARD_UPDATE_MSG;
    packed_data.note_data = note_data;
    packed_data.cell_state = new_status;

    switch (new_status)
    {
    /* Button animation */
    case WAITING_FOR_PRESS:
    case MISSED:
    case OUTSIDE:
    case GOOD:
    case VERY_GOOD:
    case PERFECT:
        break;
    case LONG_TRAIL_DRAW_FIRST:
    case LONG_TRAIL_DRAW_CONT:
        break;

    /* Button presses */
    case PRESSED_OUTSIDE:
    case PRESSED_GOOD:
    case PRESSED_VERY_GOOD:
    case PRESSED_PERFECT:
        memcpy(packed_data.raw, extra_data, sizeof(scoredata_t));
        break;
    case LONG_NOTE_RELEASE_FIRST:
    case LONG_NOTE_RELEASE_CONT:
        break;
    case LONG_NOTE_MISS_FIRST:
    case LONG_NOTE_MISS_CONT:
        break;
    case LONG_TRAIL_UPDATE:
        packed_data.ratio = *(float *)extra_data;
        break;

    /* Preview before song start */
    case PREVIEW:
        break;

    /* End of song */
    case FINAL_SCORE:
    case FULL_COMBO_ANIM:
    case EXCELLENT_ANIM:
        packed_data.score = *(uint32_t *)extra_data;
        break;
    case FULL_COMBO:
        break;
    case EXCELLENT:
        break;
    case LEAVE_RESULT_SCREEN:
        break;

    /* Force off (after cooldown) */
    case INACTIVE:
	return true; // skip sending that one
        break;
    default:
        memcpy(packed_data.raw, extra_data, sizeof(packed_data.raw));
        break;
    }

    hid_set_feature_report_raw(g_device_handle, (uint8_t *)&packed_data, REPORTID_BOARD_UPDATE_MSG, 20);
    return true;
}

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved)
{
    switch (fdwReason)
    {
    case DLL_PROCESS_ATTACH:
        break;

    case DLL_THREAD_ATTACH:
        break;

    case DLL_THREAD_DETACH:
        break;

    case DLL_PROCESS_DETACH:
        break;
    }

    return TRUE;
}
