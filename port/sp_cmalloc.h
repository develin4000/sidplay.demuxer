/*
->==================================================<-
->= sidplay_demuxer - (C) Copyright 2026 OnyxSoft  =<-
->==================================================<-
->= File     : sp_cmalloc.h                        =<-
->==================================================<-

Forced into the C files of libsidplayfp (emu8950) with -include: their
malloc(), calloc() and free() go to the pools of sp_rt.h, as operator new does.
emu8950 doesn't check what malloc() returns, so sp_xmalloc() throws
"out of memory" with sp_throw() in place of returning NULL.
*/

#ifndef SP_CMALLOC_H
#define SP_CMALLOC_H

#include <stdlib.h>
#include "sp_rt.h"

#ifdef __cplusplus
extern "C" {
#endif

void *sp_xmalloc(size_t size);
void *sp_xcalloc(size_t n, size_t size);

#ifdef __cplusplus
}
#endif

#define malloc(size)    sp_xmalloc(size)
#define calloc(n, size) sp_xcalloc(n, size)
#define free(ptr)       sp_free(ptr)

#endif
