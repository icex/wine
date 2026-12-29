/*
 * Letting go of the user's session when Ferestre asks for it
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

/* A game that is to be saved, and to go on after the computer was restarted, can't have connections
 * to the display, the sound or the system. Ferestre asks for them to be closed, and to be made again.
 *
 * It keeps a secret S, and starts the game with
 *   FERESTRE_AWAY_DIR=<a directory of its own>
 *   FERESTRE_AWAY_KEY=<SHA-256 applied N times to S, 64 hexadecimal digits>
 * Its n-th request is the file "ask" in that directory, with SHA-256 applied N - n times to S: only
 * who knows S can write the next one, and an old one does nothing. Requests with an odd number ask
 * to let go, those with an even one to come back. Every process answers in "<part>.<pid>" with
 * "here", "away", or "cannot" if it has something that can't be made again. */

#ifndef __WINE_SESSION_AWAY_H
#define __WINE_SESSION_AWAY_H

#ifndef WINE_UNIX_LIB
# error This is for the Unix side only
#endif

#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "windef.h"
#include "winbase.h"

#define SESSION_AWAY_POLL_MS 200 /* how often to look for a request */
#define SESSION_AWAY_MAX_REQUESTS 65536

struct session_away
{
    const char *dir;    /* NULL if games are not saved */
    unsigned char last[32]; /* the last request */
    unsigned char seen[32]; /* the last that was looked at, from Ferestre or not */
    BOOL away;          /* what it asks for */
    const char *answered; /* the last answer of session_away_answer_once */
};

/* SHA-256 of 32 bytes, in place */
static inline void session_away_hash( unsigned char data[32] )
{
    static const uint32_t k[64] =
    {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
    };
    static const uint32_t init[8] =
    {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
    };
    uint32_t w[64] = {0}, s[8], t1, t2;
    unsigned int i;

#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
    for (i = 0; i < 32; i++) w[i / 4] |= (uint32_t)data[i] << (24 - 8 * (i % 4));
    w[8] = 0x80000000;
    w[15] = 256;
    for (i = 16; i < 64; i++)
        w[i] = w[i - 16] + (ROR( w[i - 15], 7 ) ^ ROR( w[i - 15], 18 ) ^ (w[i - 15] >> 3)) +
               w[i - 7] + (ROR( w[i - 2], 17 ) ^ ROR( w[i - 2], 19 ) ^ (w[i - 2] >> 10));
    memcpy( s, init, sizeof(s) );
    for (i = 0; i < 64; i++)
    {
        t1 = s[7] + (ROR( s[4], 6 ) ^ ROR( s[4], 11 ) ^ ROR( s[4], 25 )) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + k[i] + w[i];
        t2 = (ROR( s[0], 2 ) ^ ROR( s[0], 13 ) ^ ROR( s[0], 22 )) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
        memmove( s + 1, s, 7 * sizeof(*s) );
        s[4] += t1;
        s[0] = t1 + t2;
    }
#undef ROR
    for (i = 0; i < 32; i++) data[i] = (s[i / 4] + init[i / 4]) >> (24 - 8 * (i % 4));
}

static inline BOOL session_away_parse( const char *str, unsigned char value[32] )
{
    unsigned int i;
    for (i = 0; i < 32; i++) if (sscanf( str + 2 * i, "%2hhx", &value[i] ) != 1) return FALSE;
    return TRUE;
}

/* what the last request asks for; must always be called on the same thread */
static inline BOOL session_away_asked( struct session_away *session )
{
    unsigned char value[32], hash[32];
    char path[PATH_MAX], str[65] = {0};
    unsigned int i;
    struct stat st;
    int fd;

    if (!session->dir) return FALSE;
    snprintf( path, sizeof(path), "%s/ask", session->dir );
    if ((fd = open( path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK )) < 0) return session->away;
    if (fstat( fd, &st ) || !S_ISREG( st.st_mode ) || read( fd, str, 64 ) != 64 ||
        !session_away_parse( str, value ) || !memcmp( value, session->seen, sizeof(value) ))
    {
        close( fd );
        return session->away;
    }
    close( fd );

    memcpy( session->seen, value, sizeof(value) );
    memcpy( hash, value, sizeof(hash) );
    for (i = 0; i < SESSION_AWAY_MAX_REQUESTS && memcmp( hash, session->last, sizeof(hash) ); i++)
        session_away_hash( hash );
    if (i == SESSION_AWAY_MAX_REQUESTS) return session->away; /* not from Ferestre */
    if (i % 2) session->away = !session->away;
    memcpy( session->last, value, sizeof(value) );
    return session->away;
}

/* whether the process may be asked to let go; answers with the state at the moment */
static inline BOOL session_away_init( struct session_away *session )
{
    const char *dir = getenv( "FERESTRE_AWAY_DIR" ), *key = getenv( "FERESTRE_AWAY_KEY" );

    if (!dir || dir[0] != '/' || !key || strlen( key ) != 64 || !session_away_parse( key, session->last ))
        return FALSE;
    session->dir = strdup( dir );
    return session->dir != NULL;
}

static inline void session_away_answer( struct session_away *session, const char *part, const char *state )
{
    char path[PATH_MAX], tmp[PATH_MAX];
    FILE *file;
    int fd;

    if (!session->dir) return;
    snprintf( path, sizeof(path), "%s/%s.%d", session->dir, part, getpid() );
    snprintf( tmp, sizeof(tmp), "%s/.%s.%d", session->dir, part, getpid() );
    if ((fd = open( tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600 )) < 0) return;
    if (!(file = fdopen( fd, "w" ))) close( fd );
    else
    {
        fprintf( file, "%s\n", state );
        fclose( file );
        rename( tmp, path );
    }
}

/* answers if this is not the last answer; state must be a constant */
static inline void session_away_answer_once( struct session_away *session, const char *part, const char *state )
{
    if (session->answered && !strcmp( session->answered, state )) return;
    session->answered = state;
    session_away_answer( session, part, state );
}

#endif /* __WINE_SESSION_AWAY_H */
