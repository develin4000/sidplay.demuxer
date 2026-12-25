/*
->==================================================<-
->= sidplay_demuxer - (C) Copyright 2026 OnyxSoft  =<-
->==================================================<-
->= File     : sp_port.h                           =<-
->==================================================<-

What one output port of the class plays: one song for its length, or with
PlayAllSongs (port 1) all the songs of the tune one after another, each
for its own length. Plain C on sp_engine.h, no Reggae, so the host tests
(tests/porttest.c) run the same code as the class.
*/

#ifndef SP_PORT_H
#define SP_PORT_H

#include "sp_engine.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Called when a song stops early (the emulated C64 crashed) or can't be */
/* opened; with all songs, the port goes on with the next one.            */
typedef void (*sp_port_log_func)(void *ctx, unsigned int song, const char *msg);

typedef struct sp_port
{
   long long frame_counter;      /* frames played since the port started */
   long long frame_length;       /* frames the port plays in all, 0: no end */
   long long segment_end;        /* frame_counter at the end of the song playing, 0: no end */
   unsigned int port;            /* 1-songs */
   unsigned int chain;           /* songs the port plays: 1, or all of them */
   unsigned int index;           /* which of them is playing, 0-chain-1 */
   unsigned int song;            /* the song playing (or to play first), 1-songs */
   int ended;                    /* the song playing stopped early (crashed) */
   sp_player *player;            /* NULL until sp_port_start() */

   const unsigned char *data;    /* the tune file, kept by the caller */
   unsigned long size;
   const sp_tune_info *info;     /* kept by the caller; length_ms[] filled in */
   const sp_settings *settings;
   sp_port_log_func log;
   void *log_ctx;
} sp_port;

/* Port 'port' (1-songs) plays the song 'port - 1' after the start song;   */
/* port 1 with 'all' nonzero plays every song from the start song on.      */
/* Returns nonzero if the port plays all songs: not if the tune has only   */
/* one, or a song has no end (length_ms 0). Opens nothing.                 */
int sp_port_init(sp_port *p, unsigned int port, int all, const unsigned char *data, unsigned long size,
                 const sp_tune_info *info, const sp_settings *settings, sp_port_log_func log, void *log_ctx);

/* (Re)starts the port at its first song. Returns 0, or SP_ERR_... and the */
/* message in 'msg' if the first song can't be opened.                     */
int sp_port_start(sp_port *p, char *msg, unsigned long msgsize);

/* Renders up to 'frames' stereo frames. Fewer only at the end: the last   */
/* song ended, or the C64 crashed in it.                                   */
long sp_port_render(sp_port *p, short *out, long frames);

/* Closes the player; sp_port_start() can start the port again. */
void sp_port_stop(sp_port *p);

/* Frames a song plays at the port's sample rate, 0: no end. */
long long sp_port_song_frames(const sp_port *p, unsigned int song);

#ifdef __cplusplus
}
#endif

#endif
