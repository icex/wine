/* Release and hold the controls of a gamepad report. License: see pad_filter.c */

#ifndef __WINEBUS_PAD_FILTER_H
#define __WINEBUS_PAD_FILTER_H

#include <stdarg.h>

#include "windef.h"
#include "winbase.h"
#include "winternl.h"
#include "hidusage.h"
#include "ddk/wdm.h"
#include "ddk/hidpddi.h"

struct pad_filter;

/* returns NULL if the device is not a gamepad, joystick or wheel */
extern struct pad_filter *pad_filter_create( const HIDP_DEVICE_DESC *desc, UINT vid, UINT pid, BOOL is_hidraw );
extern void pad_filter_destroy( struct pad_filter *filter );

/* whether reports with this id carry anything a player can press or move */
extern BOOL pad_filter_has_controls( const struct pad_filter *filter, BYTE id );

/* tell sticks, triggers and axes without a rest position apart, from a report the pad really sent.
 * Returns FALSE as long as some axis could still be a trigger, it is left where it is until then */
extern BOOL pad_filter_learn( struct pad_filter *filter, BYTE id, const BYTE *report, ULONG length );

/* buttons up, sticks centred, triggers zero, throttles and pedals as they are */
extern void pad_filter_release( const struct pad_filter *filter, BYTE id, BYTE *report, ULONG length );

/* take the movement of relative axes out of a report that is sent again */
extern void pad_filter_stop( const struct pad_filter *filter, BYTE id, BYTE *report, ULONG length );

/* A gear lever or a switch is a button that stays on. Unless this is a gamepad, remember what is on when the
 * pause begins, and forget what changes in the reports that come during it. */
extern void pad_filter_pause( struct pad_filter *filter, BYTE id, const BYTE *report, ULONG length );
extern void pad_filter_watch( struct pad_filter *filter, BYTE id, const BYTE *report, ULONG length );

/* remember what is pressed in this report, to hide it until it is let go, but not what was on all along */
extern void pad_filter_hold( struct pad_filter *filter, BYTE id, const BYTE *report, ULONG length );
/* hide what is still held, returns FALSE once nothing is, for any report id */
extern BOOL pad_filter_apply( struct pad_filter *filter, BYTE id, BYTE *report, ULONG length );

#endif /* __WINEBUS_PAD_FILTER_H */
