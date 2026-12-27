/*
 * Full-screen pictures that keep their shape
 *
 * Copyright 2026 Ferestre contributors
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

/* A game can keep a window as big as the screen and draw a picture of another
 * shape for it: 3840x2160 on a 7680x2160 screen. Windows stretches that. DXVK
 * and vkd3d-proton ask here before they show such a picture, and put it in the
 * middle with black bars when the answer is yes.
 *
 * The game doesn't know about the bars. It takes the pointer's place in the
 * window for the same place in the picture, so the pointer is mapped between
 * the two here. Everything in this file is in raw (physical) coordinates. */

#if 0
#pragma makedep unix
#endif

#include "config.h"

#include <math.h>
#include <pthread.h>
#include <stdlib.h>

#include "ntstatus.h"
#define WIN32_NO_STATUS
#include "win32u_private.h"
#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(win);

/* how long a movement counts from where the game has put the pointer, in ms */
#define WARP_TIME 100

/* how much a borderless window may be bigger than its monitor */
#define MONITOR_SLACK 16

static pthread_mutex_t picture_lock = PTHREAD_MUTEX_INITIALIZER;

/* the last window that shows such a picture, a process has one at most */
static struct
{
    HWND hwnd;       /* the window with the picture */
    HWND root;       /* its top-level window */
    RECT area;       /* where the game thinks that the picture is */
    RECT rect;       /* where it is */
    BOOL warped;     /* the game has put the pointer somewhere: */
    POINT warp_game; /* there, for the game */
    POINT warp_raw;  /* there on the screen, */
    DWORD warp_time; /* and then */
    POINT last;      /* where it was on the screen when the game last saw it move from there */
    SIZE offset;     /* how far off its place in the picture it was for the game then */
    SIZE moved;      /* how far it has gone from there since */
} picture;

static BOOL fill_screen(void)
{
    static int fill = -1;

    if (fill == -1)
    {
        const char *env = getenv( "FERESTRE_STRETCH" );
        fill = env && !strcmp( env, "1" );
    }
    return fill;
}

/* the biggest rectangle of a shape in the middle of an area, FALSE if that is (nearly) all of it */
static BOOL fit_rect( const RECT *area, UINT width, UINT height, RECT *rect )
{
    INT64 area_width = area->right - area->left, area_height = area->bottom - area->top;
    INT64 a = area_width * height, b = area_height * width;
    int fit_width = area_width, fit_height = area_height;

    /* 1366x768 is for a 16:9 screen, too. So are 3440x1440 and 2560x1080 for each other's. */
    if (llabs( a - b ) * 50 <= max( a, b )) return FALSE;

    if (a > b) fit_width = b / height;
    else fit_height = a / width;
    if (fit_width < 1 || fit_height < 1) return FALSE;

    rect->left   = area->left + (area_width - fit_width) / 2;
    rect->top    = area->top + (area_height - fit_height) / 2;
    rect->right  = rect->left + fit_width;
    rect->bottom = rect->top + fit_height;
    return TRUE;
}

/* the part of its monitor that a full-screen window covers */
static BOOL get_fullscreen_area( HWND hwnd, HWND root, RECT *area )
{
    DWORD style = get_window_long( root, GWL_STYLE );
    MONITORINFO info;
    UINT context;
    RECT rect;
    BOOL ret;

    if (!(style & WS_VISIBLE) || (style & WS_MINIMIZE)) return FALSE;

    context = set_thread_dpi_awareness_context( NTUSER_DPI_PER_MONITOR_AWARE );
    if ((ret = get_client_rect( hwnd, &rect, get_thread_dpi() )))
    {
        map_window_points( hwnd, 0, (POINT *)&rect, 2, get_thread_dpi() );
        info = monitor_info_from_window( hwnd, MONITOR_DEFAULTTONEAREST );
        ret = rect.left <= info.rcMonitor.left && rect.left >= info.rcMonitor.left - MONITOR_SLACK &&
              rect.top <= info.rcMonitor.top && rect.top >= info.rcMonitor.top - MONITOR_SLACK &&
              rect.right >= info.rcMonitor.right && rect.right <= info.rcMonitor.right + MONITOR_SLACK &&
              rect.bottom >= info.rcMonitor.bottom && rect.bottom <= info.rcMonitor.bottom + MONITOR_SLACK;
        if (ret) *area = map_rect_virt_to_raw( info.rcMonitor, get_thread_dpi() );
    }
    set_thread_dpi_awareness_context( context );
    return ret;
}

/***********************************************************************
 *           keep_picture_shape
 *
 * Whether a picture of that size in the window is to keep its shape, instead of being stretched.
 * Called for each frame. A size of 0 means that the window shows no picture any longer.
 */
BOOL keep_picture_shape( HWND hwnd, UINT width, UINT height )
{
    HWND root = NtUserGetAncestor( hwnd, GA_ROOT );
    RECT area, rect;
    BOOL keep;

    keep = width && height && width < 65536 && height < 65536 && root && !fill_screen() &&
           is_current_process_window( root ) && get_fullscreen_area( hwnd, root, &area ) &&
           fit_rect( &area, width, height, &rect );

    pthread_mutex_lock( &picture_lock );
    if (!keep)
    {
        if (picture.hwnd == hwnd) memset( &picture, 0, sizeof(picture) );
    }
    else if (picture.hwnd != hwnd || picture.root != root || !EqualRect( &picture.area, &area ) ||
             !EqualRect( &picture.rect, &rect ))
    {
        TRACE( "hwnd %p, %ux%u goes to %s of %s\n", hwnd, width, height,
               wine_dbgstr_rect( &rect ), wine_dbgstr_rect( &area ) );
        picture.hwnd = hwnd;
        picture.root = root;
        picture.area = area;
        picture.rect = rect;
        picture.warped = FALSE;
        memset( &picture.offset, 0, sizeof(picture.offset) );
    }
    pthread_mutex_unlock( &picture_lock );
    return keep;
}

static BOOL contains_rect( const RECT *outer, const RECT *inner )
{
    return outer->left <= inner->left && outer->right >= inner->right &&
           outer->top <= inner->top && outer->bottom >= inner->bottom;
}

/* whether another window of the process, such as a message box over the picture, has the pointer there */
static BOOL is_over_other_window( HWND root, const RECT *rect )
{
    HWND hwnd = NtUserGetForegroundWindow(), capture;
    UINT context, ex_style;
    RECT window;

    if (hwnd == root || !is_current_process_window( hwnd )) return FALSE;
    if ((capture = get_capture())) return NtUserGetAncestor( capture, GA_ROOT ) != root;

    ex_style = get_window_long( hwnd, GWL_EXSTYLE );
    if ((ex_style & WS_EX_LAYERED) && (ex_style & WS_EX_TRANSPARENT)) return FALSE;
    if (!is_window_visible( hwnd ) || is_iconic( hwnd )) return FALSE;

    context = set_thread_dpi_awareness_context( NTUSER_DPI_PER_MONITOR_AWARE );
    get_window_rect( hwnd, &window, get_thread_dpi() );
    window = map_rect_virt_to_raw( window, get_thread_dpi() );
    set_thread_dpi_awareness_context( context );
    return contains_rect( &window, rect );
}

/* get the picture that a part of the screen belongs to, if any */
static BOOL get_picture( const RECT *part, RECT *area, RECT *rect )
{
    HWND hwnd, root;

    if (!ReadPointerNoFence( (void *const *)&picture.hwnd )) return FALSE;

    pthread_mutex_lock( &picture_lock );
    hwnd  = picture.hwnd;
    root  = picture.root;
    *area = picture.area;
    *rect = picture.rect;
    pthread_mutex_unlock( &picture_lock );

    if (!hwnd || !is_window_visible( hwnd ) || is_iconic( root )) return FALSE;
    return !is_over_other_window( root, part );
}

static BOOL get_picture_at( POINT pt, RECT *area, RECT *rect )
{
    RECT part = {pt.x, pt.y, pt.x + 1, pt.y + 1};
    return get_picture( &part, area, rect ) && PtInRect( area, pt );
}

static int map_coord( int pos, int from, int from_end, int to, int to_end )
{
    pos = max( from, min( from_end - 1, pos ));
    if (from_end - from < 2) return to;
    return to + lround( (double)(pos - from) * (to_end - to - 1) / (from_end - from - 1) );
}

/* what is left of an offset, less with each movement */
static LONG fade_offset( LONG offset, int distance, LONG *moved )
{
    *moved = max( *moved, abs( distance ));
    if (offset < 0) return min( offset + *moved / 4, 0 );
    return max( offset - *moved / 4, 0 );
}

/* map a point on the screen, where the pointer was at that time, to where the game has to see it */
POINT map_point_raw_to_picture( POINT pt, DWORD time )
{
    RECT area, rect;
    POINT ret;

    if (!get_picture_at( pt, &area, &rect )) return pt;

    ret.x = map_coord( pt.x, rect.left, rect.right, area.left, area.right );
    ret.y = map_coord( pt.y, rect.top, rect.bottom, area.top, area.bottom );

    /* A game with a mouse look can put the pointer back for each frame, and turn its view by
     * how far it went from there. Don't make that more in one direction than in the other.
     * A window has more places than the picture, so also give back exactly what was asked for,
     * or the view drifts. */
    pthread_mutex_lock( &picture_lock );
    if (picture.warped && NtGetTickCount() - picture.warp_time >= WARP_TIME)
    {
        /* Don't let the pointer jump now. It gets to its place in the picture as it moves on. */
        picture.warped = FALSE;
        picture.offset.cx = picture.warp_game.x + picture.last.x - picture.warp_raw.x -
                            map_coord( picture.last.x, rect.left, rect.right, area.left, area.right );
        picture.offset.cy = picture.warp_game.y + picture.last.y - picture.warp_raw.y -
                            map_coord( picture.last.y, rect.top, rect.bottom, area.top, area.bottom );
        picture.moved.cx = picture.moved.cy = 0;
    }
    if (picture.warped)
    {
        ret.x = picture.warp_game.x + pt.x - picture.warp_raw.x;
        ret.y = picture.warp_game.y + pt.y - picture.warp_raw.y;
        /* a message can be from before that */
        if ((int)(time - picture.warp_time) >= 0) picture.last = pt;
    }
    else
    {
        ret.x += fade_offset( picture.offset.cx, pt.x - picture.last.x, &picture.moved.cx );
        ret.y += fade_offset( picture.offset.cy, pt.y - picture.last.y, &picture.moved.cy );
    }
    pthread_mutex_unlock( &picture_lock );

    ret.x = max( area.left, min( area.right - 1, ret.x ));
    ret.y = max( area.top, min( area.bottom - 1, ret.y ));
    return ret;
}

/* map a point that the game has chosen to the screen */
POINT map_point_picture_to_raw( POINT pt )
{
    RECT area, rect, clip;
    POINT raw;

    if (!get_picture_at( pt, &area, &rect )) return pt;

    raw.x = map_coord( pt.x, area.left, area.right, rect.left, rect.right );
    raw.y = map_coord( pt.y, area.top, area.bottom, rect.top, rect.bottom );

    /* it doesn't get there when the game has confined it */
    if (!get_clip_cursor( &clip, 0, MDT_RAW_DPI )) clip = rect;

    pthread_mutex_lock( &picture_lock );
    picture.warped = PtInRect( &clip, raw );
    picture.warp_game = pt;
    picture.warp_raw = raw;
    picture.warp_time = NtGetTickCount();
    picture.last = raw;
    pthread_mutex_unlock( &picture_lock );
    return raw;
}

static int map_edge( int pos, int from, int from_end, int to, int to_end, BOOL end )
{
    double ret = to + (double)(pos - from) * (to_end - to) / (from_end - from);
    return end ? ceil( ret ) : floor( ret );
}

static RECT map_rect( const RECT *rect, const RECT *from, const RECT *to )
{
    RECT ret;

    ret.left   = map_edge( rect->left, from->left, from->right, to->left, to->right, FALSE );
    ret.right  = map_edge( rect->right, from->left, from->right, to->left, to->right, TRUE );
    ret.top    = map_edge( rect->top, from->top, from->bottom, to->top, to->bottom, FALSE );
    ret.bottom = map_edge( rect->bottom, from->top, from->bottom, to->top, to->bottom, TRUE );
    return ret;
}

/* Map a clip rectangle that the game has chosen to the screen. One for the whole window stays:
 * the pointer may go over the bars then, and drivers don't have to hold it. */
RECT map_clip_picture_to_raw( RECT clip )
{
    RECT area, rect, inside;

    if (!get_picture( &clip, &area, &rect ) || contains_rect( &clip, &area )) return clip;
    if (!intersect_rect( &inside, &clip, &area )) return clip;
    return map_rect( &inside, &area, &rect );
}

/* map the clip rectangle on the screen to what the game has to see */
RECT map_clip_raw_to_picture( RECT clip )
{
    RECT area, rect, inside;

    if (!get_picture( &clip, &area, &rect ) || contains_rect( &clip, &area )) return clip;
    if (!intersect_rect( &inside, &clip, &rect )) return clip;
    return map_rect( &inside, &rect, &area );
}
