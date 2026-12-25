/*
->==================================================<-
->= sidplay_demuxer - (C) Copyright 2026 OnyxSoft  =<-
->==================================================<-
->= File     : sp_rt_host.c                        =<-
->==================================================<-

sp_rt.h on the C library and pthreads, for the host tests. It works as
sp_rt_morphos.c does; a pool is a list of malloc()ed blocks.

Built with SP_GUARD, every block ends right at a page without access, so
that reading or writing past it faults at once, and freed blocks are
unmapped. sp_rt_live_blocks() counts the blocks not freed yet, for leak
checks.
*/

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#ifdef SP_GUARD
#include <sys/mman.h>
#endif

#include "sp_rt.h"

struct sp_pool
{
   pthread_mutex_t lock;
   struct sp_block *blocks;
};

struct sp_block                 /* 32 bytes, keeps the memory after it aligned */
{
   struct sp_pool *pool;
   struct sp_block *prev, *next;
   size_t size;
};

static pthread_mutex_t Lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t Owner;
static int Owned;
static struct sp_pool *CurrentPool;
static struct sp_handler *Handlers;
static unsigned long SystemAllocs, FailAfter, LiveBlocks;


#ifdef SP_GUARD

#define PAGE 4096

static void *raw_alloc(size_t size)
{
   size_t total = ((size + 16 + PAGE - 1) / PAGE) * PAGE + PAGE;
   unsigned char *base, *p;

   base = mmap(0, total, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
   if (base == MAP_FAILED) return NULL;
   mprotect(base + total - PAGE, PAGE, PROT_NONE);

   p = (unsigned char*)((uintptr_t)(base + total - PAGE - size) & ~(uintptr_t)7);
   memcpy(p - 16, &base, sizeof(base));
   memcpy(p - 8, &total, sizeof(total));
   return p;
}

static void raw_free(void *ptr)
{
   unsigned char *base;
   size_t total;

   memcpy(&base, (unsigned char*)ptr - 16, sizeof(base));
   memcpy(&total, (unsigned char*)ptr - 8, sizeof(total));
   munmap(base, total);
}

#else

static void *raw_alloc(size_t size) { return malloc(size); }
static void raw_free(void *ptr) { free(ptr); }

#endif


static int is_owner(void)
{
   return __atomic_load_n(&Owned, __ATOMIC_ACQUIRE) && pthread_equal(Owner, pthread_self());
}


int sp_rt_init(void)
{
   return 1;
}


void sp_rt_cleanup(void)
{
}


sp_pool *sp_pool_create(void)
{
   struct sp_pool *p = calloc(1, sizeof(*p));

   if (p) pthread_mutex_init(&p->lock, NULL);
   return p;
}


void sp_pool_delete(sp_pool *pool)
{
   struct sp_block *b, *next;

   if (!pool) return;
   for (b = pool->blocks; b; b = next)
   {
      next = b->next;
      raw_free(b);
      __atomic_sub_fetch(&LiveBlocks, 1, __ATOMIC_RELAXED);
   }
   pthread_mutex_destroy(&pool->lock);
   free(pool);
}


void sp_enter(sp_pool *pool)
{
   pthread_mutex_lock(&Lock);
   Owner = pthread_self();
   __atomic_store_n(&Owned, 1, __ATOMIC_RELEASE);
   CurrentPool = pool;
   Handlers = NULL;
}


void sp_leave(void)
{
   Handlers = NULL;
   CurrentPool = NULL;
   __atomic_store_n(&Owned, 0, __ATOMIC_RELEASE);
   pthread_mutex_unlock(&Lock);
}


void *sp_alloc(size_t size)
{
   struct sp_block *b;
   struct sp_pool *pool = is_owner() ? CurrentPool : NULL;

   if (size > SIZE_MAX / 2) return NULL;

   if (pool && FailAfter && (--FailAfter == 0)) return NULL;

   if (!(b = raw_alloc(size + sizeof(*b)))) return NULL;
   __atomic_add_fetch(&LiveBlocks, 1, __ATOMIC_RELAXED);
   b->pool = pool;
   b->size = size;
   b->prev = NULL;

   if (pool)
   {
      pthread_mutex_lock(&pool->lock);
      if ((b->next = pool->blocks)) b->next->prev = b;
      pool->blocks = b;
      pthread_mutex_unlock(&pool->lock);
   }
   else
   {
      b->next = NULL;
      __atomic_add_fetch(&SystemAllocs, 1, __ATOMIC_RELAXED);
   }

   return b + 1;
}


void sp_free(void *ptr)
{
   struct sp_block *b;
   struct sp_pool *pool;

   if (!ptr) return;
   b = (struct sp_block*)ptr - 1;

   if ((pool = b->pool))
   {
      pthread_mutex_lock(&pool->lock);
      if (b->prev) b->prev->next = b->next;
      else pool->blocks = b->next;
      if (b->next) b->next->prev = b->prev;
      pthread_mutex_unlock(&pool->lock);
   }

   raw_free(b);
   __atomic_sub_fetch(&LiveBlocks, 1, __ATOMIC_RELAXED);
}


struct sp_handler **sp_handlers(void)
{
   if (!is_owner()) sp_fatal("SP_TRY outside sp_enter()");
   return &Handlers;
}


void sp_throw(const char *msg)
{
   struct sp_handler *h;

   if (!is_owner() || !(h = Handlers)) sp_fatal(msg);

   Handlers = h->sp_prev_;
   h->sp_msg_ = msg;
   __builtin_longjmp(h->sp_jmp_, 1);
}


void sp_fatal(const char *msg)
{
   fprintf(stderr, "sp_fatal: %s\n", msg ? msg : "(null)");
   abort();
}


unsigned long sp_rt_system_allocs(void)
{
   return __atomic_load_n(&SystemAllocs, __ATOMIC_RELAXED);
}


void sp_rt_fail_alloc(unsigned long n)
{
   FailAfter = n;
}


unsigned long sp_rt_live_blocks(void)
{
   return __atomic_load_n(&LiveBlocks, __ATOMIC_RELAXED);
}
