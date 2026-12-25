/*
->==================================================<-
->= sidplay_demuxer - (C) Copyright 2026 OnyxSoft  =<-
->==================================================<-
->= File     : sp_libc_morphos.c                   =<-
->==================================================<-

The C library functions libsidplayfp and the C++ library templates use,
for a class linked without a C library. Maths functions come from
libnix's libc.a (fdlibm, no other dependencies; the makefile checks
nothing else is taken from it).

Compile with -fno-builtin -fno-tree-loop-distribute-patterns, or GCC may
turn the loops below into calls to themselves.
*/

#define __NOLIBBASE__

#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dos.h>
#include <exec/execbase.h>
#include <stddef.h>
#include <stdio.h>
#include <time.h>

#include "sp_rt.h"

extern struct Library *SysBase, *DOSBase;

void *memcpy(void *dest, const void *src, size_t n)
{
   if (n) CopyMem((APTR)src, dest, n);
   return dest;
}

void *memmove(void *dest, const void *src, size_t n)
{
   unsigned char *d = dest;
   const unsigned char *s = src;

   if ((d < s) || (d >= s + n))
   {
      if (n) CopyMem((APTR)src, dest, n);    /* no overlap that matters */
   }
   else
   {
      d += n;
      s += n;
      while (n--) *--d = *--s;
   }
   return dest;
}

void *memset(void *dest, int c, size_t n)
{
   unsigned char *d = dest;

   while (n--) *d++ = (unsigned char)c;
   return dest;
}

int memcmp(const void *a, const void *b, size_t n)
{
   const unsigned char *p = a, *q = b;

   for (; n; n--, p++, q++)
   {
      if (*p != *q) return *p - *q;
   }
   return 0;
}

void *memchr(const void *s, int c, size_t n)
{
   const unsigned char *p = s;

   for (; n; n--, p++)
   {
      if (*p == (unsigned char)c) return (void*)p;
   }
   return NULL;
}

size_t strlen(const char *s)
{
   const char *p = s;

   while (*p) p++;
   return p - s;
}

int strcmp(const char *a, const char *b)
{
   while (*a && (*a == *b)) a++, b++;
   return (unsigned char)*a - (unsigned char)*b;
}

int strncmp(const char *a, const char *b, size_t n)
{
   for (; n; n--, a++, b++)
   {
      if ((*a != *b) || !*a) return (unsigned char)*a - (unsigned char)*b;
   }
   return 0;
}

char *strncpy(char *dest, const char *src, size_t n)
{
   char *d = dest;

   for (; n && *src; n--) *d++ = *src++;
   while (n--) *d++ = 0;
   return dest;
}

int tolower(int c)
{
   return ((c >= 'A') && (c <= 'Z')) ? c + ('a' - 'A') : c;
}

int toupper(int c)
{
   return ((c >= 'a') && (c <= 'z')) ? c - ('a' - 'A') : c;
}

/* libnix has ceil() but not ceilf(). Exact: every float is a double. */

double ceil(double x);

float ceilf(float x)
{
   return (float)ceil((double)x);
}

/* Seconds since 1970, for libsidplayfp's random seed. DOS can only be */
/* called from a process; a plain task gets a seed from the clock      */
/* exec keeps instead.                                                 */

time_t time(time_t *t)
{
   struct Task *me = FindTask(NULL);
   time_t now;

   if (me->tc_Node.ln_Type == NT_PROCESS)
   {
      struct DateStamp ds;

      DateStamp(&ds);
      now = ((time_t)ds.ds_Days * 1440 + ds.ds_Minute) * 60 + ds.ds_Tick / TICKS_PER_SECOND
            + 252460800;                     /* 1970-01-01 to 1978-01-01 */
   }
   else now = (time_t)((struct ExecBase*)SysBase)->ex_EClockFrequency ^ (time_t)(IPTR)me;

   if (t) *t = now;
   return now;
}

/* Static destructors are never run: the class is a library, and the  */
/* only one registered (libsidplayfp's NullSid) frees nothing.         */

int atexit(void (*func)(void))
{
   (void)func;
   return 0;
}

/* stdio. libsidplayfp only uses it for CPU tracing, which the class    */
/* never turns on (sidplayfp::debug()); getting here is a bug.          */

static FILE *std_files[3];      /* stdin, stdout, stderr: none */
FILE **__sF = std_files;

int fprintf(FILE *f, const char *fmt, ...)
{
   (void)f; (void)fmt;
   sp_fatal("fprintf");
}

int printf(const char *fmt, ...)
{
   (void)fmt;
   sp_fatal("printf");
}

int fputc(int c, FILE *f)
{
   (void)c; (void)f;
   sp_fatal("fputc");
}

size_t fwrite(const void *p, size_t size, size_t n, FILE *f)
{
   (void)p; (void)size; (void)n; (void)f;
   sp_fatal("fwrite");
}

int fflush(FILE *f)
{
   (void)f;
   sp_fatal("fflush");
}
