/*
->==================================================<-
->= sidplay_demuxer - (C) Copyright 2026 OnyxSoft  =<-
->==================================================<-
->= File     : sp_rt.h                             =<-
->==================================================<-

Runtime for libsidplayfp in the class: memory pools, the lock tunes and
players are set up under, and sp_throw(). sp_rt_morphos.c implements it on
exec.library, sp_rt_host.c on the C library and pthreads for the tests.

Setting up a tune or a player happens between sp_enter() and sp_leave(),
one task at a time. In between, everything the task allocates (operator
new, malloc in libsidplayfp) comes from the pool given to sp_enter(), and
sp_throw() jumps back to the task's SP_TRY. Deleting the pool frees it
all, including what a throw left behind with no destructor run.

Outside sp_enter() memory comes from the system. Playing a tune
allocates nothing (the host tests check it), and doesn't throw.
*/

#ifndef SP_RT_H
#define SP_RT_H

#include <stddef.h>
#include "sp_except.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sp_pool sp_pool;

/* Once, before anything else / when done. sp_rt_init() returns 0 on failure. */
int sp_rt_init(void);
void sp_rt_cleanup(void);

/* A new, empty pool, NULL without memory. */
sp_pool *sp_pool_create(void);

/* Frees the pool and everything still allocated from it. */
void sp_pool_delete(sp_pool *pool);

/* Takes the setup lock and makes 'pool' the task's pool for allocations; */
/* starts with no handlers. sp_leave() gives the lock back.               */
void sp_enter(sp_pool *pool);
void sp_leave(void);

/* Allocates 'size' bytes, from the pool inside sp_enter(), else from the */
/* system. NULL without memory. sp_free() frees either.                   */
void *sp_alloc(size_t size);
void sp_free(void *ptr);

/* The message operator new and sp_xmalloc() throw without memory. */
/* Compare it by address.                                           */
extern const char sp_err_no_memory[];

/* Something that can't happen did: no handler for sp_throw(), say. */
__attribute__((noreturn)) void sp_fatal(const char *msg);

/* For the tests: allocations made outside sp_enter() so far; and making  */
/* the n:th pool allocation from now fail (0: none fails).                */
unsigned long sp_rt_system_allocs(void);
void sp_rt_fail_alloc(unsigned long n);

/* Host tests only (sp_rt_host.c): blocks allocated and not freed yet. */
unsigned long sp_rt_live_blocks(void);

#ifdef __cplusplus
}
#endif

#endif
