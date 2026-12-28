/*
 * Checks for memory that was read past its end, or never given back.
 *
 *   memory_test.exe NAME [PORT]     NAME is a function below, PORT that of server.py
 *
 * A leak shows as a number that grows with every round. Each such check first
 * does some rounds for what is only made once. Exit code 0 when all is well.
 */

#define COBJMACROS
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <winhttp.h>
#include <initguid.h>
#include <d3d11.h>
#include <gameinput.h>

static int failures, port;
#define ok( cond, ... ) do { if (!(cond)) { failures++; printf( "FAIL line %d: ", __LINE__ ); printf( __VA_ARGS__ ); } } while (0)

static void pump( int ms )
{
    DWORD end = GetTickCount() + ms;
    MSG msg;

    do
    {
        while (PeekMessageW( &msg, NULL, 0, 0, PM_REMOVE )) DispatchMessageW( &msg );
        Sleep( 1 );
    } while ((int)(end - GetTickCount()) > 0);
}

static int gdi_objects(void)
{
    ULONG_PTR handle;
    int count = 0;

    for (handle = 1; handle < 0x10000; handle++) if (GetObjectType( (HGDIOBJ)handle )) count++;
    return count;
}

static int handles(void)
{
    ULONG_PTR handle;
    int count = 0;
    DWORD flags;

    for (handle = 4; handle < 0x20000; handle += 4) if (GetHandleInformation( (HANDLE)handle, &flags )) count++;
    return count;
}

/* what is in use in all heaps, in KB */
static int heap_kb(void)
{
    HANDLE heaps[64];
    SIZE_T size = 0;
    DWORD i, count = GetProcessHeaps( ARRAYSIZE(heaps), heaps );

    for (i = 0; i < min( count, ARRAYSIZE(heaps) ); i++)
    {
        PROCESS_HEAP_ENTRY entry = { 0 };

        HeapLock( heaps[i] );
        while (HeapWalk( heaps[i], &entry )) if (entry.wFlags & PROCESS_HEAP_ENTRY_BUSY) size += entry.cbData;
        HeapUnlock( heaps[i] );
    }
    return size / 1024;
}

/* does 'rounds' of something twice; 'count' may grow by 'allowed' in the second half */
static void check_growth( const char *what, void (*round)( int ), int rounds, int (*count)(void), int allowed )
{
    int i, before, after;

    for (i = 0; i < rounds; i++) round( i );
    pump( 300 );
    before = count();
    for (i = 0; i < rounds; i++) round( i );
    pump( 300 );
    after = count();
    printf( "%s: %d, and %d after %d more rounds\n", what, before, after, rounds );
    ok( after - before <= allowed, "%s grew by %d\n", what, after - before );
}

/* a plain HTTP connection that breaks in the middle of the answer */
static void test_http(void)
{
    static const char *const paths[] = { "reset", "silent" };
    static BYTE buffer[0x10000];
    HINTERNET session, connection, request;
    DWORD available, size, i, total;
    WCHAR path[16];
    int kind, again;
    BOOL ret;

    session = WinHttpOpen( L"test", WINHTTP_ACCESS_TYPE_NO_PROXY, NULL, NULL, 0 );
    WinHttpSetTimeouts( session, 3000, 3000, 3000, 1000 );
    connection = WinHttpConnect( session, L"127.0.0.1", port, 0 );
    for (kind = 0; kind < ARRAYSIZE(paths); kind++) for (again = 0; again < 2; again++)
    {
        swprintf( path, ARRAYSIZE(path), L"/%hs", paths[kind] );
        request = WinHttpOpenRequest( connection, L"GET", path, NULL, NULL, NULL, 0 );
        ret = WinHttpSendRequest( request, NULL, 0, NULL, 0, 0, 0 ) && WinHttpReceiveResponse( request, NULL );
        ok( ret, "%s: no answer, error %lu\n", paths[kind], GetLastError() );

        /* the server sends 100 times an A */
        for (i = total = 0; i < 6; i++)
        {
            available = 0;
            ret = WinHttpQueryDataAvailable( request, &available );
            printf( "%s: %s, %lu bytes\n", paths[kind], ret ? "ok" : "failed", available );
            ok( available <= 100, "%s: %lu bytes available\n", paths[kind], available );
            if (!ret && again) break;
            if (!ret) continue;
            if (!available) break;
            memset( buffer, 0xcc, sizeof(buffer) );
            size = 0;
            WinHttpReadData( request, buffer, min( available, sizeof(buffer) ), &size );
            total += size;
            ok( total <= 100, "%s: %lu bytes read\n", paths[kind], total );
            fflush( stdout );
            if (total > 100) break;
        }
        if (again)
        {
            /* sends the same request once more, which first reads the rest of the old answer */
            ret = WinHttpSendRequest( request, NULL, 0, NULL, 0, 0, 0 ) && WinHttpReceiveResponse( request, NULL );
            printf( "%s: sent again, %s\n", paths[kind], ret ? "ok" : "failed" );
        }
        WinHttpCloseHandle( request );
    }
    WinHttpCloseHandle( connection );
    WinHttpCloseHandle( session );
}

/* data right behind the handshake of a server whose certificate is refused */
static HINTERNET tls_connection;

static void refused_round( int i )
{
    HINTERNET request = WinHttpOpenRequest( tls_connection, L"GET", L"/", NULL, NULL, NULL, WINHTTP_FLAG_SECURE );
    BOOL ret = WinHttpSendRequest( request, NULL, 0, NULL, 0, 0, 0 );

    if (!i) ok( !ret, "the certificate was taken\n" );
    WinHttpCloseHandle( request );
}

static void test_refused(void)
{
    HINTERNET session = WinHttpOpen( L"test", WINHTTP_ACCESS_TYPE_NO_PROXY, NULL, NULL, 0 );

    tls_connection = WinHttpConnect( session, L"127.0.0.1", port + 1, 0 );
    check_growth( "memory in KB", refused_round, 1500, heap_kb, 200 );
    WinHttpCloseHandle( tls_connection );
    WinHttpCloseHandle( session );
}

/* more data right behind the handshake than one TLS record holds */
static void test_early(void)
{
    DWORD flags = SECURITY_FLAG_IGNORE_UNKNOWN_CA | SECURITY_FLAG_IGNORE_CERT_CN_INVALID |
                  SECURITY_FLAG_IGNORE_CERT_DATE_INVALID | SECURITY_FLAG_IGNORE_CERT_WRONG_USAGE;
    static BYTE buffer[0x10000];
    HINTERNET session, connection, request;
    DWORD size, total, i, round;
    BOOL ret;

    session = WinHttpOpen( L"test", WINHTTP_ACCESS_TYPE_NO_PROXY, NULL, NULL, 0 );
    connection = WinHttpConnect( session, L"127.0.0.1", port + 2, 0 );
    for (round = 0; round < 20 && !failures; round++)
    {
        request = WinHttpOpenRequest( connection, L"GET", L"/", NULL, NULL, NULL, WINHTTP_FLAG_SECURE );
        WinHttpSetOption( request, WINHTTP_OPTION_SECURITY_FLAGS, &flags, sizeof(flags) );
        ret = WinHttpSendRequest( request, NULL, 0, NULL, 0, 0, 0 ) && WinHttpReceiveResponse( request, NULL );
        ok( ret, "no answer, error %lu\n", GetLastError() );
        ok( HeapValidate( GetProcessHeap(), 0, NULL ), "the heap is damaged\n" );
        for (total = 0; ret && WinHttpReadData( request, buffer, sizeof(buffer), &size ) && size; total += size)
            for (i = 0; i < size; i++) if (buffer[i] != (BYTE)((total + i) % 251)) { ok( 0, "wrong byte at %lu\n", total + i ); break; }
        ok( total == 40000, "%lu bytes read\n", total );
        WinHttpCloseHandle( request );
    }
    WinHttpCloseHandle( connection );
    WinHttpCloseHandle( session );
}

/* a TLS record that says it is longer than any can be */
static void test_record(void)
{
    DWORD flags = SECURITY_FLAG_IGNORE_UNKNOWN_CA | SECURITY_FLAG_IGNORE_CERT_CN_INVALID |
                  SECURITY_FLAG_IGNORE_CERT_DATE_INVALID | SECURITY_FLAG_IGNORE_CERT_WRONG_USAGE;
    HINTERNET session, connection, request;
    BOOL ret;

    session = WinHttpOpen( L"test", WINHTTP_ACCESS_TYPE_NO_PROXY, NULL, NULL, 0 );
    WinHttpSetTimeouts( session, 3000, 3000, 3000, 3000 );
    connection = WinHttpConnect( session, L"127.0.0.1", port + 3, 0 );
    request = WinHttpOpenRequest( connection, L"GET", L"/", NULL, NULL, NULL, WINHTTP_FLAG_SECURE );
    WinHttpSetOption( request, WINHTTP_OPTION_SECURITY_FLAGS, &flags, sizeof(flags) );
    ret = WinHttpSendRequest( request, NULL, 0, NULL, 0, 0, 0 );
    ok( ret, "no connection, error %lu\n", GetLastError() );
    ret = WinHttpReceiveResponse( request, NULL );
    ok( !ret, "an answer\n" );
    printf( "error %lu\n", GetLastError() );
    WinHttpCloseHandle( request );
    WinHttpCloseHandle( connection );
    WinHttpCloseHandle( session );
}

static HWND window;

static HWND create_window(void)
{
    WNDCLASSW class = { .lpfnWndProc = DefWindowProcW, .lpszClassName = L"memory_test" };
    HWND hwnd;

    RegisterClassW( &class );
    hwnd = CreateWindowW( class.lpszClassName, L"test", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 10, 10, 640, 480, 0, 0, 0, 0 );
    pump( 300 );
    return hwnd;
}

static void icon_round( int i )
{
    LPARAM icon = (LPARAM)LoadIconW( NULL, (const WCHAR *)(i & 1 ? IDI_ERROR : IDI_WARNING) );
    SendMessageW( window, WM_SETICON, ICON_BIG, icon );
}

static void test_icon(void)
{
    window = create_window();
    check_growth( "GDI objects", icon_round, 100, gdi_objects, 5 );
}

/* windows of which Direct3D draws the inside, as those of games */
static IDXGISwapChain *swapchain;

static void resize_round( int i )
{
    SetWindowPos( window, 0, 10, 10, 640 + i % 5 * 40, 480 + i % 3 * 30, SWP_NOZORDER );
    IDXGISwapChain_ResizeBuffers( swapchain, 0, 0, 0, DXGI_FORMAT_UNKNOWN, 0 );
    IDXGISwapChain_Present( swapchain, 0, 0 );
    pump( 10 );
}

static void hide_round( int i )
{
    ShowWindow( window, SW_HIDE );
    pump( 5 );
    ShowWindow( window, SW_SHOW );
    IDXGISwapChain_Present( swapchain, 0, 0 );
    pump( 10 );
}

static void test_surface(void)
{
    DXGI_SWAP_CHAIN_DESC desc = { .BufferCount = 2, .SampleDesc.Count = 1, .Windowed = TRUE };
    ID3D11DeviceContext *context;
    ID3D11Device *device;
    HRESULT hr;

    window = create_window();
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = window;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    hr = D3D11CreateDeviceAndSwapChain( NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION,
                                        &desc, &swapchain, &device, NULL, &context );
    ok( hr == S_OK, "no Direct3D, %#lx\n", hr );
    if (hr != S_OK) return;
    check_growth( "GDI objects, new sizes", resize_round, 60, gdi_objects, 10 );
    check_growth( "GDI objects, hidden and shown", hide_round, 60, gdi_objects, 10 );
}

static void mode_round( int i )
{
    DEVMODEW mode = { .dmSize = sizeof(mode) };

    mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
    mode.dmPelsWidth = i & 1 ? 800 : 1024;
    mode.dmPelsHeight = i & 1 ? 600 : 768;
    i = ChangeDisplaySettingsW( &mode, CDS_FULLSCREEN );
    ok( !i, "no other display mode, %d\n", i );
    ChangeDisplaySettingsW( NULL, 0 );
}

static void test_modes(void)
{
    window = create_window();
    check_growth( "handles", mode_round, 20, handles, 10 );
}

/* the height of a title bar when the font for it cannot be measured, without FreeType */
static void test_caption(void)
{
    NONCLIENTMETRICSW metrics = { sizeof(metrics) };
    int i, caption;

    /* several times, as wrong values come from what was on the stack before */
    for (i = 0; i < 3; i++)
    {
        SystemParametersInfoW( SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0 );
        caption = GetSystemMetrics( SM_CYCAPTION );
        printf( "title bar %d and %d, small %d, menu %d\n", caption, metrics.iCaptionHeight,
                metrics.iSmCaptionHeight, metrics.iMenuHeight );
        ok( caption > 0 && caption < 200, "title bar %d\n", caption );
        ok( metrics.iCaptionHeight > 0 && metrics.iCaptionHeight < 200, "title bar %d\n", metrics.iCaptionHeight );
        ok( metrics.iSmCaptionHeight > 0 && metrics.iSmCaptionHeight < 200, "small title bar %d\n", metrics.iSmCaptionHeight );
        ok( metrics.iMenuHeight > 0 && metrics.iMenuHeight < 200, "menu %d\n", metrics.iMenuHeight );
    }
}

/* report descriptors that end in the middle of an item, right before memory that cannot be read */
static void test_hid(void)
{
    static const BYTE descriptors[][4] = { { 3, 0x05, 0x01, 0x09 }, { 1, 0xc1 }, { 2, 0xa1, 0xc3 }, { 3, 0x05, 0x01, 0x0b } };
    LONG (WINAPI *get_description)( void *, ULONG, DWORD, void * );
    BYTE *memory, desc[256], size;
    SYSTEM_INFO info;
    DWORD old, i;

    get_description = (void *)GetProcAddress( LoadLibraryW( L"C:\\windows\\system32\\drivers\\hidparse.sys" ), "HidP_GetCollectionDescription" );
    ok( !!get_description, "no hidparse.sys, error %lu\n", GetLastError() );
    if (!get_description) return;
    GetSystemInfo( &info );
    memory = VirtualAlloc( NULL, 2 * info.dwPageSize, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE );
    VirtualProtect( memory + info.dwPageSize, info.dwPageSize, PAGE_NOACCESS, &old );
    for (i = 0; i < ARRAYSIZE(descriptors); i++)
    {
        size = descriptors[i][0];
        printf( "descriptor %lu\n", i );
        fflush( stdout );
        memcpy( memory + info.dwPageSize - size, descriptors[i] + 1, size );
        memset( desc, 0, sizeof(desc) );
        get_description( memory + info.dwPageSize - size, size, 1 /* PagedPool */, desc );
    }
}

/* a program that unloads GameInput after it has read the mouse */
static void test_gameinput(void)
{
    HRESULT (WINAPI *create)( IGameInput_v0 ** );
    HMODULE module = LoadLibraryW( L"gameinput.dll" );
    IGameInputReading_v2 *reading = NULL;
    GameInputMouseState_v2 state;
    IGameInput_v0 *input0 = NULL;
    IGameInput_v2 *input = NULL;
    HWND raw;

    create = (void *)GetProcAddress( module, "GameInputCreate" );
    ok( create && create( &input0 ) == S_OK, "no GameInput; set WINE_GAMEINPUT=1\n" );
    if (!input0) return;
    IGameInput_v0_QueryInterface( input0, &IID_IGameInput_v2, (void **)&input );
    IGameInput_v2_GetCurrentReading( input, GameInputKindMouse, NULL, &reading );
    ok( !!reading, "no reading of the mouse\n" );
    if (reading)
    {
        IGameInputReading_v2_GetMouseState( reading, &state );
        IGameInputReading_v2_Release( reading );
    }
    IGameInput_v2_Release( input );
    IGameInput_v0_Release( input0 );
    FreeLibrary( module );

    raw = FindWindowExW( HWND_MESSAGE, 0, L"xodus_gameinput_raw", 0 );
    ok( !!raw, "no window for the mouse\n" );
    fflush( stdout );
    PostMessageW( raw, WM_USER, 0, 0 );
    Sleep( 500 );
    ok( IsWindow( raw ), "the window for the mouse is gone\n" );
}

int main( int argc, char **argv )
{
    static const struct { const char *name; void (*func)(void); } tests[] =
    {
        { "http", test_http },
        { "refused", test_refused },
        { "early", test_early },
        { "record", test_record },
        { "icon", test_icon },
        { "surface", test_surface },
        { "modes", test_modes },
        { "caption", test_caption },
        { "hid", test_hid },
        { "gameinput", test_gameinput },
    };
    int i;

    if (argc > 2) port = atoi( argv[2] );
    for (i = 0; argc > 1 && i < ARRAYSIZE(tests); i++)
    {
        if (strcmp( argv[1], tests[i].name )) continue;
        tests[i].func();
        printf( "%s: %s\n", argv[1], failures ? "FAILED" : "ok" );
        fflush( stdout );
        ExitProcess( !!failures );
    }
    printf( "usage: memory_test.exe NAME [PORT]\n" );
    return 2;
}
