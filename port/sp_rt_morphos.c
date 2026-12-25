/*
->==================================================<-
->= sidplay_demuxer - (C) Copyright 2026 OnyxSoft  =<-
->==================================================<-
->= File     : sp_rt_morphos.c                     =<-
->==================================================<-

sp_rt.h on exec.library. A pool is an exec memory pool, semaphore
protected, as a player may be freed by another task than the one that
set it up. Every block starts with a header naming its pool (NULL for
system memory) and its size.
*/

#define __NOLIBBASE__

#include <proto/exec.h>
#include <exec/memory.h>
#include <exec/semaphores.h>
#include <exec/alerts.h>

#include "sp_rt.h"

extern struct Library *SysBase;

#define POOL_PUDDLE     32768
#define POOL_THRESHOLD  8192

struct sp_block                 /* 16 bytes, keeps the memory after it aligned */
{
   APTR pool;
   ULONG size;                  /* including this header */
   ULONG pad[2];
};

static struct SignalSemaphore Lock;
static struct SignalSemaphore GuardLock;   /* for function-local statics (sp_cxx_morphos.cpp) */
static struct Task *volatile Owner;     /* the task inside sp_enter(), if any */
static APTR CurrentPool;
static struct sp_handler *Handlers;
static unsigned long SystemAllocs;


int sp_rt_init(void)
{
   InitSemaphore(&Lock);
   InitSemaphore(&GuardLock);
   return 1;
}


void sp_guard_lock(void)
{
   ObtainSemaphore(&GuardLock);
}


void sp_guard_unlock(void)
{
   ReleaseSemaphore(&GuardLock);
}


void sp_rt_cleanup(void)
{
}


sp_pool *sp_pool_create(void)
{
   return (sp_pool*)CreatePool(MEMF_ANY | MEMF_SEM_PROTECTED, POOL_PUDDLE, POOL_THRESHOLD);
}


void sp_pool_delete(sp_pool *pool)
{
   if (pool) DeletePool((APTR)pool);
}


void sp_enter(sp_pool *pool)
{
   ObtainSemaphore(&Lock);
   Owner = FindTask(NULL);
   CurrentPool = (APTR)pool;
   Handlers = NULL;
}


void sp_leave(void)
{
   Handlers = NULL;
   CurrentPool = NULL;
   Owner = NULL;
   ReleaseSemaphore(&Lock);
}


void *sp_alloc(size_t size)
{
   struct sp_block *b;
   ULONG total;
   APTR pool = NULL;

   if (size > 0x7FFFFFF0 - sizeof(struct sp_block)) return NULL;
   total = size + sizeof(struct sp_block);

   if (Owner == FindTask(NULL)) pool = CurrentPool;

   if (pool) b = AllocPooled(pool, total);
   else
   {
      b = AllocMem(total, MEMF_ANY);
      SystemAllocs++;
   }

   if (!b) return NULL;
   b->pool = pool;
   b->size = total;
   return b + 1;
}


void sp_free(void *ptr)
{
   struct sp_block *b;

   if (!ptr) return;
   b = (struct sp_block*)ptr - 1;
   if (b->pool) FreePooled(b->pool, b, b->size);
   else FreeMem(b, b->size);
}


struct sp_handler **sp_handlers(void)
{
   if (Owner != FindTask(NULL)) sp_fatal("SP_TRY outside sp_enter()");
   return &Handlers;
}


void sp_throw(const char *msg)
{
   struct sp_handler *h;

   if (Owner != FindTask(NULL)) sp_fatal(msg);
   if (!(h = Handlers)) sp_fatal(msg);

   Handlers = h->sp_prev_;
   h->sp_msg_ = msg;
   __builtin_longjmp(h->sp_jmp_, 1);
}


/* Can't happen. If it does, stopping this task is safer than going on. */

void sp_fatal(const char *msg)
{
   (void)msg;
   Alert(AN_Unknown | AG_BadParm);
   for (;;) Wait(0);
}


unsigned long sp_rt_system_allocs(void)
{
   return SystemAllocs;
}


void sp_rt_fail_alloc(unsigned long n)
{
   (void)n;
}
