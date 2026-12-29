/*
 * Letting go of the display when Ferestre asks for it
 *
 * Copyright 2026 the Ferestre authors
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

#if 0
#pragma makedep unix
#endif

#include "config.h"

#include <errno.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include "ntstatus.h"
#define WIN32_NO_STATUS

#include "waylanddrv.h"
#include "wine/session_away.h"
#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(waylanddrv);

BOOL wayland_can_let_go = FALSE;

static struct session_away session;

/* Threads that use the connection are counted, and wait while it is gone. */
static pthread_mutex_t users_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t users_cond = PTHREAD_COND_INITIALIZER;
static unsigned int users;
static BOOL no_users; /* no more may come */
static BOOL showing_windows; /* only for the thread that reads the events */
static __thread unsigned int user_depth;

/* for what is not needed while there is no compositor */
BOOL wayland_try_enter(void)
{
    BOOL ret;

    if (!wayland_can_let_go || user_depth)
    {
        wayland_enter();
        return TRUE;
    }
    pthread_mutex_lock(&users_mutex);
    if ((ret = !no_users))
    {
        user_depth++;
        users++;
    }
    pthread_mutex_unlock(&users_mutex);
    return ret;
}

void wayland_enter_slow(void)
{
    if (user_depth++) return;
    pthread_mutex_lock(&users_mutex);
    while (no_users) pthread_cond_wait(&users_cond, &users_mutex);
    users++;
    pthread_mutex_unlock(&users_mutex);
}

void wayland_leave_slow(void)
{
    if (--user_depth) return;
    pthread_mutex_lock(&users_mutex);
    if (!--users) pthread_cond_broadcast(&users_cond);
    pthread_mutex_unlock(&users_mutex);
}

/* whether something may have failed because of it, for those that are using the connection */
BOOL wayland_is_letting_go(void)
{
    BOOL ret;
    if (!wayland_can_let_go || user_depth != 1) return FALSE;
    pthread_mutex_lock(&users_mutex);
    ret = no_users;
    pthread_mutex_unlock(&users_mutex);
    return ret;
}

/* whether all processes are to let go, for the thread that reads the events */
BOOL wayland_let_go_asked(void)
{
    return wayland_can_let_go && session_away_asked(&session);
}

/* While windows go away and come back one by one, the focus is on one after the other. */
BOOL wayland_focus_is_settled(void)
{
    return !showing_windows && !wayland_let_go_asked();
}

void wayland_let_go_init(void)
{
    if (!session_away_init(&session)) return;
    wayland_can_let_go = TRUE;
    /* a process can start in the meantime */
    while (session_away_asked(&session))
    {
        session_away_answer(&session, "display", "away");
        usleep(SESSION_AWAY_POLL_MS * 1000);
    }
}

/* like wl_display_dispatch_queue(), for some time at most */
static BOOL wayland_dispatch_events(struct wl_event_queue *queue)
{
    struct wl_display *display = process_wayland.wl_display;
    struct pollfd pfd = {.fd = wl_display_get_fd(display), .events = POLLIN};

    if (wl_display_prepare_read_queue(display, queue) == -1)
        return wl_display_dispatch_queue_pending(display, queue) != -1;

    if (wl_display_flush(display) == -1 && errno == EAGAIN) pfd.events |= POLLOUT;
    if (poll(&pfd, 1, SESSION_AWAY_POLL_MS) > 0 && (pfd.revents & ~POLLOUT))
    {
        if (wl_display_read_events(display) == -1) return FALSE;
    }
    else wl_display_cancel_read(display);

    return wl_display_dispatch_queue_pending(display, queue) != -1;
}

/* handles events until there is what is waited for */
void wayland_wait_for(BOOL (*done)(void), ULONG timeout)
{
    ULONG start = NtGetTickCount();

    while (!done() && NtGetTickCount() - start < timeout &&
           wayland_dispatch_events(process_wayland.wl_event_queue)) {}
}

static void sync_done(void *data, struct wl_callback *wl_callback, uint32_t time)
{
    *(BOOL *)data = TRUE;
}

static const struct wl_callback_listener sync_listener = {sync_done};

/* Waits until the compositor has done everything, if it does anything. Other events are not
 * handled: that may need locks of threads that wait for the display. */
static void wayland_sync(void)
{
    struct wl_event_queue *queue;
    struct wl_callback *callback;
    struct wl_display *wrapper;
    ULONG start = NtGetTickCount();
    BOOL done = FALSE;

    if (!(queue = wl_display_create_queue(process_wayland.wl_display))) return;
    if ((wrapper = wl_proxy_create_wrapper(process_wayland.wl_display)))
    {
        wl_proxy_set_queue((struct wl_proxy *)wrapper, queue);
        callback = wl_display_sync(wrapper);
        wl_proxy_wrapper_destroy(wrapper);
        if (callback)
        {
            wl_callback_add_listener(callback, &sync_listener, &done);
            while (!done && NtGetTickCount() - start < 1000 && wayland_dispatch_events(queue)) {}
            wl_callback_destroy(callback);
        }
    }
    wl_event_queue_destroy(queue);
}

static void wayland_let_go(void)
{
    TRACE("letting go of the display\n");

    wayland_text_input_cancel();
    wayland_keyboard_release_keys();
    wayland_pointer_release_buttons();

    pthread_mutex_lock(&users_mutex);
    no_users = TRUE;
    pthread_mutex_unlock(&users_mutex);

    /* Mutter 51 may free a window twice, and crash, if its program disconnects while it still
     * waits for a picture. */
    wayland_windows_unmap();
    wayland_sync();

    /* From here on the graphics driver gets errors, win32u makes them the ordinary "out of date".
     * It also wakes the threads that wait for something from the compositor. */
    wayland_client_surfaces_set_lost();
    shutdown(wl_display_get_fd(process_wayland.wl_display), SHUT_RDWR);

    pthread_mutex_lock(&users_mutex);
    while (users) pthread_cond_wait(&users_cond, &users_mutex);
    pthread_mutex_unlock(&users_mutex);

    wayland_opengl_detach();
    wayland_client_surfaces_detach();
    wayland_windows_detach();
    wayland_shm_buffers_detach();
    wayland_window_surfaces_detach();
    wayland_process_deinit();
}

static void wayland_come_back(void)
{
    TRACE("connecting to the display again\n");

    wayland_window_surfaces_attach();
    wayland_windows_attach();
    wayland_outputs_attach();
    wayland_opengl_attach();
    wayland_data_device_attach();
    wl_display_flush(process_wayland.wl_display);

    pthread_mutex_lock(&users_mutex);
    no_users = FALSE;
    pthread_cond_broadcast(&users_cond);
    pthread_mutex_unlock(&users_mutex);

    /* this handles events, so no thread may wait any more */
    showing_windows = TRUE;
    wayland_windows_show();
    showing_windows = FALSE;
}

/***********************************************************************
 *           wayland_read_events_and_requests
 */
NTSTATUS wayland_read_events_and_requests(void)
{
    ULONG now, last = NtGetTickCount();
    BOOL refused = FALSE;

    user_depth = 1; /* the others are not to wait for this thread */
    session_away_answer(&session, "display", "here");

    for (;;)
    {
        BOOL connected = wayland_dispatch_events(process_wayland.wl_event_queue);

        now = NtGetTickCount();
        if (connected && now - last < SESSION_AWAY_POLL_MS) continue;
        last = now;

        if (!session_away_asked(&session))
        {
            if (!connected) return STATUS_UNSUCCESSFUL;
            if (refused) session_away_answer(&session, "display", "here");
            refused = FALSE;
            continue;
        }

        if (wayland_opengl_in_use())
        {
            if (!connected) return STATUS_UNSUCCESSFUL;
            if (!refused) session_away_answer(&session, "display", "cannot");
            refused = TRUE;
            continue;
        }

        wayland_let_go();
        session_away_answer(&session, "display", "away");
        while (session_away_asked(&session)) usleep(SESSION_AWAY_POLL_MS * 1000);
        /* the desktop may not have started yet */
        while (!wayland_process_init())
        {
            wayland_process_deinit();
            usleep(SESSION_AWAY_POLL_MS * 1000);
        }
        wayland_come_back();
        session_away_answer(&session, "display", "here");
    }
}
