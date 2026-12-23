/*
 * Whether Ferestre's in-game bar is open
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
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include "ntstatus.h"
#define WIN32_NO_STATUS
#include "unix_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(hid);

/* The launcher names a private directory in FERESTRE_BAR_DIR when the bar is enabled for a game. The
 * overlay writes the file "input" in it, and refreshes the heartbeat at least every 250 ms while it is
 * open. Everything else, a crashed overlay included, means that it is closed and the game has the pads. */
struct bar_input
{
    char magic[4]; /* "FBIN" */
    uint32_t version;
    uint32_t paused;
    uint32_t reserved;
    uint64_t heartbeat; /* CLOCK_MONOTONIC, nanoseconds */
    uint8_t unused[40];
};
C_ASSERT(sizeof(struct bar_input) == 64);

#define BAR_HEARTBEAT_TIMEOUT 1000000000ull
#define BAR_POLL_INTERVAL     8000000 /* ns */

static pthread_mutex_t bar_cs = PTHREAD_MUTEX_INITIALIZER;
static char *bar_path;
static int bar_fd = -1;
static LONG bar_stopping;

static BOOL bar_is_paused(void)
{
    struct bar_input input;
    struct timespec ts;
    uint64_t now;
    struct stat st;

    /* the file is read, not mapped, so that one cut short cannot crash us */
    if (bar_fd != -1 && (fstat(bar_fd, &st) || !st.st_nlink))
    {
        close(bar_fd);
        bar_fd = -1;
    }
    if (bar_fd == -1 && (bar_fd = open(bar_path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK)) == -1) return FALSE;

    if (pread(bar_fd, &input, sizeof(input), 0) != sizeof(input)) return FALSE;
    if (memcmp(input.magic, "FBIN", 4) || input.version != 1 || input.paused != 1) return FALSE;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    now = ts.tv_sec * 1000000000ull + ts.tv_nsec;
    return input.heartbeat <= now && now - input.heartbeat <= BAR_HEARTBEAT_TIMEOUT;
}

NTSTATUS bar_state_init(void *args)
{
    const char *dir = getenv("FERESTRE_BAR_DIR");

    if (!dir || dir[0] != '/') return STATUS_NOT_SUPPORTED;
    if (!bar_path && asprintf(&bar_path, "%s/input", dir) == -1)
    {
        bar_path = NULL;
        return STATUS_NO_MEMORY;
    }

    InterlockedExchange(&bar_stopping, FALSE);
    TRACE("holding gamepad input when %s says so\n", debugstr_a(bar_path));
    return STATUS_SUCCESS;
}

NTSTATUS bar_state_get(void *args)
{
    BOOL *paused = args;

    pthread_mutex_lock(&bar_cs);
    *paused = bar_is_paused();
    pthread_mutex_unlock(&bar_cs);
    return STATUS_SUCCESS;
}

/* wait until the state is different from the one given */
NTSTATUS bar_state_wait(void *args)
{
    static const struct timespec interval = {.tv_nsec = BAR_POLL_INTERVAL};
    BOOL *paused = args, previous = *paused;

    while (!InterlockedOr(&bar_stopping, 0))
    {
        bar_state_get(paused);
        if (*paused != previous) return STATUS_PENDING;
        nanosleep(&interval, NULL);
    }

    return STATUS_SUCCESS;
}

NTSTATUS bar_state_stop(void *args)
{
    InterlockedExchange(&bar_stopping, TRUE);
    return STATUS_SUCCESS;
}
