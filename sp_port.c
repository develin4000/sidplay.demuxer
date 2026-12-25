/*
->==================================================<-
->= sidplay_demuxer - (C) Copyright 2026 OnyxSoft  =<-
->==================================================<-
->= File     : sp_port.c                           =<-
->==================================================<-

See sp_port.h. Songs are switched inside sp_port_render(), so a pull that
crosses the end of a song gets the end of one and the start of the next
in the same buffer, without a gap.
*/

#include "sp_port.h"

/*=----------------------------- song_at() -----------------------------------*
 * The song 'n' songs after the start song, as ports count them.              *
 *----------------------------------------------------------------------------*/
static unsigned int song_at(const sp_tune_info *info, unsigned int n)
{
   return (info->start_song - 1 + n) % info->songs + 1;
}
/*=*/

/*=----------------------------- sp_port_song_frames() -----------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
long long sp_port_song_frames(const sp_port *p, unsigned int song)
{
   return ((long long)p->info->length_ms[song - 1] * p->settings->rate + 999) / 1000;
}
/*=*/

/*=----------------------------- sp_port_init() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
int sp_port_init(sp_port *p, unsigned int port, int all, const unsigned char *data, unsigned long size,
                 const sp_tune_info *info, const sp_settings *settings, sp_port_log_func log, void *log_ctx)
{
   unsigned int i;

   p->frame_counter = 0;
   p->port = port;
   p->chain = 1;
   p->index = 0;
   p->ended = 0;
   p->player = 0;
   p->data = data;
   p->size = size;
   p->info = info;
   p->settings = settings;
   p->log = log;
   p->log_ctx = log_ctx;
   p->song = song_at(info, port - 1);

   if (all && (port == 1) && (info->songs > 1))
   {
      p->chain = info->songs;

      for (i = 0; i < info->songs; i++)
      {
         if (!info->length_ms[i]) p->chain = 1;           /* a song without end */
      }
   }

   p->frame_length = 0;

   if (p->chain == 1) p->frame_length = sp_port_song_frames(p, p->song);
   else for (i = 0; i < p->chain; i++) p->frame_length += sp_port_song_frames(p, song_at(info, i));

   p->segment_end = (p->chain == 1) ? p->frame_length : sp_port_song_frames(p, p->song);

   return p->chain > 1;
}
/*=*/

/*=----------------------------- open_song() ---------------------------------*
 * A player for p->song, logging if it fails.                                 *
 *----------------------------------------------------------------------------*/
static int open_song(sp_port *p, char *msg, unsigned long msgsize)
{
   char why[128];
   int err = 0;

   if (!msg)
   {
      msg = why;
      msgsize = sizeof(why);
   }

   if (!(p->player = sp_player_open(p->data, p->size, p->song, p->settings, &err, msg, msgsize)))
   {
      if (p->log) p->log(p->log_ctx, p->song, msg);
      return err ? err : SP_ERR_DATA;
   }
   return 0;
}
/*=*/

/*=----------------------------- sp_port_stop() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
void sp_port_stop(sp_port *p)
{
   if (p->player)
   {
      sp_player_close(p->player);
      p->player = 0;
   }
}
/*=*/

/*=----------------------------- sp_port_start() -----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
int sp_port_start(sp_port *p, char *msg, unsigned long msgsize)
{
   sp_port_stop(p);

   /* back to the first song and the full length (a crash shortens it) */

   sp_port_init(p, p->port, p->chain > 1, p->data, p->size, p->info, p->settings, p->log, p->log_ctx);

   return open_song(p, msg, msgsize);
}
/*=*/

/*=----------------------------- skip_rest() ---------------------------------*
 * The song playing ends now: what was left of it comes off the length.       *
 *----------------------------------------------------------------------------*/
static void skip_rest(sp_port *p)
{
   if (p->segment_end > p->frame_counter)
   {
      p->frame_length -= p->segment_end - p->frame_counter;
      p->segment_end = p->frame_counter;
   }
}
/*=*/

/*=----------------------------- next_song() ---------------------------------*
 * Goes on with the next song of the chain. Returns 0 after the last one.     *
 *----------------------------------------------------------------------------*/
static int next_song(sp_port *p)
{
   sp_port_stop(p);

   p->ended = 0;

   while (p->index + 1 < p->chain)
   {
      p->index++;
      p->song = song_at(p->info, p->index);
      p->segment_end += sp_port_song_frames(p, p->song);

      if (!open_song(p, 0, 0)) return 1;
      skip_rest(p);                                      /* can't play it: skip it */
   }
   return 0;
}
/*=*/

/*=----------------------------- sp_port_render() ----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
long sp_port_render(sp_port *p, short *out, long frames)
{
   long done = 0;

   while (done < frames)
   {
      long n = frames - done, got;

      if (p->ended || (p->segment_end && (p->frame_counter >= p->segment_end)))
      {
         if ((p->chain == 1) || !next_song(p)) break;
         continue;
      }

      if (!p->player) break;

      if (p->segment_end && (p->segment_end - p->frame_counter < n)) n = (long)(p->segment_end - p->frame_counter);

      got = sp_player_render(p->player, out + 2 * done, n);
      p->frame_counter += got;
      done += got;

      if (got < n)                                       /* the C64 crashed */
      {
         const char *why = sp_player_error(p->player);

         if (p->log) p->log(p->log_ctx, p->song, why ? why : "stopped");

         /* ended: further pulls end at once, without logging again; the */
         /* length shrinks to what was played (the end of a chain stays  */
         /* where it was, less this song's rest)                         */

         p->ended = 1;
         skip_rest(p);
      }
   }

   return done;
}
/*=*/
