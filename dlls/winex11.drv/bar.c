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

#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "x11drv.h"

/* The same file as in winebus.sys/bar_state.c, which says more about it. */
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
#define BAR_POLL_INTERVAL     8000000ull

static uint64_t get_time(void)
{
    struct timespec ts;

    clock_gettime( CLOCK_MONOTONIC, &ts );
    return ts.tv_sec * 1000000000ull + ts.tv_nsec;
}

static BOOL bar_is_paused( const char *path )
{
    static int fd = -1;
    struct bar_input input;
    struct stat st;
    uint64_t now;

    if (fd != -1 && (fstat( fd, &st ) || !st.st_nlink))
    {
        close( fd );
        fd = -1;
    }
    if (fd == -1 && (fd = open( path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK )) == -1) return FALSE;

    if (pread( fd, &input, sizeof(input), 0 ) != sizeof(input)) return FALSE;
    if (memcmp( input.magic, "FBIN", 4 ) || input.version != 1 || input.paused != 1) return FALSE;

    /* only now, or a heartbeat written meanwhile would be from the future */
    now = get_time();
    return input.heartbeat <= now && now - input.heartbeat <= BAR_HEARTBEAT_TIMEOUT;
}

/***********************************************************************
 *           x11drv_bar_is_open
 *
 * The bar has the keyboard and the pointer grabbed for as long as this says so. Mice can report
 * thousands of times a second, so the file is not read for each event.
 */
BOOL x11drv_bar_is_open(void)
{
    static pthread_mutex_t bar_mutex = PTHREAD_MUTEX_INITIALIZER;
    static uint64_t checked;
    static char *path;
    static BOOL paused;
    const char *dir;
    uint64_t now;
    BOOL ret;

    /* set for the whole process, or not at all */
    if (!(dir = getenv( "FERESTRE_BAR_DIR" )) || dir[0] != '/') return FALSE;

    pthread_mutex_lock( &bar_mutex );
    now = get_time();
    if (!path && asprintf( &path, "%s/input", dir ) == -1) path = NULL;
    if (path && (!checked || now - checked >= BAR_POLL_INTERVAL))
    {
        paused = bar_is_paused( path );
        checked = now;
    }
    ret = paused;
    pthread_mutex_unlock( &bar_mutex );
    return ret;
}
