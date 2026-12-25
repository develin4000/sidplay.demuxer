/*
->==================================================<-
->= sidplay_demuxer - (C) Copyright 2026 OnyxSoft  =<-
->==================================================<-
->= File     : sp_engine.h                         =<-
->==================================================<-

A C interface to libsidplayfp (with its sidlite SID emulation) for the
class and the host tests: what a tune file holds, and a player for one of
its songs.
*/

#ifndef SP_ENGINE_H
#define SP_ENGINE_H

#ifdef __cplusplus
extern "C" {
#endif

#define SP_ERR_DATA     1        /* errors: not a tune libsidplayfp can play */
#define SP_ERR_MEMORY   2

#define SP_MAX_SONGS    256
#define SP_STR_SIZE     128      /* text buffers, including the NUL */

#define SP_MODEL_UNKNOWN 0       /* SID models */
#define SP_MODEL_6581    1
#define SP_MODEL_8580    2
#define SP_MODEL_ANY     3

#define SP_CLOCK_UNKNOWN 0       /* C64 video standards */
#define SP_CLOCK_PAL     1
#define SP_CLOCK_NTSC    2
#define SP_CLOCK_ANY     3

typedef struct sp_tune_info
{
   char title[SP_STR_SIZE];      /* PSID/RSID name, author, released: ISO-8859-1, */
   char author[SP_STR_SIZE];     /* without control characters, may be empty     */
   char released[SP_STR_SIZE];
   char format[SP_STR_SIZE];     /* libsidplayfp's name for the file format */
   char md5[33];                 /* MD5 of the file, the key to HVSC's Songlengths.md5 */
   unsigned int songs;           /* 1-256 */
   unsigned int start_song;      /* 1-songs, the song to play by default */
   unsigned int sids;            /* SID chips used */
   unsigned int sid_model;       /* SP_MODEL_..., of the first SID */
   unsigned int clock;           /* SP_CLOCK_... */
   int rsid;                     /* needs a real C64 environment (RSID) */
   int basic;                    /* a BASIC program */
   unsigned long length_ms[SP_MAX_SONGS];   /* from a PSID v5 file, 0: not given */
} sp_tune_info;

typedef struct sp_settings
{
   unsigned int rate;            /* output sample rate in Hz, 8000-192000 */
   unsigned int default_model;   /* SP_MODEL_6581 or _8580, when the tune doesn't say */
   int force_model;              /* nonzero: default_model for every tune and SID */
   unsigned int default_clock;   /* SP_CLOCK_PAL or _NTSC, when the tune doesn't say */
   int force_clock;              /* nonzero: default_clock for every tune */
   int power_on_delay;           /* 0-8191 cycles, or -1: random, as libsidplayfp does */
   unsigned int volume;          /* percent, 0-SP_MAX_VOLUME; above 100 the loudest parts clip */
} sp_settings;

#define SP_MAX_VOLUME 400

typedef struct sp_player sp_player;

/* Fills in 'settings' with the defaults: 44100 Hz, 6581, random delay,  */
/* volume 100%.                                                           */
void sp_default_settings(sp_settings *settings);

/* Reads the tune in 'buf' (PSID, RSID or a Sidplayer MUS file) into       */
/* 'info'. Returns 0, or SP_ERR_... with libsidplayfp's message copied to */
/* 'msg' (of 'msgsize' bytes; may be NULL). 'buf' isn't needed after.     */
int sp_tune_inspect(const unsigned char *buf, unsigned long len, sp_tune_info *info,
                    char *msg, unsigned long msgsize);

/* A player for song 'song' (1-songs, 0: the start song) of the tune in   */
/* 'buf', at its start. Returns NULL, sets *err and copies the message to */
/* 'msg' (may be NULL) if it can't. 'buf' isn't needed after the call.    */
sp_player *sp_player_open(const unsigned char *buf, unsigned long len, unsigned int song,
                          const sp_settings *settings, int *err, char *msg, unsigned long msgsize);

/* Renders up to 'frames' stereo frames of native endian 16-bit samples.  */
/* Returns the number rendered. Fewer than asked only when the emulation  */
/* has failed (the C64 CPU met an illegal instruction): see               */
/* sp_player_error(). A SID tune itself never ends.                       */
long sp_player_render(sp_player *p, short *out, long frames);

/* Why the player stopped, NULL if it hasn't. */
const char *sp_player_error(sp_player *p);

void sp_player_close(sp_player *p);

#ifdef __cplusplus
}
#endif

#endif
