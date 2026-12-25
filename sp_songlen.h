/*
->==================================================<-
->= sidplay_demuxer - (C) Copyright 2026 OnyxSoft  =<-
->==================================================<-
->= File     : sp_songlen.h                        =<-
->==================================================<-

Song lengths from HVSC's DOCUMENTS/Songlengths.md5, without loading it:
the file is read through in chunks to the line for one tune.

   ; /MUSICIANS/H/Hubbard_Rob/Commando.sid
   6d019ecba831a9f853675aac29a61c10=3:55.594 1:01.288 0:06 ...

The key is the MD5 of the whole tune file, in lower case hex. A length is
m:ss with an optional fraction (.5, .93, .594); attributes some older
databases put after a length, as in "3:12(G)", are skipped.
*/

#ifndef SP_SONGLEN_H
#define SP_SONGLEN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Reads up to 'len' bytes into 'buf'. Returns the bytes read, 0 at the */
/* end of the file, <0 on an error.                                      */
typedef long (*sp_read_func)(void *handle, char *buf, long len);

/* Looks up the tune with MD5 'md5' (32 hex digits). Stores up to 'max'  */
/* lengths in milliseconds in 'ms', song 1 first. Returns the number of  */
/* lengths the database has for the tune, 0 if it has none.              */
/* 'work' is a buffer of 'worksize' bytes, at least 4096.                */
int sp_songlen_lookup(sp_read_func read, void *handle, const char *md5,
                      unsigned long *ms, int max, char *work, long worksize);

/* Parses one length, "m:ss[.f]", at 's'. Returns milliseconds, or -1. */
/* *end is set past it.                                                 */
long sp_songlen_parse(const char *s, const char **end);

#ifdef __cplusplus
}
#endif

#endif
