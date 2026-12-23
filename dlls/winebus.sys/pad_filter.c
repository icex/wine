/*
 * Release and hold the controls of a gamepad report
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 */

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "ntstatus.h"
#define WIN32_NO_STATUS
#include "pad_filter.h"
#include "wine/hid.h"

enum control_type
{
    CONTROL_FREE,    /* sticks, balls, gyroscope: released on pause, never held */
    CONTROL_BUTTON,  /* pressed when different from its rest value */
    CONTROL_HAT,     /* pressed when inside its logical range */
    CONTROL_TRIGGER, /* pressed when away from its rest value */
};

/* an axis that is a trigger on some pads and a stick on others */
enum axis_pair
{
    AXIS_KNOWN,
    AXIS_Z_RZ,
    AXIS_RX_RY,
};

struct control
{
    enum control_type type;
    enum axis_pair pair;
    USAGE usage; /* of an axis */
    BYTE id;
    BOOL held;
    UINT bit;   /* from the start of the report, as the bus sends it */
    UINT size;
    LONG min;
    LONG max;
    LONG rest;
};

struct pad_filter
{
    BOOL has_ids;
    BOOL learned;
    BOOL sony_bluetooth; /* DualShock 4 or DualSense, reports 0x11 - 0x19 and 0x31 end with a checksum */
    UINT count;
    UINT capacity;
    struct control *controls;
};

static LONG control_centre( const struct control *control )
{
    return control->min + (LONG)(((ULONG)control->max - (ULONG)control->min + 1) / 2);
}

static BOOL control_fits( const struct control *control, BYTE id, ULONG length )
{
    return control->id == id && control->bit + control->size <= length * 8;
}

static LONG control_get( const struct control *control, const BYTE *report )
{
    ULONG value = 0;
    UINT i, bit;

    for (i = 0, bit = control->bit; i < control->size; i++, bit++)
        if (report[bit / 8] & (1 << (bit % 8))) value |= 1u << i;
    if (control->min < 0 && control->size < 32 && (value & (1u << (control->size - 1))))
        value |= ~0u << control->size;
    return value;
}

static void control_set( const struct control *control, BYTE *report, LONG value )
{
    UINT i, bit;

    for (i = 0, bit = control->bit; i < control->size; i++, bit++)
    {
        if ((ULONG)value & (1u << i)) report[bit / 8] |= 1 << (bit % 8);
        else report[bit / 8] &= ~(1 << (bit % 8));
    }
}

static BOOL control_is_pressed( const struct control *control, const BYTE *report )
{
    LONG value = control_get( control, report );

    switch (control->type)
    {
    case CONTROL_FREE: return FALSE;
    case CONTROL_BUTTON: return value != control->rest;
    case CONTROL_HAT: return value >= control->min && value <= control->max;
    /* a worn trigger may never come back to zero */
    case CONTROL_TRIGGER: return (ULONG)value - (ULONG)control->rest > ((ULONG)control->max - (ULONG)control->min) / 8;
    }
    return FALSE;
}

static struct control *add_control( struct pad_filter *filter, enum control_type type, BYTE id, UINT bit, UINT size,
                                    LONG min, LONG max, LONG rest )
{
    struct control *control;

    if (filter->count == filter->capacity)
    {
        UINT capacity = max( 64, filter->capacity * 2 );
        if (!(control = realloc( filter->controls, capacity * sizeof(*control) ))) return NULL;
        filter->controls = control;
        filter->capacity = capacity;
    }

    control = filter->controls + filter->count++;
    memset( control, 0, sizeof(*control) );
    control->type = type;
    control->id = id;
    control->bit = bit;
    control->size = size;
    control->min = min;
    control->max = max;
    control->rest = rest;
    return control;
}

static BOOL is_button_page( USAGE page )
{
    switch (page)
    {
    case HID_USAGE_PAGE_GENERIC:
    case HID_USAGE_PAGE_SIMULATION:
    case HID_USAGE_PAGE_GAME:
    case HID_USAGE_PAGE_KEYBOARD:
    case HID_USAGE_PAGE_BUTTON:
    case HID_USAGE_PAGE_CONSUMER:
        return TRUE;
    default: /* not force feedback or battery state */
        return page >= HID_USAGE_PAGE_VENDOR_DEFINED_BEGIN;
    }
}

static BOOL add_value( struct pad_filter *filter, const struct hid_value_caps *caps, USAGE usage, UINT bit )
{
    LONG min = caps->logical_min, max = caps->logical_max;
    struct control *control;

    /* a maximum such as 0xffff, written in two bytes */
    if (max < min && caps->bit_size < 32) max &= (1u << caps->bit_size) - 1;

    if (!(caps->flags & HID_VALUE_CAPS_IS_ABSOLUTE))
        return !!add_control( filter, CONTROL_FREE, caps->report_id, bit, caps->bit_size, min, max, 0 );

    if (caps->usage_page == HID_USAGE_PAGE_SIMULATION)
    {
        /* the triggers of an Xbox pad over Bluetooth. Throttles and rudders are left where they are */
        if (usage != HID_USAGE_SIMULATION_ACCELERATOR && usage != HID_USAGE_SIMULATION_BRAKE) return TRUE;
        return !!add_control( filter, CONTROL_TRIGGER, caps->report_id, bit, caps->bit_size, min, max, min );
    }

    if (caps->usage_page != HID_USAGE_PAGE_GENERIC) return TRUE;

    switch (usage)
    {
    case HID_USAGE_GENERIC_HATSWITCH:
        return !!add_control( filter, CONTROL_HAT, caps->report_id, bit, caps->bit_size, min, max,
                              min > 0 ? min - 1 : max + 1 );

    case HID_USAGE_GENERIC_X:
    case HID_USAGE_GENERIC_Y:
    case HID_USAGE_GENERIC_Z:
    case HID_USAGE_GENERIC_RX:
    case HID_USAGE_GENERIC_RY:
    case HID_USAGE_GENERIC_RZ:
        if (!(control = add_control( filter, CONTROL_FREE, caps->report_id, bit, caps->bit_size, min, max, 0 )))
            return FALSE;
        control->rest = control_centre( control );
        control->usage = usage;
        if (usage == HID_USAGE_GENERIC_Z || usage == HID_USAGE_GENERIC_RZ) control->pair = AXIS_Z_RZ;
        if (usage == HID_USAGE_GENERIC_RX || usage == HID_USAGE_GENERIC_RY) control->pair = AXIS_RX_RY;
        return TRUE;

    default: /* sliders and dials have no rest position */
        return TRUE;
    }
}

static BOOL add_caps( struct pad_filter *filter, const struct hid_value_caps *caps )
{
    UINT i, bit = caps->start_byte * 8 + caps->start_bit;

    if (caps->flags & HID_VALUE_CAPS_IS_CONSTANT) return TRUE;
    if (!caps->usage_min && !caps->usage_max) return TRUE;
    if (!caps->bit_size || caps->bit_size > 32) return TRUE;
    if (!filter->has_ids) bit -= 8; /* the parser counts an id that isn't sent */

    for (i = 0; i < caps->report_count; i++, bit += caps->bit_size)
    {
        USAGE usage = min( caps->usage_min + i, caps->usage_max );

        if (!(caps->flags & HID_VALUE_CAPS_IS_BUTTON))
        {
            if (!add_value( filter, caps, usage, bit )) return FALSE;
        }
        else if (is_button_page( caps->usage_page ))
        {
            LONG rest = HID_VALUE_CAPS_IS_ARRAY( caps ) ? caps->null_value : 0;
            if (!add_control( filter, CONTROL_BUTTON, caps->report_id, bit, caps->bit_size, 0, 0, rest )) return FALSE;
        }
    }

    return TRUE;
}

/* DualShock 4 and DualSense send their full state in reports that the descriptor calls vendor data.
 * Offsets are those of the USB report 1, the Bluetooth reports have the same fields further on. */
static BOOL add_sony_report( struct pad_filter *filter, BYTE id, UINT offset, BOOL dualsense )
{
    static const UINT dualshock4_touch[] = {35, 39, 44, 48, 53, 57, 62, 66};
    static const UINT dualsense_touch[] = {33, 37};
    const UINT *touch = dualsense ? dualsense_touch : dualshock4_touch;
    UINT i, touch_count = dualsense ? 2 : id == 1 ? 6 : 8; /* two fingers, in up to three or four samples */
    UINT triggers = dualsense ? 5 : 8, buttons = dualsense ? 8 : 5, gyro = dualsense ? 16 : 13;
    BOOL ret = TRUE;

    if (id != 1)
    {
        for (i = 0; i < 4; i++) ret &= !!add_control( filter, CONTROL_FREE, id, (offset + 1 + i) * 8, 8, 0, 255, 0x80 );
        for (i = 0; i < 2; i++) ret &= !!add_control( filter, CONTROL_TRIGGER, id, (offset + triggers + i) * 8, 8, 0, 255, 0 );
        ret &= !!add_control( filter, CONTROL_HAT, id, (offset + buttons) * 8, 4, 0, 7, 8 );
        /* on DualShock 4, the last six bits are a counter */
        for (i = 4; i < (dualsense ? 24 : 18); i++)
            ret &= !!add_control( filter, CONTROL_BUTTON, id, (offset + buttons) * 8 + i, 1, 0, 1, 0 );
    }
    /* DualSense Edge paddles, the short Bluetooth report 1 ends before them */
    else if (dualsense) for (i = 20; i < 24; i++)
        ret &= !!add_control( filter, CONTROL_BUTTON, id, buttons * 8 + i, 1, 0, 1, 0 );

    for (i = 0; i < 3; i++) ret &= !!add_control( filter, CONTROL_FREE, id, (offset + gyro + i * 2) * 8, 16, -32768, 32767, 0 );
    /* the highest bit is set when there is no finger */
    for (i = 0; i < touch_count; i++) ret &= !!add_control( filter, CONTROL_BUTTON, id, (offset + touch[i]) * 8 + 7, 1, 0, 1, 1 );

    return ret;
}

static BOOL add_sony_controls( struct pad_filter *filter, UINT pid )
{
    BYTE id;

    switch (pid)
    {
    case 0x05c4:
    case 0x09cc:
    case 0x0ba0:
        if (!add_sony_report( filter, 1, 0, FALSE )) return FALSE;
        for (id = 0x11; id <= 0x19; id++) if (!add_sony_report( filter, id, 2, FALSE )) return FALSE;
        break;
    case 0x0ce6:
    case 0x0df2:
        if (!add_sony_report( filter, 1, 0, TRUE )) return FALSE;
        if (!add_sony_report( filter, 0x31, 1, TRUE )) return FALSE;
        break;
    default:
        return TRUE;
    }

    filter->sony_bluetooth = TRUE;
    return TRUE;
}

static void sony_update_checksum( const struct pad_filter *filter, BYTE id, BYTE *report, ULONG length )
{
    ULONG i, bit, crc = ~0u;

    if (!filter->sony_bluetooth || id < 0x11 || length < 64) return;

    /* CRC-32 of the report, after the Bluetooth header of an input report */
    for (i = 0; i < length - 3; i++)
    {
        crc ^= i ? report[i - 1] : 0xa1;
        for (bit = 0; bit < 8; bit++) crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320 : 0);
    }
    crc = ~crc;
    for (i = 0; i < 4; i++) report[length - 4 + i] = crc >> (i * 8);
}

/* one pair is the triggers, the other is the second stick */
static void set_trigger_pair( struct pad_filter *filter, enum axis_pair pair )
{
    struct control *control, *end = filter->controls + filter->count;

    for (control = filter->controls; control != end; control++)
    {
        if (control->pair == AXIS_KNOWN) continue;
        control->type = control->pair == pair ? CONTROL_TRIGGER : CONTROL_FREE;
        control->rest = control->pair == pair ? control->min : control_centre( control );
    }
}

/* whether all the axes of a pair are close to their centre */
static BOOL is_pair_centred( const struct pad_filter *filter, enum axis_pair pair, BYTE id, const BYTE *report, ULONG length )
{
    const struct control *control, *end = filter->controls + filter->count;
    BOOL found = FALSE;

    for (control = filter->controls; control != end; control++)
    {
        LONG64 distance, range = (LONG64)control->max - control->min;
        if (control->pair != pair || !control_fits( control, id, length )) continue;
        distance = (LONG64)control_get( control, report ) - control_centre( control );
        if (distance > range / 8 || distance < -range / 8) return FALSE;
        found = TRUE;
    }

    return found;
}

static BOOL is_pad_usage( USAGE page, USAGE usage )
{
    if (page == HID_USAGE_PAGE_SIMULATION || page == HID_USAGE_PAGE_GAME) return TRUE;
    if (page != HID_USAGE_PAGE_GENERIC) return FALSE;
    return usage == HID_USAGE_GENERIC_JOYSTICK || usage == HID_USAGE_GENERIC_GAMEPAD ||
           usage == HID_USAGE_GENERIC_MULTI_AXIS_CONTROLLER;
}

struct pad_filter *pad_filter_create( const HIDP_DEVICE_DESC *desc, UINT vid, UINT pid, BOOL is_hidraw )
{
    UINT i, z_count = 0, rx_count = 0;
    BOOL x_signed = FALSE, z_signed = FALSE;
    struct pad_filter *filter;

    if (!desc->ReportIDsLength || !(filter = calloc( 1, sizeof(*filter) ))) return NULL;
    filter->has_ids = !!desc->ReportIDs[0].ReportID;

    for (i = 0; i < desc->CollectionDescLength; i++)
    {
        const HIDP_COLLECTION_DESC *collection = desc->CollectionDesc + i;
        struct hid_preparsed_data *preparsed = (struct hid_preparsed_data *)collection->PreparsedData;
        const struct hid_value_caps *caps, *end;

        if (!is_pad_usage( collection->UsagePage, collection->Usage )) continue;
        caps = HID_INPUT_VALUE_CAPS( preparsed );
        for (end = caps + preparsed->input_caps_count; caps != end; caps++)
        {
            if (!add_caps( filter, caps )) goto failed;
            if (caps->usage_page == HID_USAGE_PAGE_GENERIC && caps->usage_min <= HID_USAGE_GENERIC_X &&
                caps->usage_max >= HID_USAGE_GENERIC_X)
                x_signed = caps->logical_min < 0;
            if (caps->usage_page == HID_USAGE_PAGE_GENERIC && caps->usage_min <= HID_USAGE_GENERIC_Z &&
                caps->usage_max >= HID_USAGE_GENERIC_Z)
                z_signed = caps->logical_min < 0;
        }
    }

    if (!filter->count) goto failed;

    for (i = 0; i < filter->count; i++)
    {
        if (filter->controls[i].pair == AXIS_Z_RZ) z_count++;
        if (filter->controls[i].pair == AXIS_RX_RY) rx_count++;
    }

    /* With only one of the pairs it is the second stick. With both, one of them is the triggers. */
    if (z_count != 2 || rx_count != 2) filter->learned = TRUE;
    else if (x_signed && !z_signed) /* signed sticks and unsigned triggers, as in our own gamepad reports */
    {
        set_trigger_pair( filter, AXIS_Z_RZ );
        filter->learned = TRUE;

        /* the buses turn these upside down, which moves the centre by one */
        for (i = 0; i < filter->count; i++)
            if (filter->controls[i].usage == HID_USAGE_GENERIC_Y || filter->controls[i].usage == HID_USAGE_GENERIC_RY)
                filter->controls[i].rest = -1;
    }
    else if (vid == 0x054c && is_hidraw)
    {
        set_trigger_pair( filter, AXIS_RX_RY );
        filter->learned = TRUE;
    }
    else set_trigger_pair( filter, AXIS_Z_RZ ); /* the most common, until a report tells */

    if (vid == 0x054c && is_hidraw && !add_sony_controls( filter, pid )) goto failed;
    return filter;

failed:
    pad_filter_destroy( filter );
    return NULL;
}

void pad_filter_destroy( struct pad_filter *filter )
{
    if (!filter) return;
    free( filter->controls );
    free( filter );
}

BOOL pad_filter_has_controls( const struct pad_filter *filter, BYTE id )
{
    UINT i;

    for (i = 0; i < filter->count; i++) if (filter->controls[i].id == id) return TRUE;
    return FALSE;
}

BOOL pad_filter_learn( struct pad_filter *filter, BYTE id, const BYTE *report, ULONG length )
{
    BOOL z_centred, rx_centred;

    if (filter->learned) return TRUE;

    z_centred = is_pair_centred( filter, AXIS_Z_RZ, id, report, length );
    rx_centred = is_pair_centred( filter, AXIS_RX_RY, id, report, length );
    if (z_centred == rx_centred) return FALSE; /* wait for a report with only one of them at rest */

    set_trigger_pair( filter, z_centred ? AXIS_RX_RY : AXIS_Z_RZ );
    filter->learned = TRUE;
    return TRUE;
}

void pad_filter_release( const struct pad_filter *filter, BYTE id, BYTE *report, ULONG length )
{
    const struct control *control, *end = filter->controls + filter->count;

    for (control = filter->controls; control != end; control++)
        if (control_fits( control, id, length )) control_set( control, report, control->rest );
    sony_update_checksum( filter, id, report, length );
}

void pad_filter_hold( struct pad_filter *filter, BYTE id, const BYTE *report, ULONG length )
{
    struct control *control, *end = filter->controls + filter->count;

    for (control = filter->controls; control != end; control++)
        if (control_fits( control, id, length ) && control_is_pressed( control, report )) control->held = TRUE;
}

BOOL pad_filter_apply( struct pad_filter *filter, BYTE id, BYTE *report, ULONG length )
{
    struct control *control, *end = filter->controls + filter->count;
    BOOL held = FALSE, changed = FALSE;

    for (control = filter->controls; control != end; control++)
    {
        if (control->held && control_fits( control, id, length ))
        {
            if (!control_is_pressed( control, report )) control->held = FALSE;
            else
            {
                control_set( control, report, control->rest );
                changed = TRUE;
            }
        }
        held |= control->held;
    }

    if (changed) sony_update_checksum( filter, id, report, length );
    return held;
}
