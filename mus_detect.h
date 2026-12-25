/*
->==================================================<-
->= sidplay_demuxer - (C) Copyright 2026 OnyxSoft  =<-
->==================================================<-
->= File     : mus_detect.h                        =<-
->==================================================<-

Recognition of Compute!'s Sidplayer MUS files, which have no signature.
The test is libsidplayfp's own (detect() in libsidplayfp/src/sidtune/MUS.cpp):

   offset 0   load address (not checked)
          2   length of voice 1 data, little endian
          4   length of voice 2 data
          6   length of voice 3 data
          8   voice 1 data, voice 2 data, voice 3 data, then the credits

and each voice's data ends with the halt command, $01 $4F. The chance
that three 16-bit words at places given by the header match by accident
is about 1 in 2^48.

Plain C with no system headers: recognize.c uses it, and so does the host
test (tests/mustest.c), which checks it against libsidplayfp.
*/

#ifndef MUS_DETECT_H
#define MUS_DETECT_H

#define MUS_HEADER_SIZE  8
#define MUS_HLT_CMD      0x014F

/* The largest MUS file libsidplayfp takes: its data goes to $0900, and   */
/* Sidplayer itself starts at $E000 (MUS::mergeParts(), file size - 4).   */
#define MUS_MAX_SIZE     (0xE000 - 0x0900 + 4)

/* From the first MUS_HEADER_SIZE bytes: how many bytes of the file       */
/* mus_check() needs (the end of voice 3), or 0 if it can't be a MUS file */
/* libsidplayfp would load.                                               */

static inline unsigned long mus_needed(const unsigned char *h)
{
   unsigned long v3 = MUS_HEADER_SIZE + (h[2] | (h[3] << 8)) + (h[4] | (h[5] << 8)) + (h[6] | (h[7] << 8));

   return (v3 <= MUS_MAX_SIZE) ? v3 : 0;
}

/* Nonzero if the 'len' bytes at 'buf' (at least mus_needed() of them)    */
/* are the start of a MUS file.                                           */

static inline int mus_check(const unsigned char *buf, unsigned long len)
{
   unsigned long v1, v2, v3;

   if ((len < MUS_HEADER_SIZE) || !(v3 = mus_needed(buf)) || (v3 > len)) return 0;

   v1 = MUS_HEADER_SIZE + (buf[2] | (buf[3] << 8));
   v2 = v1 + (buf[4] | (buf[5] << 8));

   return ((((buf[v1 - 2] << 8) | buf[v1 - 1]) == MUS_HLT_CMD) &&
           (((buf[v2 - 2] << 8) | buf[v2 - 1]) == MUS_HLT_CMD) &&
           (((buf[v3 - 2] << 8) | buf[v3 - 1]) == MUS_HLT_CMD));
}

#endif
