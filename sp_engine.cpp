/*
->==================================================<-
->= sidplay_demuxer - (C) Copyright 2026 OnyxSoft  =<-
->==================================================<-
->= File     : sp_engine.cpp                       =<-
->==================================================<-

sp_engine.h on libsidplayfp. Every tune and player is set up between
sp_enter() and sp_leave() with its own memory pool (port/sp_rt.h), inside
an SP_TRY: whatever libsidplayfp throws, or runs out of memory for, ends
up here, and deleting the pool frees what it left behind.
*/

#include <cstring>

#include "sidplayfp/sidplayfp.h"
#include "sidplayfp/SidTune.h"
#include "sidplayfp/SidTuneInfo.h"
#include "sidplayfp/SidConfig.h"
#include "builders/sidlite-builder/sidlite.h"
#include "sidmd5.h"

#include "sp_rt.h"
#include "sp_engine.h"

static const char ERR_NO_SAMPLES[] = "the emulation produces no samples";

/* Cycles run per libsidplayfp play() call, about 20 ms. */

static const unsigned int PLAY_CYCLES = 20000;

/* play() calls in a row giving no samples before the player gives up. */

static const int MAX_EMPTY_PLAYS = 100;

struct sp_player
{
   sp_pool *pool;
   SidTune *tune;
   SIDLiteBuilder *builder;
   sidplayfp *engine;
   short *buf;                    /* mixed stereo samples, interleaved */
   unsigned int bufsize;          /* in shorts */
   unsigned int bufpos, buflen;   /* in shorts */
   const char *error;             /* why the player stopped, NULL if it hasn't */
   int gain;                      /* volume, 65536 = 100% */
};


/*=----------------------------- copy_text() ---------------------------------*
 * Copies text from libsidplayfp, without control characters and trailing    *
 * spaces.                                                                    *
 *----------------------------------------------------------------------------*/
static void copy_text(char *dest, const char *src)
{
   int len = 0, end = 0;

   if (src)
   {
      for (; *src && (len < SP_STR_SIZE - 1); src++)
      {
         unsigned char c = (unsigned char)*src;

         if ((c < 32) || ((c >= 127) && (c < 160))) c = ' ';
         dest[len++] = (char)c;
         if (c != ' ') end = len;
      }
   }

   dest[end] = 0;
}
/*=*/

/*=----------------------------- copy_msg() ----------------------------------*
 * Copies an error message out. It may be in the pool about to be deleted     *
 * (a SID builder's message is a std::string in it).                          *
 *----------------------------------------------------------------------------*/
static void copy_msg(char *dest, unsigned long size, const char *src)
{
   unsigned long n = 0;

   if (!dest || !size) return;
   if (!src) src = "unknown error";
   while (src[n] && (n < size - 1))
   {
      dest[n] = src[n];
      n++;
   }
   dest[n] = 0;
}
/*=*/

/*=----------------------------- fill_info() ---------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static void fill_info(SidTune &tune, const unsigned char *buf, unsigned long len, sp_tune_info *info)
{
   const SidTuneInfo *ti = tune.getInfo();
   libsidplayfp::sidmd5 md5;
   unsigned int i, n = ti->numberOfInfoStrings();

   std::memset(info, 0, sizeof(*info));

   if (n > 0) copy_text(info->title, ti->infoString(0));
   if (n > 1) copy_text(info->author, ti->infoString(1));
   if (n > 2) copy_text(info->released, ti->infoString(2));
   copy_text(info->format, ti->formatString());

   md5.append(buf, (int)len);
   std::string digest = md5.getDigest();
   std::strncpy(info->md5, digest.c_str(), 32);
   info->md5[32] = 0;

   info->songs = ti->songs();
   info->start_song = ti->startSong();
   info->sids = ti->sidChips();

   switch (ti->sidModel(0))
   {
      case SidTuneInfo::SIDMODEL_6581: info->sid_model = SP_MODEL_6581; break;
      case SidTuneInfo::SIDMODEL_8580: info->sid_model = SP_MODEL_8580; break;
      case SidTuneInfo::SIDMODEL_ANY:  info->sid_model = SP_MODEL_ANY; break;
      default:                         info->sid_model = SP_MODEL_UNKNOWN; break;
   }

   switch (ti->clockSpeed())
   {
      case SidTuneInfo::CLOCK_PAL:  info->clock = SP_CLOCK_PAL; break;
      case SidTuneInfo::CLOCK_NTSC: info->clock = SP_CLOCK_NTSC; break;
      case SidTuneInfo::CLOCK_ANY:  info->clock = SP_CLOCK_ANY; break;
      default:                      info->clock = SP_CLOCK_UNKNOWN; break;
   }

   info->rsid = (ti->compatibility() == SidTuneInfo::COMPATIBILITY_R64);
   info->basic = (ti->compatibility() == SidTuneInfo::COMPATIBILITY_BASIC);

   for (i = 1; (i <= info->songs) && (i <= SP_MAX_SONGS); i++) info->length_ms[i - 1] = ti->songLength(i);
}
/*=*/

/*=----------------------------- sp_default_settings() -----------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
void sp_default_settings(sp_settings *settings)
{
   settings->rate = 44100;
   settings->default_model = SP_MODEL_6581;
   settings->force_model = 0;
   settings->default_clock = SP_CLOCK_PAL;
   settings->force_clock = 0;
   settings->power_on_delay = -1;
   settings->volume = 100;
}
/*=*/

/*=----------------------------- apply_gain() --------------------------------*
 * Scales 'n' samples by gain/65536, clipping to 16 bits.                     *
 *----------------------------------------------------------------------------*/
static void apply_gain(short *s, unsigned int n, int gain)
{
   for (unsigned int i = 0; i < n; i++)
   {
      int v = (int)(((long long)s[i] * gain) >> 16);

      if (v > 32767) v = 32767;
      else if (v < -32768) v = -32768;
      s[i] = (short)v;
   }
}
/*=*/

/*=----------------------------- sp_tune_inspect() ---------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
int sp_tune_inspect(const unsigned char *buf, unsigned long len, sp_tune_info *info,
                    char *msg, unsigned long msgsize)
{
   sp_pool *pool;
   volatile int err = 0;
   const char *volatile text = nullptr;

   if (!(pool = sp_pool_create()))
   {
      copy_msg(msg, msgsize, sp_err_no_memory);
      return SP_ERR_MEMORY;
   }

   sp_enter(pool);

   SP_TRY
   {
      SidTune *tune = new SidTune(buf, len);

      if (tune->getStatus()) fill_info(*tune, buf, len, info);
      else
      {
         err = (tune->statusString() == sp_err_no_memory) ? SP_ERR_MEMORY : SP_ERR_DATA;
         text = tune->statusString();
      }

      delete tune;
   }
   SP_CATCH(e)
   {
      err = (e == sp_err_no_memory) ? SP_ERR_MEMORY : SP_ERR_DATA;
      text = e;
   }
   SP_END

   sp_leave();
   if (err) copy_msg(msg, msgsize, text);
   sp_pool_delete(pool);

   return err;
}
/*=*/

/*=----------------------------- setup_player() ------------------------------*
 * Builds the player. Called in sp_enter(), may throw. Returns NULL and sets  *
 * *msg if libsidplayfp turns the tune down.                                  *
 *----------------------------------------------------------------------------*/
static sp_player *setup_player(sp_player *p, const unsigned char *buf, unsigned long len, unsigned int song,
                               const sp_settings *settings, const char **msg)
{
   SidConfig cfg;

   p->tune = new SidTune(buf, len);

   if (!p->tune->getStatus())
   {
      *msg = p->tune->statusString();
      return nullptr;
   }

   p->tune->selectSong(song);

   p->builder = new SIDLiteBuilder("sidplay.demuxer");
   p->engine = new sidplayfp();

   cfg.frequency = settings->rate;
   cfg.defaultSidModel = (settings->default_model == SP_MODEL_8580) ? SidConfig::MOS8580 : SidConfig::MOS6581;
   cfg.forceSidModel = settings->force_model != 0;
   cfg.defaultC64Model = (settings->default_clock == SP_CLOCK_NTSC) ? SidConfig::NTSC : SidConfig::PAL;
   cfg.forceC64Model = settings->force_clock != 0;
   cfg.powerOnDelay = (settings->power_on_delay < 0) ? SidConfig::DEFAULT_POWER_ON_DELAY :
                      (uint_least16_t)(settings->power_on_delay & SidConfig::MAX_POWER_ON_DELAY);
   cfg.sidEmulation = p->builder;

   if (!p->engine->config(cfg) || !p->engine->load(p->tune))
   {
      *msg = p->engine->error();
      return nullptr;
   }

   p->engine->initMixer(true);

   /* getBufSize() gives the most shorts (not bytes, as its doc says) one */
   /* play() and mix() can produce                                       */

   int shorts = p->engine->getBufSize(PLAY_CYCLES);

   if (shorts <= 0)
   {
      *msg = ERR_NO_SAMPLES;
      return nullptr;
   }

   p->bufsize = (unsigned int)shorts;
   p->buf = new short[p->bufsize];
   p->gain = (int)(((settings->volume > SP_MAX_VOLUME) ? SP_MAX_VOLUME : settings->volume) * 65536u / 100);

   return p;
}
/*=*/

/*=----------------------------- sp_player_open() ----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
sp_player *sp_player_open(const unsigned char *buf, unsigned long len, unsigned int song,
                          const sp_settings *settings, int *err, char *msg, unsigned long msgsize)
{
   sp_pool *pool;
   sp_player *volatile p = nullptr;
   volatile int e = 0;
   const char *volatile text = nullptr;

   if ((settings->rate < 8000) || (settings->rate > 192000))
   {
      *err = SP_ERR_DATA;
      copy_msg(msg, msgsize, "unsupported sample rate");
      return nullptr;
   }

   if (!(pool = sp_pool_create()))
   {
      *err = SP_ERR_MEMORY;
      copy_msg(msg, msgsize, sp_err_no_memory);
      return nullptr;
   }

   sp_enter(pool);

   SP_TRY
   {
      const char *why = nullptr;

      p = new sp_player();
      p->pool = pool;

      if (!setup_player(p, buf, len, song, settings, &why))
      {
         e = (why == sp_err_no_memory) ? SP_ERR_MEMORY : SP_ERR_DATA;
         text = why;
      }
   }
   SP_CATCH(x)
   {
      e = (x == sp_err_no_memory) ? SP_ERR_MEMORY : SP_ERR_DATA;
      text = x;
   }
   SP_END

   sp_leave();

   if (e)
   {
      /* no destructors: the pool goes with all of the player in it, */
      /* and nothing else was set up                                  */

      copy_msg(msg, msgsize, text);
      sp_pool_delete(pool);
      *err = e;
      return nullptr;
   }

   return p;
}
/*=*/

/*=----------------------------- sp_player_render() --------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
long sp_player_render(sp_player *p, short *out, long frames)
{
   long done = 0;
   int empty = 0;

   while (done < frames)
   {
      if (p->bufpos < p->buflen)
      {
         long n = (long)(p->buflen - p->bufpos) >> 1;

         if (n > frames - done) n = frames - done;
         std::memcpy(out + (done << 1), p->buf + p->bufpos, (size_t)n * 2 * sizeof(short));
         p->bufpos += (unsigned int)n << 1;
         done += n;
         continue;
      }

      if (p->error) break;

      int samples = p->engine->play(PLAY_CYCLES);

      if (samples < 0)
      {
         p->error = p->engine->error();
         break;
      }

      p->bufpos = 0;
      p->buflen = (samples > 0) ? p->engine->mix(p->buf, (unsigned int)samples) : 0;

      if (p->buflen > p->bufsize)          /* can't happen, getBufSize() is the most */
      {
         p->buflen = 0;
         p->error = ERR_NO_SAMPLES;
         break;
      }

      if (p->gain != 65536) apply_gain(p->buf, p->buflen, p->gain);

      if (p->buflen == 0)
      {
         if (++empty >= MAX_EMPTY_PLAYS)
         {
            p->error = ERR_NO_SAMPLES;
            break;
         }
      }
      else empty = 0;
   }

   return done;
}
/*=*/

/*=----------------------------- sp_player_error() ---------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
const char *sp_player_error(sp_player *p)
{
   return p->error;
}
/*=*/

/*=----------------------------- sp_player_close() ---------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
void sp_player_close(sp_player *p)
{
   sp_pool *pool;

   if (!p) return;
   pool = p->pool;

   /* the engine before the builder and the tune it uses */

   delete p->engine;
   delete p->builder;
   delete p->tune;
   delete[] p->buf;
   delete p;

   sp_pool_delete(pool);
}
/*=*/
