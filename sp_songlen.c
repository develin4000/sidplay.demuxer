/*
->==================================================<-
->= sidplay_demuxer - (C) Copyright 2026 OnyxSoft  =<-
->==================================================<-
->= File     : sp_songlen.c                        =<-
->==================================================<-

See sp_songlen.h. Plain C with no library calls, for the class and the
host tests alike.
*/

#include "sp_songlen.h"

#define MD5_LEN 32

static int lower(int c)
{
   return ((c >= 'A') && (c <= 'Z')) ? c + ('a' - 'A') : c;
}

/* Does the line at 'p' (at least MD5_LEN + 1 bytes) start with "md5=" ? */

static int is_key(const char *p, const char *md5)
{
   int i;

   for (i = 0; i < MD5_LEN; i++)
   {
      if (lower((unsigned char)p[i]) != lower((unsigned char)md5[i])) return 0;
   }
   return p[MD5_LEN] == '=';
}

long sp_songlen_parse(const char *s, const char **end)
{
   long min = 0, sec = 0, frac = 0, scale = 100;
   int digits = 0;

   while ((*s >= '0') && (*s <= '9'))
   {
      if (++digits > 5) return -1;          /* over 99999 minutes: not a length */
      min = min * 10 + (*s++ - '0');
   }
   if (!digits || (*s++ != ':')) return -1;

   for (digits = 0; (*s >= '0') && (*s <= '9'); digits++)
   {
      if (digits == 2) return -1;
      sec = sec * 10 + (*s++ - '0');
   }
   if (!digits || (sec > 59)) return -1;

   if ((*s == '.') && (s[1] >= '0') && (s[1] <= '9'))
   {
      for (s++; (*s >= '0') && (*s <= '9'); s++)
      {
         frac += (*s - '0') * scale;        /* digits past milliseconds are dropped */
         scale /= 10;
      }
   }

   if (end) *end = s;
   return (min * 60 + sec) * 1000 + frac;
}

/* Parses the lengths after "md5=" up to the end of the line (a NUL). */

static int parse_lengths(const char *s, unsigned long *ms, int max)
{
   int count = 0;
   long len;

   for (;;)
   {
      while ((*s == ' ') || (*s == '\t')) s++;
      if ((len = sp_songlen_parse(s, &s)) < 0) break;
      if (count < max) ms[count] = (unsigned long)len;
      count++;

      if (*s == '(')                         /* an attribute, as in 3:12(G) */
      {
         while (*s && (*s != ')')) s++;
         if (*s) s++;
      }
   }

   return count;
}

int sp_songlen_lookup(sp_read_func read, void *handle, const char *md5,
                      unsigned long *ms, int max, char *work, long worksize)
{
   long fill = 0, got, i;
   int skipping = 0, eof;

   if (worksize < 4096) return 0;

   for (i = 0; i < MD5_LEN; i++)
   {
      if (!md5[i]) return 0;
   }

   for (;;)
   {
      char *p, *end;

      /* one byte of the buffer is kept free for a NUL */

      if ((got = read(handle, work + fill, worksize - 1 - fill)) < 0) return 0;
      eof = (got == 0);
      fill += got;
      p = work;
      end = work + fill;

      /* whole lines */

      for (;;)
      {
         char *nl = p;

         while ((nl < end) && (*nl != '\n')) nl++;
         if (nl == end) break;

         if (!skipping && (nl - p > MD5_LEN) && is_key(p, md5))
         {
            *nl = 0;
            return parse_lengths(p + MD5_LEN + 1, ms, max);
         }

         skipping = 0;
         p = nl + 1;
      }

      /* the rest is a line without its end yet */

      if (eof)
      {
         if (!skipping && (end - p > MD5_LEN) && is_key(p, md5))
         {
            *end = 0;
            return parse_lengths(p + MD5_LEN + 1, ms, max);
         }
         return 0;
      }

      if ((p == work) && (fill == worksize - 1))
      {
         /* a line longer than the buffer: if it is the tune's, take the */
         /* lengths that fit, else skip to its end                       */

         if (!skipping && is_key(p, md5))
         {
            *end = 0;
            return parse_lengths(p + MD5_LEN + 1, ms, max);
         }
         skipping = 1;
         fill = 0;
         continue;
      }

      for (i = 0; i < end - p; i++) work[i] = p[i];
      fill = end - p;
   }
}
