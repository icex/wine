/*
 * Prints what a Windows program sees of a gamepad, one line each time it changes:
 *
 *   xinput    XInputGetState, polled
 *   gameinput IGameInput::GetCurrentReading, polled
 *   dinput    IDirectInputDevice8::GetDeviceState, polled
 *   hidget    HidD_GetInputReport, polled; Wine refuses it for pads that have XInput
 *   hid       ReadFile on the HID device, every report
 *   raw       WM_INPUT, every report
 *   mouse     WM_INPUT, "move" or the button flags
 *   click     WM_LBUTTONDOWN and WM_LBUTTONUP
 *   down      GetAsyncKeyState of the left button, polled
 *   key       WM_KEYDOWN and WM_KEYUP, to check that the keyboard is left alone
 *
 * run.py starts it, see there.
 */

#define COBJMACROS
#define DIRECTINPUT_VERSION 0x0800
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <xinput.h>
#include <dinput.h>
#include <hidsdi.h>
#include <setupapi.h>

static CRITICAL_SECTION print_cs;

/* prints a state if it is new, or always for apis that report events */
static void report( const char *api, const char *state, char *last, BOOL always )
{
    if (!always && !strcmp( last, state )) return;
    strcpy( last, state );
    EnterCriticalSection( &print_cs );
    printf( "%s %s\n", api, state );
    fflush( stdout );
    LeaveCriticalSection( &print_cs );
}

static void hex( char *out, const BYTE *data, UINT size )
{
    UINT i;
    for (i = 0; i < size && i < 100; i++) sprintf( out + i * 2, "%02x", data[i] );
    out[i * 2] = 0;
}

static void poll_xinput(void)
{
    static char last[512];
    char state[512];
    XINPUT_STATE xi;

    if (XInputGetState( 0, &xi )) strcpy( state, "none" );
    else sprintf( state, "buttons=%04x lt=%d rt=%d lx=%d ly=%d rx=%d ry=%d", xi.Gamepad.wButtons,
                  xi.Gamepad.bLeftTrigger, xi.Gamepad.bRightTrigger, xi.Gamepad.sThumbLX, xi.Gamepad.sThumbLY,
                  xi.Gamepad.sThumbRX, xi.Gamepad.sThumbRY );
    report( "xinput", state, last, FALSE );
}

/* the parts of IGameInput and IGameInputReading version 2 that are used here, by position */
struct gameinput { void *(**vtbl)(void); };
static const GUID IID_gameinput_v2 = {0xbbaa66d2,0x837a,0x40f7,{0xa3,0x03,0x91,0x7d,0x50,0x09,0x55,0xf4}};
#define GAMEPAD_KIND 0x00040000

static void poll_gameinput(void)
{
    static struct gameinput *input;
    static char last[512];
    static BOOL tried;
    struct { UINT buttons; float axes[6]; } pad = {0};
    struct gameinput *reading = NULL, *base;
    char state[512];

    if (!tried)
    {
        HRESULT (WINAPI *create)( struct gameinput ** ) = (void *)GetProcAddress( LoadLibraryA( "gameinput.dll" ), "GameInputCreate" );
        tried = TRUE;
        if (!create || create( &base ) < 0) return;
        ((HRESULT (WINAPI *)(void *, const GUID *, void **))base->vtbl[0])( base, &IID_gameinput_v2, (void **)&input );
    }
    if (!input) return;

    if (((HRESULT (WINAPI *)(void *, UINT, void *, void **))input->vtbl[4])( input, GAMEPAD_KIND, NULL, (void **)&reading ) < 0 || !reading)
        strcpy( state, "none" );
    else
    {
        ((bool (WINAPI *)(void *, void *))reading->vtbl[18])( reading, &pad );
        ((ULONG (WINAPI *)(void *))reading->vtbl[2])( reading );
        sprintf( state, "buttons=%08x lt=%.3f rt=%.3f lx=%.3f ly=%.3f rx=%.3f ry=%.3f", pad.buttons, pad.axes[0],
                 pad.axes[1], pad.axes[2], pad.axes[3], pad.axes[4], pad.axes[5] );
    }
    report( "gameinput", state, last, FALSE );
}

static void poll_button(void)
{
    static char last[8] = "0";

    report( "down", GetAsyncKeyState( VK_LBUTTON ) & 0x8000 ? "1" : "0", last, FALSE );
}

static IDirectInputDevice8W *joystick;

static BOOL CALLBACK enum_joystick( const DIDEVICEINSTANCEW *instance, void *context )
{
    IDirectInput8_CreateDevice( (IDirectInput8W *)context, &instance->guidInstance, &joystick, NULL );
    return joystick ? DIENUM_STOP : DIENUM_CONTINUE;
}

static void poll_dinput( HWND hwnd )
{
    static IDirectInput8W *dinput;
    static DWORD last_enum;
    static char last[512];
    char state[512], *pos;
    DIJOYSTATE js;
    UINT i;

    if (!dinput) DirectInput8Create( GetModuleHandleW( NULL ), DIRECTINPUT_VERSION, &IID_IDirectInput8W, (void **)&dinput, NULL );
    if (!joystick)
    {
        if (last_enum && GetTickCount() - last_enum < 300) return;
        last_enum = GetTickCount();
        IDirectInput8_EnumDevices( dinput, DI8DEVCLASS_GAMECTRL, enum_joystick, dinput, DIEDFL_ATTACHEDONLY );
        if (!joystick) return;
        IDirectInputDevice8_SetDataFormat( joystick, &c_dfDIJoystick );
        IDirectInputDevice8_SetCooperativeLevel( joystick, hwnd, DISCL_BACKGROUND | DISCL_NONEXCLUSIVE );
        IDirectInputDevice8_Acquire( joystick );
    }

    IDirectInputDevice8_Poll( joystick );
    if (FAILED( IDirectInputDevice8_GetDeviceState( joystick, sizeof(js), &js ) ))
    {
        IDirectInputDevice8_Release( joystick );
        joystick = NULL;
        report( "dinput", "none", last, FALSE );
        return;
    }
    pos = state + sprintf( state, "x=%ld y=%ld z=%ld rx=%ld ry=%ld rz=%ld slider=%ld pov=%ld buttons=", js.lX, js.lY, js.lZ, js.lRx,
                           js.lRy, js.lRz, js.rglSlider[0], js.rgdwPOV[0] );
    for (i = 0; i < 20; i++) *pos++ = js.rgbButtons[i] ? '1' : '0';
    *pos = 0;
    report( "dinput", state, last, FALSE );
}

static HANDLE open_hid( DWORD flags, UINT *size, BYTE *id )
{
    SP_DEVICE_INTERFACE_DATA iface = {.cbSize = sizeof(iface)};
    BYTE buffer[1024];
    SP_DEVICE_INTERFACE_DETAIL_DATA_W *detail = (void *)buffer;
    HANDLE file = INVALID_HANDLE_VALUE;
    HDEVINFO set;
    GUID guid;
    DWORD i;

    HidD_GetHidGuid( &guid );
    set = SetupDiGetClassDevsW( &guid, NULL, NULL, DIGCF_DEVICEINTERFACE | DIGCF_PRESENT );
    for (i = 0; SetupDiEnumDeviceInterfaces( set, NULL, &guid, i, &iface ); i++)
    {
        PHIDP_PREPARSED_DATA preparsed;
        HIDP_VALUE_CAPS values[64];
        USHORT count = 64;
        HIDP_CAPS caps;

        detail->cbSize = sizeof(*detail);
        if (!SetupDiGetDeviceInterfaceDetailW( set, &iface, detail, sizeof(buffer), NULL, NULL )) continue;
        file = CreateFileW( detail->DevicePath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                            OPEN_EXISTING, flags, NULL );
        if (file == INVALID_HANDLE_VALUE) continue;
        if (HidD_GetPreparsedData( file, &preparsed ))
        {
            BOOL found;
            HidP_GetCaps( preparsed, &caps );
            HidP_GetValueCaps( HidP_Input, values, &count, preparsed );
            *size = caps.InputReportByteLength;
            *id = count ? values[0].ReportID : 0;
            HidD_FreePreparsedData( preparsed );
            found = caps.UsagePage == 1 && (caps.Usage == 4 || caps.Usage == 5);
            if (found) break;
        }
        CloseHandle( file );
        file = INVALID_HANDLE_VALUE;
    }
    SetupDiDestroyDeviceInfoList( set );
    return file;
}

static DWORD WINAPI hid_thread( void *arg )
{
    static char last[1024];
    BYTE buffer[1024], id;
    char state[1024];
    HANDLE file;
    DWORD read;
    UINT size;

    for (;;)
    {
        if ((file = open_hid( 0, &size, &id )) == INVALID_HANDLE_VALUE)
        {
            Sleep( 100 );
            continue;
        }
        while (ReadFile( file, buffer, size, &read, NULL ))
        {
            hex( state, buffer, read );
            report( "hid", state, last, TRUE );
        }
        CloseHandle( file );
        report( "hid", "none", last, TRUE );
    }
    return 0;
}

static DWORD WINAPI hidget_thread( void *arg )
{
    static char last[1024];
    char state[1024];
    BYTE buffer[1024], id;
    HANDLE file;
    UINT size;

    for (;;)
    {
        if ((file = open_hid( 0, &size, &id )) == INVALID_HANDLE_VALUE)
        {
            Sleep( 100 );
            continue;
        }
        for (;;)
        {
            memset( buffer, 0, sizeof(buffer) );
            buffer[0] = id;
            if (!HidD_GetInputReport( file, buffer, size )) break;
            hex( state, buffer, size );
            report( "hidget", state, last, FALSE );
            Sleep( 10 );
        }
        CloseHandle( file );
        Sleep( 100 );
    }
    return 0;
}

static LRESULT CALLBACK window_proc( HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam )
{
    static char last[1024];
    char state[1024];

    if (msg == WM_INPUT)
    {
        BYTE buffer[2048];
        RAWINPUT *raw = (RAWINPUT *)buffer;
        UINT size = sizeof(buffer);
        if (GetRawInputData( (HRAWINPUT)lparam, RID_INPUT, raw, &size, sizeof(RAWINPUTHEADER) ) == ~0u)
            return DefWindowProcW( hwnd, msg, wparam, lparam );
        if (raw->header.dwType == RIM_TYPEHID)
        {
            hex( state, raw->data.hid.bRawData, raw->data.hid.dwSizeHid * raw->data.hid.dwCount );
            report( "raw", state, last, TRUE );
        }
        else if (raw->header.dwType == RIM_TYPEMOUSE)
        {
            if (raw->data.mouse.usButtonFlags) sprintf( state, "%x", raw->data.mouse.usButtonFlags );
            else strcpy( state, "move" );
            report( "mouse", state, last, TRUE );
        }
    }
    if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP)
        report( "click", msg == WM_LBUTTONDOWN ? "1" : "0", last, TRUE );
    if (msg == WM_KEYDOWN || msg == WM_KEYUP)
    {
        sprintf( state, "%s %02x", msg == WM_KEYDOWN ? "down" : "up", (UINT)wparam );
        report( "key", state, last, TRUE );
    }
    return DefWindowProcW( hwnd, msg, wparam, lparam );
}

int main(void)
{
    RAWINPUTDEVICE raw[3];
    WNDCLASSW wc = {.lpfnWndProc = window_proc, .lpszClassName = L"padtest", .hInstance = GetModuleHandleW( NULL )};
    HWND hwnd;
    MSG msg;

    InitializeCriticalSection( &print_cs );
    RegisterClassW( &wc );
    hwnd = CreateWindowW( L"padtest", L"padtest", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 640, 480, NULL, NULL, wc.hInstance, NULL );
    SetForegroundWindow( hwnd );
    SetFocus( hwnd );

    raw[0] = (RAWINPUTDEVICE){.usUsagePage = 1, .usUsage = 4, .dwFlags = RIDEV_INPUTSINK, .hwndTarget = hwnd};
    raw[1] = (RAWINPUTDEVICE){.usUsagePage = 1, .usUsage = 5, .dwFlags = RIDEV_INPUTSINK, .hwndTarget = hwnd};
    raw[2] = (RAWINPUTDEVICE){.usUsagePage = 1, .usUsage = 2, .dwFlags = RIDEV_INPUTSINK, .hwndTarget = hwnd};
    RegisterRawInputDevices( raw, 3, sizeof(*raw) );

    CloseHandle( CreateThread( NULL, 0, hid_thread, NULL, 0, NULL ) );
    CloseHandle( CreateThread( NULL, 0, hidget_thread, NULL, 0, NULL ) );

    for (;;)
    {
        while (PeekMessageW( &msg, NULL, 0, 0, PM_REMOVE ))
        {
            TranslateMessage( &msg );
            DispatchMessageW( &msg );
        }
        poll_xinput();
        poll_dinput( hwnd );
        poll_gameinput();
        poll_button();
        Sleep( 4 );
    }
}
