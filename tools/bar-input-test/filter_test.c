/*
 * Checks dlls/winebus.sys/pad_filter.c against the report descriptors of pads
 * that the virtual pads of run.py cannot stand in for. The descriptors go
 * through Wine's own hidparse.sys. Links with the pad_filter.o of the build.
 */

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <ntstatus.h>
#define WIN32_NO_STATUS
#include <windows.h>
#include <winternl.h>
#include <hidusage.h>
#include <ddk/wdm.h>
#include <ddk/hidpddi.h>
#include "../../dlls/winebus.sys/pad_filter.h"

static int failures;
#define ok( cond, ... ) do { if (!(cond)) { failures++; printf( "FAIL line %d: ", __LINE__ ); printf( __VA_ARGS__ ); printf( "\n" ); } } while (0)

static NTSTATUS (WINAPI *get_description)( PHIDP_REPORT_DESCRIPTOR, ULONG, POOL_TYPE, HIDP_DEVICE_DESC * );
static DWORD (WINAPI *crc32)( DWORD, const BYTE *, INT );

/* DualShock 4: report 1 as over USB, and the vendor report 0x11 of Bluetooth */
static const BYTE dualshock4[] =
{
    0x05,0x01, 0x09,0x05, 0xa1,0x01, 0x85,0x01,
    0x09,0x30, 0x09,0x31, 0x09,0x32, 0x09,0x35, 0x15,0x00, 0x26,0xff,0x00, 0x75,0x08, 0x95,0x04, 0x81,0x02,
    0x09,0x39, 0x15,0x00, 0x25,0x07, 0x35,0x00, 0x46,0x3b,0x01, 0x65,0x14, 0x75,0x04, 0x95,0x01, 0x81,0x42, 0x65,0x00,
    0x05,0x09, 0x19,0x01, 0x29,0x0e, 0x15,0x00, 0x25,0x01, 0x75,0x01, 0x95,0x0e, 0x81,0x02,
    0x06,0x00,0xff, 0x09,0x20, 0x75,0x06, 0x95,0x01, 0x15,0x00, 0x25,0x7f, 0x81,0x02,
    0x05,0x01, 0x09,0x33, 0x09,0x34, 0x15,0x00, 0x26,0xff,0x00, 0x75,0x08, 0x95,0x02, 0x81,0x02,
    0x06,0x00,0xff, 0x09,0x21, 0x95,0x36, 0x81,0x02,
    0x85,0x11, 0x09,0x20, 0x95,0x4d, 0x81,0x02,
    0xc0,
};

/* DualSense: report 1 as over USB, and the vendor report 0x31 of Bluetooth */
static const BYTE dualsense[] =
{
    0x05,0x01, 0x09,0x05, 0xa1,0x01, 0x85,0x01,
    0x09,0x30, 0x09,0x31, 0x09,0x32, 0x09,0x35, 0x09,0x33, 0x09,0x34,
    0x15,0x00, 0x26,0xff,0x00, 0x75,0x08, 0x95,0x06, 0x81,0x02,
    0x06,0x00,0xff, 0x09,0x20, 0x95,0x01, 0x81,0x02,
    0x05,0x01, 0x09,0x39, 0x15,0x00, 0x25,0x07, 0x35,0x00, 0x46,0x3b,0x01, 0x65,0x14, 0x75,0x04, 0x95,0x01, 0x81,0x42, 0x65,0x00,
    0x05,0x09, 0x19,0x01, 0x29,0x0f, 0x15,0x00, 0x25,0x01, 0x75,0x01, 0x95,0x0f, 0x81,0x02,
    0x06,0x00,0xff, 0x09,0x21, 0x95,0x0d, 0x81,0x02,
    0x09,0x22, 0x15,0x00, 0x26,0xff,0x00, 0x75,0x08, 0x95,0x34, 0x81,0x02,
    0x85,0x31, 0x09,0x23, 0x95,0x4d, 0x81,0x02,
    0xc0,
};

/* Xbox pad over Bluetooth: 16 bit sticks, ten bit triggers on the simulation page */
static const BYTE xbox_bluetooth[] =
{
    0x05,0x01, 0x09,0x05, 0xa1,0x01, 0x85,0x01,
    0x09,0x30, 0x09,0x31, 0x09,0x32, 0x09,0x35, 0x15,0x00, 0x27,0xff,0xff,0x00,0x00, 0x75,0x10, 0x95,0x04, 0x81,0x02,
    0x05,0x02, 0x09,0xc5, 0x09,0xc4, 0x15,0x00, 0x26,0xff,0x03, 0x75,0x0a, 0x95,0x02, 0x81,0x02,
    0x75,0x04, 0x95,0x01, 0x81,0x03,
    0x05,0x01, 0x09,0x39, 0x15,0x01, 0x25,0x08, 0x75,0x04, 0x95,0x01, 0x81,0x42, 0x81,0x03,
    0x05,0x09, 0x19,0x01, 0x29,0x0f, 0x15,0x00, 0x25,0x01, 0x75,0x01, 0x95,0x0f, 0x81,0x02, 0x95,0x01, 0x81,0x03,
    0xc0,
};

/* No report id, all six axes unsigned */
static const BYTE six_axes[] =
{
    0x05,0x01, 0x09,0x04, 0xa1,0x01,
    0x09,0x30, 0x09,0x31, 0x09,0x32, 0x09,0x33, 0x09,0x34, 0x09,0x35, 0x09,0x36,
    0x15,0x00, 0x26,0xff,0x00, 0x75,0x08, 0x95,0x07, 0x81,0x02,
    0x05,0x09, 0x19,0x01, 0x29,0x08, 0x15,0x00, 0x25,0x01, 0x75,0x01, 0x95,0x08, 0x81,0x02,
    0xc0,
};

/* As bus_sdl.c describes a device without a mapping: a joystick, with the kind of device in it */
#define SDL_AXIS( usage ) 0x05,0x01, 0x09,usage, 0x16,0x00,0x80, 0x26,0xff,0x7f, 0x75,0x20, 0x95,0x01, 0x81,0x02
#define SDL_BUTTONS 0x05,0x09, 0x19,0x01, 0x29,0x08, 0x15,0x00, 0x25,0x01, 0x75,0x01, 0x95,0x08, 0x81,0x02, 0xc0, 0xc0
static const BYTE sdl_joystick[] =
{
    0x05,0x01, 0x09,0x04, 0xa1,0x01, 0x05,0x01, 0x09,0x04, 0xa1,0x00, 0x85,0x01,
    SDL_AXIS( 0x30 ), SDL_AXIS( 0x31 ), SDL_AXIS( 0x32 ), SDL_AXIS( 0x33 ), SDL_AXIS( 0x34 ), SDL_AXIS( 0x35 ), SDL_BUTTONS
};
static const BYTE sdl_flight_stick[] =
{
    0x05,0x01, 0x09,0x04, 0xa1,0x01, 0x05,0x02, 0x09,0x01, 0xa1,0x00, 0x85,0x01,
    SDL_AXIS( 0x30 ), SDL_AXIS( 0x31 ), SDL_AXIS( 0x32 ), SDL_AXIS( 0x33 ), SDL_AXIS( 0x34 ), SDL_AXIS( 0x35 ), SDL_BUTTONS
};
static const BYTE sdl_wheel[] =
{
    0x05,0x01, 0x09,0x04, 0xa1,0x01, 0x05,0x02, 0x09,0x02, 0xa1,0x00, 0x85,0x01,
    SDL_AXIS( 0x30 ), SDL_AXIS( 0x31 ), SDL_AXIS( 0x32 ), SDL_AXIS( 0x35 ), SDL_BUTTONS
};
/* the same axes, when SDL doesn't say that it is a wheel */
static const BYTE sdl_g920[] =
{
    0x05,0x01, 0x09,0x04, 0xa1,0x01, 0x05,0x01, 0x09,0x04, 0xa1,0x00, 0x85,0x01,
    SDL_AXIS( 0x30 ), SDL_AXIS( 0x31 ), SDL_AXIS( 0x32 ), SDL_AXIS( 0x35 ), SDL_BUTTONS
};

/* A wheel with pedals on the simulation page: X, accelerator, brake */
static const BYTE pedals[] =
{
    0x05,0x01, 0x09,0x04, 0xa1,0x01, 0x09,0x30, 0x15,0x00, 0x26,0xff,0x00, 0x75,0x08, 0x95,0x01, 0x81,0x02,
    0x05,0x02, 0x09,0xc4, 0x09,0xc5, 0x95,0x02, 0x81,0x02,
    0x05,0x09, 0x19,0x01, 0x29,0x08, 0x15,0x00, 0x25,0x01, 0x75,0x01, 0x95,0x08, 0x81,0x02, 0xc0,
};

/* X, Y and Z on a plain joystick, as pedals of their own have them */
static const BYTE usb_pedals[] =
{
    0x05,0x01, 0x09,0x04, 0xa1,0x01, 0x09,0x30, 0x09,0x31, 0x09,0x32, 0x15,0x00, 0x26,0xff,0x00, 0x75,0x08, 0x95,0x03, 0x81,0x02,
    0x05,0x09, 0x19,0x01, 0x29,0x08, 0x15,0x00, 0x25,0x01, 0x75,0x01, 0x95,0x08, 0x81,0x02, 0xc0,
};
static const BYTE sdl_pedals[] =
{
    0x05,0x01, 0x09,0x04, 0xa1,0x01, 0x05,0x01, 0x09,0x04, 0xa1,0x00, 0x85,0x01,
    SDL_AXIS( 0x30 ), SDL_AXIS( 0x31 ), SDL_AXIS( 0x32 ), SDL_BUTTONS
};

/* X, Y and two of twelve buttons at a time, by their number */
static const BYTE array_gamepad[] =
{
    0x05,0x01, 0x09,0x05, 0xa1,0x01, 0x09,0x30, 0x09,0x31, 0x15,0x00, 0x26,0xff,0x00, 0x75,0x08, 0x95,0x02, 0x81,0x02,
    0x05,0x09, 0x19,0x01, 0x29,0x0c, 0x15,0x01, 0x25,0x0c, 0x75,0x08, 0x95,0x02, 0x81,0x00, 0xc0,
};

static const BYTE array_joystick[] =
{
    0x05,0x01, 0x09,0x04, 0xa1,0x01, 0x09,0x30, 0x09,0x31, 0x15,0x00, 0x26,0xff,0x00, 0x75,0x08, 0x95,0x02, 0x81,0x02,
    0x05,0x09, 0x19,0x01, 0x29,0x0c, 0x15,0x01, 0x25,0x0c, 0x75,0x08, 0x95,0x02, 0x81,0x00, 0xc0,
};

/* 65535 bytes of padding before X, whose offset wraps to where a report id would be */
static const BYTE huge[] =
{
    0x05,0x01, 0x09,0x05, 0xa1,0x01, 0x75,0x08, 0x96,0xff,0xff, 0x81,0x03,
    0x09,0x30, 0x16,0x00,0x80, 0x26,0xff,0x7f, 0x75,0x10, 0x95,0x01, 0x81,0x02, 0xc0,
};

/* X, Y, a relative wheel, buttons */
static const BYTE relative_wheel[] =
{
    0x05,0x01, 0x09,0x04, 0xa1,0x01, 0x09,0x30, 0x09,0x31, 0x15,0x00, 0x26,0xff,0x00, 0x75,0x08, 0x95,0x02, 0x81,0x02,
    0x09,0x38, 0x15,0x81, 0x25,0x7f, 0x95,0x01, 0x81,0x06,
    0x05,0x09, 0x19,0x01, 0x29,0x08, 0x15,0x00, 0x25,0x01, 0x75,0x01, 0x95,0x08, 0x81,0x02, 0xc0,
};

static const BYTE mouse[] =
{
    0x05,0x01, 0x09,0x02, 0xa1,0x01, 0x05,0x09, 0x19,0x01, 0x29,0x08, 0x15,0x00, 0x25,0x01, 0x75,0x01, 0x95,0x08, 0x81,0x02,
    0x05,0x01, 0x09,0x30, 0x09,0x31, 0x15,0x81, 0x25,0x7f, 0x75,0x08, 0x95,0x02, 0x81,0x06, 0xc0,
};

static struct pad_filter *create( const BYTE *descriptor, ULONG size, UINT vid, UINT pid )
{
    HIDP_DEVICE_DESC desc;
    NTSTATUS status = get_description( (PHIDP_REPORT_DESCRIPTOR)descriptor, size, PagedPool, &desc );
    ok( status == HIDP_STATUS_SUCCESS, "descriptor of %04x:%04x failed %#lx", vid, pid, status );
    return pad_filter_create( &desc, vid, pid, TRUE );
}

static void expect( int line, const BYTE *report, const BYTE *expected, UINT size )
{
    UINT i;
    for (i = 0; i < size; i++)
    {
        if (report[i] == expected[i]) continue;
        failures++;
        printf( "FAIL line %d: byte %u is %02x, expected %02x\n", line, i, report[i], expected[i] );
    }
}
#define expect( a, b, c ) expect( __LINE__, a, b, c )

static BOOL checksum_ok( const BYTE *report, UINT size )
{
    static const BYTE header = 0xa1;
    DWORD crc = crc32( crc32( 0, &header, 1 ), report, size - 4 );
    return !memcmp( &crc, report + size - 4, 4 );
}

static void test_dualshock4(void)
{
    struct pad_filter *filter = create( dualshock4, sizeof(dualshock4), 0x054c, 0x05c4 );
    BYTE report[78], expected[78];
    BOOL held;

    if (!filter) { ok( 0, "no filter" ); return; }

    /* USB: sticks away, cross and up, L1, PS and touchpad click, counter 0x3f, triggers, gyro, a finger */
    memset( report, 0x11, sizeof(report) );
    memcpy( report, "\x01\x00\xff\x20\xf0\x20\x01\xff\xff\x40", 10 );
    report[35] = 0x05;
    report[39] = 0x86;
    memcpy( expected, report, sizeof(report) );
    memcpy( expected, "\x01\x80\x80\x80\x80\x08\x00\xfc\x00\x00", 10 );
    memset( expected + 13, 0, 6 );
    expected[35] = 0x85;
    expected[44] = expected[48] = expected[53] = expected[57] = 0x91;
    pad_filter_release( filter, 1, report, 64 );
    expect( report, expected, 64 );

    /* the short report 1 of Bluetooth, with nothing after the triggers */
    memcpy( report, "\x01\x00\xff\x20\xf0\x20\x01\xff\xff\x40\xaa\xaa\xaa\xaa", 14 );
    pad_filter_release( filter, 1, report, 10 );
    expect( report, (const BYTE *)"\x01\x80\x80\x80\x80\x08\x00\xfc\x00\x00\xaa\xaa\xaa\xaa", 14 );

    /* Bluetooth */
    memset( report, 0x11, sizeof(report) );
    memcpy( report, "\x11\xc0\x00\x00\xff\x20\xf0\x20\x01\xff\xff\x40", 12 );
    report[37] = 0x05;
    memcpy( expected, report, sizeof(report) );
    memcpy( expected, "\x11\xc0\x00\x80\x80\x80\x80\x08\x00\xfc\x00\x00", 12 );
    memset( expected + 15, 0, 6 );
    expected[37] = 0x85;
    expected[41] = expected[46] = expected[50] = expected[55] = expected[59] = expected[64] = expected[68] = 0x91;
    ok( pad_filter_has_controls( filter, 0x11 ), "nothing in report 0x11" );
    pad_filter_release( filter, 0x11, report, 78 );
    expect( report, expected, 74 );
    ok( checksum_ok( report, 78 ), "bad checksum" );

    /* held on resume, then let go */
    memset( report, 0, sizeof(report) );
    memcpy( report, "\x11\xc0\x00\x00\x80\x80\x80\x28\x00\x00\xff\x00", 12 );
    report[37] = report[41] = report[46] = report[50] = report[55] = report[59] = report[64] = report[68] = 0x80;
    memcpy( expected, report, sizeof(report) );
    pad_filter_hold( filter, 0x11, report, 78 );
    held = pad_filter_apply( filter, 0x11, report, 78 );
    ok( held, "nothing held" );
    ok( report[7] == 0x08, "cross not hidden, %02x", report[7] );
    ok( report[10] == 0, "L2 not hidden" );
    ok( report[3] == 0, "stick hidden" );
    ok( checksum_ok( report, 78 ), "bad checksum" );
    expected[7] = 0x48; /* cross up, circle down */
    memcpy( report, expected, sizeof(report) );
    held = pad_filter_apply( filter, 0x11, report, 78 );
    ok( held, "L2 forgotten" );
    ok( report[7] == 0x48, "circle hidden, %02x", report[7] );
    expected[7] = 0x28;
    expected[10] = 0x04; /* L2 almost up, cross down again */
    memcpy( report, expected, sizeof(report) );
    held = pad_filter_apply( filter, 0x11, report, 78 );
    ok( !held, "still held" );
    expect( report, expected, 78 );
    pad_filter_destroy( filter );
}

static void test_dualsense(void)
{
    struct pad_filter *filter = create( dualsense, sizeof(dualsense), 0x054c, 0x0df2 );
    BYTE report[78], expected[78];

    if (!filter) { ok( 0, "no filter" ); return; }

    memset( report, 0x11, sizeof(report) );
    memcpy( report, "\x01\x00\xff\x20\xf0\xff\x40\x55\x21\xff\xf7\x00", 12 );
    report[33] = 0x05;
    memcpy( expected, report, sizeof(report) );
    memcpy( expected, "\x01\x80\x80\x80\x80\x00\x00\x55\x08\x00\x00\x00", 12 );
    memset( expected + 16, 0, 6 );
    expected[33] = 0x85;
    expected[37] = 0x91;
    pad_filter_release( filter, 1, report, 64 );
    expect( report, expected, 64 );

    memset( report, 0x11, sizeof(report) );
    memcpy( report, "\x31\x51\x00\xff\x20\xf0\xff\x40\x55\x21\xff\xf7", 12 );
    report[34] = 0x05;
    memcpy( expected, report, sizeof(report) );
    memcpy( expected, "\x31\x51\x80\x80\x80\x80\x00\x00\x55\x08\x00\x00", 12 );
    memset( expected + 17, 0, 6 );
    expected[34] = 0x85;
    expected[38] = 0x91;
    pad_filter_release( filter, 0x31, report, 78 );
    expect( report, expected, 74 );
    ok( checksum_ok( report, 78 ), "bad checksum" );
    pad_filter_destroy( filter );
}

static void test_xbox_bluetooth(void)
{
    struct pad_filter *filter = create( xbox_bluetooth, sizeof(xbox_bluetooth), 0x045e, 0x0b13 );
    BYTE report[15] = "\x01\x00\x00\xff\xff\x00\x10\x00\x20\xff\xff\x0f\x03\x05\x40";

    if (!filter) { ok( 0, "no filter" ); return; }
    pad_filter_release( filter, 1, report, 15 );
    expect( report, (const BYTE *)"\x01\x00\x80\x00\x80\x00\x80\x00\x80\x00\x00\x00\x00\x00\x00", 15 );
    pad_filter_destroy( filter );
}

static void test_six_axes(void)
{
    struct pad_filter *filter;
    BYTE report[8];

    /* X Y Z RX RY RZ slider buttons: RX and RY are at zero, so they are the triggers */
    if (!(filter = create( six_axes, sizeof(six_axes), 0x1234, 0x0001 ))) { ok( 0, "no filter" ); return; }
    pad_filter_learn( filter, 0, (const BYTE *)"\x80\x80\x7f\x00\x00\x80\x33\x00", 8 );
    memcpy( report, "\x00\xff\x00\xff\xff\xff\x33\xff", 8 );
    pad_filter_release( filter, 0, report, 8 );
    expect( report, (const BYTE *)"\x80\x80\x80\x00\x00\x80\x33\x00", 8 );
    pad_filter_destroy( filter );

    if (!(filter = create( six_axes, sizeof(six_axes), 0x1234, 0x0001 ))) return;
    pad_filter_learn( filter, 0, (const BYTE *)"\x80\x80\x00\x80\x7f\x00\x33\x00", 8 );
    memcpy( report, "\x00\xff\x00\xff\xff\xff\x33\xff", 8 );
    pad_filter_release( filter, 0, report, 8 );
    expect( report, (const BYTE *)"\x80\x80\x00\x80\x80\x00\x33\x00", 8 );
    pad_filter_destroy( filter );
}

/* What the game sees of 'state' while paused, after the pad was first heard of with 'first', and after resuming
 * with 'state' still there. The buttons in it are pressed during the pause. */
static void check_pause( int line, const BYTE *descriptor, ULONG descriptor_size, UINT vid, UINT pid, const void *first,
                         const void *state, const void *paused, const void *resumed, UINT size )
{
    struct pad_filter *filter = create( descriptor, descriptor_size, vid, pid );
    BYTE report[64];

    if (!filter) { ok( 0, "line %d: no filter", line ); return; }
    pad_filter_learn( filter, *(const BYTE *)first == 1 ? 1 : 0, first, size );
    pad_filter_pause( filter, *(const BYTE *)first == 1 ? 1 : 0, first, size );
    memcpy( report, state, size );
    pad_filter_learn( filter, *report == 1 ? 1 : 0, report, size );
    pad_filter_release( filter, *report == 1 ? 1 : 0, report, size );
    (expect)( line, report, paused, size );
    memcpy( report, state, size );
    pad_filter_watch( filter, *report == 1 ? 1 : 0, report, size );
    pad_filter_stop( filter, *report == 1 ? 1 : 0, report, size );
    pad_filter_hold( filter, *report == 1 ? 1 : 0, report, size );
    pad_filter_apply( filter, *report == 1 ? 1 : 0, report, size );
    (expect)( line, report, resumed, size );
    pad_filter_destroy( filter );
}
#define check_pause( d, vid, pid, first, state, paused, resumed, size ) \
    check_pause( __LINE__, d, sizeof(d), vid, pid, first, state, paused, resumed, size )

#include <pshpack1.h>
struct sdl_report { BYTE id; LONG axes[6]; BYTE buttons; };
struct sdl_wheel_report { BYTE id; LONG axes[4]; BYTE buttons; };
struct sdl_pedals_report { BYTE id; LONG axes[3]; BYTE buttons; };
#include <poppack.h>

/* axes that are not the sticks and triggers of a gamepad */
static void test_axes_without_rest(void)
{
    /* every axis of a flight stick centred: X Y Z RX RY RZ slider buttons */
    check_pause( six_axes, 0x1234, 1, "\x80\x80\x80\x80\x80\x80\x33\x00", "\x80\x80\x80\x80\x80\x80\x33\x00",
                 "\x80\x80\x80\x80\x80\x80\x33\x00", "\x80\x80\x80\x80\x80\x80\x33\x00", 8 );
    /* and pushed, also into the corner where a pair looks like triggers */
    check_pause( six_axes, 0x1234, 1, "\x80\x80\x80\x80\x80\x80\x33\x00", "\x00\xff\x00\x80\x80\x00\x33\x01",
                 "\x80\x80\x80\x80\x80\x80\x33\x00", "\x00\xff\x00\x80\x80\x00\x33\x00", 8 );
    /* a throttle at zero, then moved, and the twist */
    check_pause( six_axes, 0x1234, 1, "\x80\x80\x00\x80\x80\x80\x33\x00", "\x80\x80\x00\x80\x80\x80\x33\x00",
                 "\x80\x80\x00\x80\x80\x80\x33\x00", "\x80\x80\x00\x80\x80\x80\x33\x00", 8 );
    check_pause( six_axes, 0x1234, 1, "\x80\x80\x00\x80\x80\x80\x33\x00", "\x80\x80\xc0\xff\x80\xff\x33\x00",
                 "\x80\x80\xc0\x80\x80\x80\x33\x00", "\x80\x80\xc0\xff\x80\xff\x33\x00", 8 );
    check_pause( six_axes, 0x1234, 1, "\x80\x80\x00\x80\x80\x80\x33\x00", "\x80\x80\x00\x80\x80\x00\x33\x00",
                 "\x80\x80\x00\x80\x80\x80\x33\x00", "\x80\x80\x00\x80\x80\x00\x33\x00", 8 );
    /* pedals at their maximum when released, then the accelerator floored */
    check_pause( pedals, 0x1234, 2, "\x80\xff\xff\x00", "\x80\xff\xff\x00", "\x80\xff\xff\x00", "\x80\xff\xff\x00", 4 );
    check_pause( pedals, 0x1234, 2, "\x80\xff\xff\x00", "\x10\x00\xff\x01", "\x80\x00\xff\x00", "\x10\x00\xff\x00", 4 );

    {
        static const struct sdl_report centred = {1}, throttle = {1, {0, 0, -32768}}, triggers = {1, {0, 0, -32768, 0, 0, -32768}};
        static const struct sdl_report all = {1, {-32768, 32767, 20000, 9000, 30000, 32767}, 1};
        static const struct sdl_report all_up = {1, {-32768, 32767, 20000, 9000, 30000, 32767}};
        static const struct sdl_report all_left = {1, {0, 0, 20000}}, no_triggers = {1, {-32768, 32767, -32768, 9000, 30000, -32768}};

        check_pause( sdl_joystick, 0x1234, 3, &centred, &centred, &centred, &centred, sizeof(centred) );
        check_pause( sdl_joystick, 0x1234, 3, &centred, &all, &centred, &all_up, sizeof(centred) );
        check_pause( sdl_joystick, 0x1234, 3, &throttle, &throttle, &throttle, &throttle, sizeof(centred) );
        check_pause( sdl_joystick, 0x1234, 3, &throttle, &all, &all_left, &all_up, sizeof(centred) );
        check_pause( sdl_flight_stick, 0x1234, 3, &throttle, &all, &all_left, &all_up, sizeof(centred) );
        /* a gamepad that SDL does not know: triggers go to zero and are held */
        check_pause( sdl_joystick, 0x1234, 3, &triggers, &all, &triggers, &no_triggers, sizeof(centred) );
        /* two levers at zero on a flight stick are not triggers */
        check_pause( sdl_flight_stick, 0x1234, 3, &triggers, &all_up, &((struct sdl_report){1, {0, 0, 20000, 0, 0, 32767}}),
                     &all_up, sizeof(centred) );
    }
    {
        static const struct sdl_wheel_report rest = {1, {0, 32767, 32767, 32767}};
        static const struct sdl_wheel_report turn = {1, {-20000, -32768, 1000, 32767}, 1};
        static const struct sdl_wheel_report turn_paused = {1, {0, -32768, 1000, 32767}}, turn_up = {1, {-20000, -32768, 1000, 32767}};

        check_pause( sdl_wheel, 0x1234, 4, &rest, &rest, &rest, &rest, sizeof(rest) );
        check_pause( sdl_wheel, 0x1234, 4, &rest, &turn, &turn_paused, &turn_up, sizeof(rest) );
        check_pause( sdl_g920, 0x046d, 0xc262, &rest, &rest, &rest, &rest, sizeof(rest) );
        check_pause( sdl_g920, 0x046d, 0xc262, &rest, &turn, &turn_paused, &turn_up, sizeof(rest) );
    }
}

/* X and Y of a plain joystick: a stick, a d-pad or pedals */
static void test_x_and_y(void)
{
    static const struct sdl_pedals_report pedals = {1, {-32768, -32768, -32768}}, braking = {1, {-32768, 5000, -32768}};

    /* pedals: X accelerator, Y brake, Z clutch. At their maximum, at their minimum, and at either. */
    check_pause( usb_pedals, 0x0eb7, 0x183b, "\xff\xff\xff\x00", "\xff\xff\xff\x00", "\xff\xff\xff\x00", "\xff\xff\xff\x00", 4 );
    check_pause( usb_pedals, 0x0eb7, 0x183b, "\x00\x00\x00\x00", "\x00\x00\x00\x00", "\x00\x00\x00\x00", "\x00\x00\x00\x00", 4 );
    check_pause( usb_pedals, 0x0eb7, 0x183b, "\xff\x00\x00\x00", "\xff\x00\x00\x00", "\xff\x00\x00\x00", "\xff\x00\x00\x00", 4 );
    /* both half way later on does not make them a stick */
    check_pause( usb_pedals, 0x0eb7, 0x183b, "\xff\xff\xff\x00", "\x80\x80\xff\x00", "\x80\x80\xff\x00", "\x80\x80\xff\x00", 4 );
    check_pause( usb_pedals, 0x0eb7, 0x183b, "\xff\xff\xff\x00", "\x20\xff\xff\x00", "\x20\xff\xff\x00", "\x20\xff\xff\x00", 4 );
    check_pause( sdl_pedals, 0x1234, 5, &pedals, &pedals, &pedals, &pedals, sizeof(pedals) );
    check_pause( sdl_pedals, 0x1234, 5, &pedals, &braking, &braking, &braking, sizeof(pedals) );

    /* a pad without a mapping, heard of when the d-pad on X and Y is pressed */
    check_pause( usb_pedals, 0x1234, 6, "\x00\x80\x80\x00", "\x00\x80\x80\x00", "\x80\x80\x80\x00", "\x00\x80\x80\x00", 4 );
    check_pause( usb_pedals, 0x1234, 6, "\x80\xff\x80\x00", "\x80\xff\x80\x00", "\x80\x80\x80\x00", "\x80\xff\x80\x00", 4 );
    check_pause( usb_pedals, 0x1234, 6, "\x00\x80\x80\x00", "\xff\x00\x80\x00", "\x80\x80\x80\x00", "\xff\x00\x80\x00", 4 );
    /* or when it is pressed into a corner, if triggers show that it is a gamepad */
    check_pause( six_axes, 0x1234, 6, "\x00\xff\x80\x00\x00\x80\x33\x00", "\x00\xff\x80\x00\x00\x80\x33\x00",
                 "\x80\x80\x80\x00\x00\x80\x33\x00", "\x00\xff\x80\x00\x00\x80\x33\x00", 8 );
}

/* one report during the pause, or after it: 'grace' is for as long as presses are still the bar's */
static BYTE after_pause( struct pad_filter *filter, BYTE *report, ULONG size, BYTE buttons, BOOL grace, BOOL *held )
{
    report[size - 1] = buttons;
    if (grace) pad_filter_hold( filter, *report == 1 ? 1 : 0, report, size );
    *held = pad_filter_apply( filter, *report == 1 ? 1 : 0, report, size );
    return report[size - 1];
}

static void during_pause( struct pad_filter *filter, BYTE *report, ULONG size, BYTE buttons, BOOL start )
{
    report[size - 1] = buttons;
    if (start) pad_filter_pause( filter, *report == 1 ? 1 : 0, report, size );
    else pad_filter_watch( filter, *report == 1 ? 1 : 0, report, size );
    pad_filter_release( filter, *report == 1 ? 1 : 0, report, size );
    ok( !report[size - 1], "buttons %02x while paused", report[size - 1] );
}

/* gear levers and switches are buttons that stay on */
static void test_latched( int line, const BYTE *descriptor, ULONG descriptor_size, ULONG size, BYTE id )
{
    struct pad_filter *filter = create( descriptor, descriptor_size, 0x1234, 7 );
    BYTE report[64] = {id}, seen;
    BOOL held;

    if (!filter) { ok( 0, "line %d: no filter", line ); return; }

    /* on all along */
    during_pause( filter, report, size, 0x01, TRUE );
    during_pause( filter, report, size, 0x01, FALSE );
    seen = after_pause( filter, report, size, 0x01, TRUE, &held );
    ok( seen == 0x01 && !held, "line %d: on all along, got %02x, held %d", line, seen, held );

    /* with another one pressed in the bar, which stays hidden until it is let go */
    during_pause( filter, report, size, 0x01, TRUE );
    during_pause( filter, report, size, 0x03, FALSE );
    seen = after_pause( filter, report, size, 0x03, TRUE, &held );
    ok( seen == 0x01 && held, "line %d: pressed in the bar, got %02x, held %d", line, seen, held );

    /* the bar opens again before that */
    during_pause( filter, report, size, 0x03, TRUE );
    during_pause( filter, report, size, 0x03, FALSE );
    seen = after_pause( filter, report, size, 0x03, TRUE, &held );
    ok( seen == 0x01 && held, "line %d: opened again, got %02x, held %d", line, seen, held );
    seen = after_pause( filter, report, size, 0x01, FALSE, &held );
    ok( seen == 0x01 && !held, "line %d: let go, got %02x, held %d", line, seen, held );
    seen = after_pause( filter, report, size, 0x03, FALSE, &held );
    ok( seen == 0x03 && !held, "line %d: pressed again, got %02x, held %d", line, seen, held );

    /* let go in the bar and pressed again there, like the buttons that open and close it */
    during_pause( filter, report, size, 0x03, TRUE );
    during_pause( filter, report, size, 0x01, FALSE );
    during_pause( filter, report, size, 0x03, FALSE );
    seen = after_pause( filter, report, size, 0x03, TRUE, &held );
    ok( seen == 0x01 && held, "line %d: pressed again in the bar, got %02x, held %d", line, seen, held );
    seen = after_pause( filter, report, size, 0x00, TRUE, &held );
    ok( !seen && !held, "line %d: all let go, got %02x, held %d", line, seen, held );
    /* just after it closed */
    seen = after_pause( filter, report, size, 0x01, TRUE, &held );
    ok( !seen && held, "line %d: pressed just after, got %02x, held %d", line, seen, held );
    pad_filter_destroy( filter );
}
#define test_latched( d, size, id ) test_latched( __LINE__, d, sizeof(d), size, id )

/* the fire button of a gamepad is never a switch */
static void test_held_on_gamepad(void)
{
    struct pad_filter *filter = create( array_gamepad, sizeof(array_gamepad), 0x1234, 8 );
    BYTE report[4] = {0x80, 0x80};
    BOOL held;

    if (!filter) { ok( 0, "no filter" ); return; }

    /* the buttons are an array that counts from 1, so 0 is none */
    pad_filter_release( filter, 0, report, 4 );
    expect( report, (const BYTE *)"\x80\x80\x00\x00", 4 );
    pad_filter_hold( filter, 0, report, 4 );
    held = pad_filter_apply( filter, 0, report, 4 );
    expect( report, (const BYTE *)"\x80\x80\x00\x00", 4 );
    ok( !held, "nothing is held" );

    during_pause( filter, report, 4, 0x05, TRUE );
    during_pause( filter, report, 4, 0x05, FALSE );
    ok( !after_pause( filter, report, 4, 0x05, TRUE, &held ) && held, "not hidden, %02x", report[3] );
    ok( !after_pause( filter, report, 4, 0x00, FALSE, &held ) && !held, "still held" );
    ok( after_pause( filter, report, 4, 0x05, FALSE, &held ) == 0x05, "hidden, %02x", report[3] );
    pad_filter_destroy( filter );
}

/* on a joystick, a place in the array is not one button that can stay on */
static void test_array(void)
{
    struct pad_filter *filter = create( array_joystick, sizeof(array_joystick), 0x1234, 10 );
    BYTE report[4] = {0x80, 0x80, 0x03};
    BOOL held;

    if (!filter) { ok( 0, "no filter" ); return; }

    /* 3 is on, 5 is pressed in the bar, 3 is let go after it and 5 takes its place */
    pad_filter_pause( filter, 0, report, 4 );
    report[3] = 0x05;
    pad_filter_watch( filter, 0, report, 4 );
    pad_filter_hold( filter, 0, report, 4 );
    pad_filter_apply( filter, 0, report, 4 );
    memcpy( report, "\x80\x80\x05\x00", 4 );
    held = pad_filter_apply( filter, 0, report, 4 );
    expect( report, (const BYTE *)"\x80\x80\x00\x00", 4 );
    ok( held, "5 forgotten" );
    held = pad_filter_apply( filter, 0, report, 4 );
    ok( !held, "still held" );
    memcpy( report, "\x80\x80\x05\x00", 4 );
    pad_filter_apply( filter, 0, report, 4 );
    expect( report, (const BYTE *)"\x80\x80\x05\x00", 4 );
    pad_filter_destroy( filter );
}

/* without the check of the offset this crashes */
static void test_wrapped_offset(void)
{
    struct pad_filter *filter = create( huge, sizeof(huge), 0x1234, 11 );
    BYTE report[8] = "\x11\x11\x11\x11\x11\x11\x11";

    if (!filter) { ok( 0, "no filter" ); return; }
    pad_filter_release( filter, 0, report, 8 );
    expect( report, (const BYTE *)"\x11\x11\x11\x11\x11\x11\x11", 8 );
    pad_filter_destroy( filter );
}

static void test_relative(void)
{
    /* X Y, a wheel that turned by 5, buttons */
    check_pause( relative_wheel, 0x1234, 9, "\x80\x80\x00\x00", "\x20\x80\x05\x01", "\x80\x80\x00\x00", "\x20\x80\x00\x00", 4 );
}

int main(void)
{
    HMODULE hidparse = LoadLibraryA( "C:\\windows\\system32\\drivers\\hidparse.sys" );

    if (!hidparse) hidparse = LoadLibraryA( "hidparse.sys" );
    get_description = (void *)GetProcAddress( hidparse, "HidP_GetCollectionDescription" );
    crc32 = (void *)GetProcAddress( GetModuleHandleA( "ntdll.dll" ), "RtlComputeCrc32" );
    if (!get_description || !crc32) { printf( "FAIL no hidparse.sys, error %lu\n", GetLastError() ); return 1; }

    test_dualshock4();
    test_dualsense();
    test_xbox_bluetooth();
    test_six_axes();
    test_axes_without_rest();
    test_x_and_y();
    test_latched( six_axes, 8, 0 );
    test_latched( sdl_wheel, sizeof(struct sdl_wheel_report), 1 );
    test_latched( sdl_flight_stick, sizeof(struct sdl_report), 1 );
    test_held_on_gamepad();
    test_array();
    test_relative();
    test_wrapped_offset();
    ok( !create( mouse, sizeof(mouse), 0x1234, 0x0002 ), "a mouse is a gamepad" );

    printf( "filter_test: %d failed\n", failures );
    return failures != 0;
}
