/*
->==================================================<-
->= sidplay_demuxer - (C) Copyright 2026 OnyxSoft  =<-
->==================================================<-
->= Version  : 51.1                                =<-
->= File     : class.c                             =<-
->= Author   : Stefan Blixth                       =<-
->= Compiled : 2026-12-21                          =<-
->==================================================<-

Reggae demuxer for Commodore 64 SID tunes (PSID, RSID and Compute!'s
Sidplayer MUS), playing with libsidplayfp and its sidlite SID emulation.
Built like modplay.demuxer and protracker.demuxer.

Every song of a tune is an output port: port 1 plays the tune's default
song, the next ports the songs after it, wrapping around to song 1. A SID
tune plays for ever, so a song ends after its length in a PSID v5 file or
in HVSC's Songlengths.md5, else after a default length. See README.md for
the ENV: settings.

Thanks to : Leandro Nini and the libsidplayfp authors (GPLv2+)
            Mihaly Horvath (Hermit) for cRSID, which sidlite is based on
            Grzegorz Kraszewski for Reggae and examples
*/

/* Includes... */

typedef char* STRPTR;
typedef const char* CONST_STRPTR;
#define STRPTR_TYPEDEF

#define __NOLIBBASE__

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <proto/multimedia.h>
#include <exec/resident.h>
#include <exec/libraries.h>
#include <dos/dosextens.h>
#include <dos/var.h>
#include <libraries/query.h>
#include <clib/alib_protos.h>
#include <clib/debug_protos.h>
#include <classes/multimedia/multimedia.h>
#include <classes/multimedia/sound.h>
#include <classes/multimedia/metadata.h>
#include <libraries/charsets.h>
#include <libvstring.h>

/* basic defs and structures... */

#define SUPERCLASS "multimedia.class"

#include "class_version.h"
#include "sp_engine.h"
#include "sp_songlen.h"
#include "sp_port.h"
#include "port/sp_rt.h"
#include "debug.h"


#define SP_READ_CHUNK       65536            // Bytes pulled from the source per MMM_Pull.
#define SP_MAX_FILE         0x20000          // Larger than any SID tune (64 KB of C64 memory and headers).
#define SP_DB_WORKSIZE      65536            // Buffer for reading Songlengths.md5.
#define SP_DEFAULT_LENGTH   180              // Seconds a song plays when its length isn't known.

/* ENV: variables */

#define ENV_SONGLENGTHS     "sidplay.demuxer/Songlengths"
#define ENV_DEFAULTLENGTH   "sidplay.demuxer/DefaultLength"
#define ENV_SIDMODEL        "sidplay.demuxer/SIDModel"
#define ENV_VOLUME          "sidplay.demuxer/Volume"
#define ENV_FORCECLOCK      "sidplay.demuxer/ForceClock"
#define ENV_PLAYALLSONGS    "sidplay.demuxer/PlayAllSongs"

struct ClassBase
{
   struct Library          LibNode;
   Class                  *Class;
   APTR                    Seglist;
   struct SignalSemaphore  BaseLock;
   BOOL                    InitFlag;
   const struct TagItem   *Attributes;
};


struct PortData
{
   sp_port Port;                         // What the port plays (sp_port.h); its player is
                                         // opened when the port is set up.
   LONG TrackNum;                        // Song number, for MMETA_TrackNum (kept: passed by pointer).
   char Title[SP_STR_SIZE + 24];         // "Title (2/5)", for MMETA_Title of the port.
};


struct ObjData
{
   char *DataFormat;                     // Data format string, returned by MMA_DataFormat.
   LONG SampleRate;                      // Sample rate, common for all the outputs.
   ULONG Songs;                          // Number of songs and output ports.
   struct PortData *Outputs;             // Array of outputs. Created at MMM_Setup() on input.
   UBYTE *TuneData;                      // Whole tune file, loaded at MMM_Setup() on input.
   LONG TuneSize;                        // Size of TuneData in bytes.
   sp_tune_info *Info;                   // What the tune file holds.
   sp_settings Settings;                 // Player settings.
   BOOL PlayAll;                         // PlayAllSongs: port 1 plays every song in turn.
};


struct Library *SysBase, *DOSBase, *IntuitionBase, *UtilityBase, *MultimediaBase;


ULONG InputFormats[] =
{
   MMF_STREAM,
   0
};

ULONG OutputFormats[] =
{
   MMFC_AUDIO_INT16,
   0
};

#define OBJNAME(obj) XGet(obj, MMA_ObjectName)
#define GET_BASE struct ClassBase *cb = (struct ClassBase*)cl->cl_UserData
#define GET_DATA struct ObjData *d = INST_DATA(cl, obj)
#define UNUSED __attribute__((unused))

/* Prototypes... */

struct Library *LibInit(struct Library *unused, APTR seglist, struct Library *sysb);
struct Library *LibOpen(void);
ULONG LibClose(void);
APTR LibExpunge(void);
ULONG LibReserved(void);
Class *GetClass(void);
IPTR ClassDispatcher(void);



/*=----------------------------- dummy_function() ----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
LONG dummy_function(void)
{
   debug_print(CLASSNAME " : %s (%d)\n", __func__, __LINE__);
   return -1;
}
/*=*/


/* Resident... */

const char LibName[] = CLASSNAME;
const UBYTE VTag[] = VERSTAG;


struct Resident ROMTag =
{
   RTC_MATCHWORD,
   &ROMTag,
   &ROMTag + 1,
   RTF_EXTENDED | RTF_PPC,
   VERSION,
   NT_LIBRARY,
   0,
   (STRPTR)LibName,
   VSTRING,
   (APTR)LibInit,
   REVISION,
   0
};

APTR JumpTable[] =
{
   (APTR)FUNCARRAY_32BIT_NATIVE,
   (APTR)LibOpen,
   (APTR)LibClose,
   (APTR)LibExpunge,
   (APTR)LibReserved,
   (APTR)GetClass,
   (APTR)0xFFFFFFFF
};


/*=----------------------------- init_class() --------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static const struct EmulLibEntry ClassDispatcher_gate =
{
   TRAP_LIB,
   0,
   (void(*)(void))ClassDispatcher
};


Class *init_class(struct ClassBase *cb)
{
   Class *cl = NULL;

   if ((cl = MakeClass(LibName, SUPERCLASS, NULL, sizeof(struct ObjData), 0)))
   {
      cl->cl_Dispatcher.h_Entry = (HOOKFUNC)&ClassDispatcher_gate;
      cl->cl_UserData = (ULONG)cb;
      AddClass(cl);
   }
   cb->Class = cl;

   return cl;
}
/*=*/

/*=----------------------------- init_resources() ----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
BOOL init_resources(struct ClassBase *cb)
{
   if (!(DOSBase = OpenLibrary("dos.library", 50))) return FALSE;
   if (!(IntuitionBase = OpenLibrary("intuition.library", 50))) return FALSE;
   if (!(UtilityBase = OpenLibrary("utility.library", 50))) return FALSE;
   if (!(MultimediaBase = OpenLibrary("Multimedia/multimedia.class", 55))) return FALSE;
   if (!sp_rt_init()) return FALSE;
   if (!(init_class(cb))) return FALSE;

   return TRUE;
}
/*=*/

/*=----------------------------- free_resources() ----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
void free_resources(void)
{
   sp_rt_cleanup();
   if (MultimediaBase) CloseLibrary(MultimediaBase);
   if (UtilityBase) CloseLibrary(UtilityBase);
   if (IntuitionBase) CloseLibrary(IntuitionBase);
   if (DOSBase) CloseLibrary(DOSBase);
   return;
}
/*=*/

/*=----------------------------- LibInit() -----------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
struct ClassBase *lib_init(struct ClassBase *cb, APTR seglist, UNUSED struct Library *sysbase)
{
   InitSemaphore(&cb->BaseLock);
   cb->Seglist = seglist;
   cb->Attributes = 0;
   return cb;
}

struct Library *LibInit(struct Library *unused, APTR seglist, struct Library *sysbase)
{
   unused = unused;     /* suppress warning */
   SysBase = sysbase;

   return (NewCreateLibraryTags(
      LIBTAG_FUNCTIONINIT, (ULONG)JumpTable,
      LIBTAG_LIBRARYINIT,  (ULONG)lib_init,
      LIBTAG_MACHINE,      MACHINE_PPC,
      LIBTAG_BASESIZE,     sizeof(struct ClassBase),
      LIBTAG_SEGLIST,      (ULONG)seglist,
      LIBTAG_TYPE,         NT_LIBRARY,
      LIBTAG_NAME,         (ULONG)ROMTag.rt_Name,
      LIBTAG_IDSTRING,     (ULONG)ROMTag.rt_IdString,
      LIBTAG_FLAGS,        LIBF_CHANGED | LIBF_SUMUSED,
      LIBTAG_VERSION,      VERSION,
      LIBTAG_REVISION,     REVISION,
      LIBTAG_PUBLIC,       TRUE,
   TAG_END));
}
/*=*/

/*=----------------------------- LibOpen() -----------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
struct Library *LibOpen(void)
{
   struct ClassBase *cb = (struct ClassBase*)REG_A6;
   struct Library *lib = (struct Library*)cb;

   ObtainSemaphore(&cb->BaseLock);

   if (!cb->InitFlag)
   {
      if (init_resources(cb)) cb->InitFlag = TRUE;
      else
      {
         free_resources();
         lib = NULL;
      }
   }

   if (lib)
   {
      cb->LibNode.lib_Flags &= ~LIBF_DELEXP;
      cb->LibNode.lib_OpenCnt++;
   }

   ReleaseSemaphore(&cb->BaseLock);
   return lib;
}
/*=*/

/*=----------------------------- LibExpunge() --------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
APTR lib_expunge(struct ClassBase *cb)
{
   APTR seglist = NULL;

   ObtainSemaphore(&cb->BaseLock);

   if (cb->LibNode.lib_OpenCnt == 0)
   {
      if (!cb->Class || FreeClass(cb->Class))
      {
         cb->Class = NULL;
         Forbid();
         Remove((struct Node*)cb);
         Permit();
         free_resources();
         seglist = cb->Seglist;
         FreeMem((UBYTE*)cb - cb->LibNode.lib_NegSize, cb->LibNode.lib_NegSize + cb->LibNode.lib_PosSize);
         cb = NULL;    /* freed memory, no more valid */
      }
      if (cb && cb->Class) AddClass(cb->Class);   /* class still has objects, can't expunge yet */
   }
   else cb->LibNode.lib_Flags |= LIBF_DELEXP;

   if (cb) ReleaseSemaphore(&cb->BaseLock);

   return seglist;
}


APTR LibExpunge(void)
{
   struct ClassBase *cb = (struct ClassBase*)REG_A6;

   return(lib_expunge(cb));
}
/*=*/


/*=----------------------------- LibClose() ----------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
ULONG LibClose(void)
{
   struct ClassBase *cb = (struct ClassBase*)REG_A6;
   ULONG ret = 0;

   ObtainSemaphore(&cb->BaseLock);

   if (--cb->LibNode.lib_OpenCnt == 0)
   {
      if (cb->LibNode.lib_Flags & LIBF_DELEXP) ret = (ULONG)lib_expunge(cb);
   }

   ReleaseSemaphore(&cb->BaseLock);
   return ret;
}
/*=*/


/*=----------------------------- LibReserved() -------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
ULONG LibReserved(void)
{
   return 0;
}
/*=*/

/*=----------------------------- GetClass() ----------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
Class *GetClass(void)
{
   struct ClassBase *cb = (struct ClassBase*)REG_A6;

   return cb->Class;
}
/*=*/


/* Implementation... */

/*=----------------------------- pull_input() --------------------------------*
 * Reads up to 'length' bytes from the input port (0), in chunks, until the   *
 * buffer is full or a pull returns nothing. Returns the bytes actually read. *
 *----------------------------------------------------------------------------*/
static LONG pull_input(Object *obj, UBYTE *buffer, LONG length)
{
   LONG total = 0;

   while (total < length)
   {
      LONG chunk = length - total;
      LONG got;

      if (chunk > SP_READ_CHUNK) chunk = SP_READ_CHUNK;
      got = DoMethod(obj, MMM_Pull, 0, (IPTR)(buffer + total), chunk);
      if (got <= 0) break;             /* end of stream or error */
      total += got;                    /* a short read is not the end yet */
   }

   return total;
}
/*=*/

/*=----------------------------- read_tune() ---------------------------------*
 * Reads the whole input stream, which may be neither seekable nor say how    *
 * long it is. A stream longer than any tune is turned down.                  *
 *----------------------------------------------------------------------------*/
static LONG read_tune(Object *obj, UBYTE **data, LONG *length)
{
   UBYTE *buf;
   LONG len;

   if (!(buf = AllocVec(SP_MAX_FILE, MEMF_ANY))) return MMERR_OUT_OF_MEMORY;

   len = pull_input(obj, buf, SP_MAX_FILE);

   if ((len <= 0) || (len >= SP_MAX_FILE))
   {
      FreeVec(buf);
      return MMERR_WRONG_DATA;
   }

   *data = buf;
   *length = len;
   return 0;
}
/*=*/

/*=----------------------------- is_process() --------------------------------*
 * DOS can only be called from a process.                                     *
 *----------------------------------------------------------------------------*/
static BOOL is_process(void)
{
   return FindTask(NULL)->tc_Node.ln_Type == NT_PROCESS;
}
/*=*/

/*=----------------------------- get_env() -----------------------------------*
 * Reads an ENV: variable into 'buf'. Returns FALSE if it isn't set.          *
 *----------------------------------------------------------------------------*/
static BOOL get_env(CONST_STRPTR name, char *buf, LONG size)
{
   if (!is_process()) return FALSE;
   return GetVar(name, buf, size, GVF_GLOBAL_ONLY) > 0;
}
/*=*/

/*=----------------------------- read_settings() -----------------------------*
 * The player settings, and the default song length in milliseconds (0: no   *
 * end).                                                                      *
 *----------------------------------------------------------------------------*/
static ULONG read_settings(struct ObjData *d)
{
   char buf[32];
   ULONG length = SP_DEFAULT_LENGTH * 1000;

   sp_default_settings(&d->Settings);
   d->Settings.rate = d->SampleRate;

   /* "8580" (or "85xx"): an 8580 when the tune doesn't say which SID;     */
   /* "8580 FORCE" (or "6581 FORCE"): that model for every tune and SID    */

   if (get_env(ENV_SIDMODEL, buf, sizeof(buf)))
   {
      LONG i;

      if ((buf[0] == '8') && (buf[1] == '5')) d->Settings.default_model = SP_MODEL_8580;
      else if ((buf[0] == '6') && (buf[1] == '5')) d->Settings.default_model = SP_MODEL_6581;
      else buf[0] = 0;                               /* no model: no FORCE */

      for (i = 0; buf[i] && (i < (LONG)sizeof(buf) - 5); i++)
      {
         if (((buf[i] | 0x20) == 'f') && ((buf[i + 1] | 0x20) == 'o') && ((buf[i + 2] | 0x20) == 'r') &&
             ((buf[i + 3] | 0x20) == 'c') && ((buf[i + 4] | 0x20) == 'e'))
         {
            d->Settings.force_model = 1;
            break;
         }
      }
   }

   /* "PAL" or "NTSC": that C64 for every tune, whatever the tune says */

   if (get_env(ENV_FORCECLOCK, buf, sizeof(buf)))
   {
      LONG n;

      for (n = 0; buf[n] && (buf[n] != ' ') && (buf[n] != '\t') && (buf[n] != '\n'); n++);
      buf[n] = 0;

      if (!Stricmp((STRPTR)buf, (STRPTR)"PAL"))
      {
         d->Settings.default_clock = SP_CLOCK_PAL;
         d->Settings.force_clock = 1;
      }
      else if (!Stricmp((STRPTR)buf, (STRPTR)"NTSC"))
      {
         d->Settings.default_clock = SP_CLOCK_NTSC;
         d->Settings.force_clock = 1;
      }
   }

   /* PlayAllSongs: "1", "Yes" or "On" */

   d->PlayAll = FALSE;

   if (get_env(ENV_PLAYALLSONGS, buf, sizeof(buf)))
   {
      d->PlayAll = (buf[0] == '1') || ((buf[0] | 0x20) == 'y') ||
                   (((buf[0] | 0x20) == 'o') && ((buf[1] | 0x20) == 'n'));
   }

   if (get_env(ENV_VOLUME, buf, sizeof(buf)))      /* percent, "%" allowed after */
   {
      ULONG vol = 0, i;

      for (i = 0; (buf[i] >= '0') && (buf[i] <= '9') && (i < 4); i++) vol = vol * 10 + (buf[i] - '0');
      if ((i > 0) && (!buf[i] || (buf[i] == '%') || (buf[i] == ' ') || (buf[i] == '\n')))
         d->Settings.volume = (vol > SP_MAX_VOLUME) ? SP_MAX_VOLUME : vol;
   }

   if (get_env(ENV_DEFAULTLENGTH, buf, sizeof(buf)))
   {
      const char *end;
      LONG ms = sp_songlen_parse(buf, &end);         /* m:ss */

      if (ms < 0)                                    /* or seconds */
      {
         LONG secs = 0, i;

         for (i = 0; (buf[i] >= '0') && (buf[i] <= '9') && (i < 7); i++) secs = secs * 10 + (buf[i] - '0');
         if (i > 0) ms = secs * 1000;
      }
      if (ms >= 0) length = ms;
   }

   return length;
}
/*=*/

/*=----------------------------- read_db() -----------------------------------*
 * sp_read_func for Songlengths.md5.                                          *
 *----------------------------------------------------------------------------*/
static long read_db(void *handle, char *buf, long len)
{
   return Read((BPTR)handle, buf, len);
}
/*=*/

/*=----------------------------- lookup_lengths() ----------------------------*
 * Looks the tune up in the Songlengths.md5 that ENV:sidplay.demuxer/          *
 * Songlengths names. Fills in 'ms' (song 1 first) and returns the number of  *
 * lengths found, 0 if none.                                                  *
 *----------------------------------------------------------------------------*/
static LONG lookup_lengths(const char *md5, ULONG *ms, LONG max)
{
   char path[256];
   struct Process *me;
   APTR window;
   BPTR fh;
   char *work;
   LONG found = 0;

   if (!get_env(ENV_SONGLENGTHS, path, sizeof(path))) return 0;

   /* no "please insert volume" requesters from a demuxer */

   me = (struct Process*)FindTask(NULL);
   window = me->pr_WindowPtr;
   me->pr_WindowPtr = (APTR)-1;

   if ((fh = Open(path, MODE_OLDFILE)))
   {
      if ((work = AllocVec(SP_DB_WORKSIZE, MEMF_ANY)))
      {
         found = sp_songlen_lookup(read_db, (void*)fh, md5, (unsigned long*)ms, max, work, SP_DB_WORKSIZE);
         FreeVec(work);
      }
      Close(fh);
   }
   else MLOGV(LOG_ERRORS, "can't open song length database \"%s\"", (IPTR)path);

   me->pr_WindowPtr = window;
   return found;
}
/*=*/

/*=----------------------------- format_name() -------------------------------*
 * The short name of a format, inside the parentheses of libsidplayfp's one:  *
 * "PlaySID one-file format (PSID)" is PSID.                                  *
 *----------------------------------------------------------------------------*/
static void format_name(const char *format, char *dest, LONG size)
{
   const char *open = format, *close;
   LONG n = 0;

   while (*open && (*open != '(')) open++;
   for (close = open; *close && (*close != ')'); close++);

   if (*open && *close && (close > open + 1)) format = open + 1;
   else close = format + StrLen((STRPTR)format);

   while ((format < close) && (n < size - 1)) dest[n++] = *format++;
   dest[n] = 0;
}
/*=*/

/*=----------------------------- log_song() ----------------------------------*
 * sp_port_log_func: a song stopped early or couldn't be opened.              *
 *----------------------------------------------------------------------------*/
static void log_song(void *ctx, unsigned int song, const char *msg)
{
   (void)ctx;
   MLOGV(LOG_INFO, "song %ld: %s", song, (IPTR)msg);
}
/*=*/

/*=----------------------------- add_meta() ----------------------------------*
 * Adds text from the tune (ISO-8859-1) as metadata of the object.            *
 *----------------------------------------------------------------------------*/
static void add_meta(Object *obj, ULONG port, ULONG id, const char *text)
{
   struct mmopAddMetaItem msg;

   if (!text[0]) return;

   msg.MethodID = MMM_AddMetaItem;
   msg.Port = port;
   msg.MetaID = id;
   msg.Importance = MIMP_MAIN;
   msg.Data = (APTR)text;
   msg.Encoding = MIBENUM_ISO_8859_1;
   DoMethodA(obj, (Msg)&msg);
}
/*=*/

/*=----------------------------- add_meta_int() ------------------------------*
 * Adds an integer item (MTYPE_INTEGER) to a port. 'value' must stay valid as *
 * long as the object: Data points to it.                                     *
 *----------------------------------------------------------------------------*/
static void add_meta_int(Object *obj, ULONG port, ULONG id, LONG *value)
{
   struct mmopAddMetaItem msg;

   msg.MethodID = MMM_AddMetaItem;
   msg.Port = port;
   msg.MetaID = id;
   msg.Importance = MIMP_MAIN;
   msg.Data = (APTR)value;
   msg.Encoding = 0;
   DoMethodA(obj, (Msg)&msg);
}
/*=*/

/*=----------------------------- add_port_meta() -----------------------------*
 * Song number of a port, as MMETA_TrackNum and in a title: "Title (2/5)",    *
 * "Title (all 5 songs)" for port 1 with PlayAllSongs.                        *
 *----------------------------------------------------------------------------*/
static void add_port_meta(Object *obj, struct ObjData *d, ULONG port)
{
   struct PortData *pdat = &d->Outputs[port - 1];
   const char *title = d->Info->title[0] ? d->Info->title : "Song";

   if (d->Info->songs < 2) return;

   if (pdat->Port.chain > 1)
   {
      FmtPut((STRPTR)pdat->Title, (STRPTR)"%s (all %ld songs)", (IPTR)title, d->Info->songs);
   }
   else
   {
      pdat->TrackNum = pdat->Port.song;
      FmtPut((STRPTR)pdat->Title, (STRPTR)"%s (%ld/%ld)", (IPTR)title, pdat->Port.song, d->Info->songs);
      add_meta_int(obj, port, MMETA_TrackNum, &pdat->TrackNum);
   }
   add_meta(obj, port, MMETA_Title, pdat->Title);
}
/*=*/

/*=----------------------------- load_tune() ---------------------------------*
 * Loads the whole tune from the input port and finds out what's in it and    *
 * how long its songs are.                                                    *
 *----------------------------------------------------------------------------*/
static LONG load_tune(Object *obj, struct ObjData *d)
{
   ULONG db_ms[SP_MAX_SONGS], default_ms;
   LONG err, db_songs = 0;
   char msg[128];
   ULONG song;

   if ((err = read_tune(obj, &d->TuneData, &d->TuneSize))) return err;

   if (!(d->Info = AllocVec(sizeof(sp_tune_info), MEMF_ANY | MEMF_CLEAR))) err = MMERR_OUT_OF_MEMORY;
   else if ((err = sp_tune_inspect(d->TuneData, d->TuneSize, d->Info, msg, sizeof(msg))))
   {
      MLOGV(LOG_ERRORS, "%s", (IPTR)msg);
      err = (err == SP_ERR_MEMORY) ? MMERR_OUT_OF_MEMORY : MMERR_WRONG_DATA;
   }

   if (err)
   {
      if (d->Info) FreeVec(d->Info);
      FreeVec(d->TuneData);
      d->Info = NULL;
      d->TuneData = NULL;
      d->TuneSize = 0;
      return err;
   }

   default_ms = read_settings(d);

   /* song lengths: a PSID v5 file's own, else HVSC's, else the default */

   for (song = 0; song < d->Info->songs; song++)
   {
      if (!d->Info->length_ms[song]) break;
   }

   if (song < d->Info->songs) db_songs = lookup_lengths(d->Info->md5, db_ms, SP_MAX_SONGS);

   for (song = 0; song < d->Info->songs; song++)
   {
      if (d->Info->length_ms[song]) continue;
      if ((LONG)song < db_songs) d->Info->length_ms[song] = db_ms[song];
      if (!d->Info->length_ms[song]) d->Info->length_ms[song] = default_ms;
   }

   MLOGV(LOG_INFO, "%s, %ld songs, %ld bytes, %ld lengths from Songlengths.md5", (IPTR)d->Info->format,
      d->Info->songs, d->TuneSize, db_songs);
   return 0;
}
/*=*/

/* Methods... */


/*=----------------------------- New() ---------------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
IPTR New(Class *cl, Object *obj, struct opSet *msg)
{
   LONG newobj = 0;

   if ((obj = (Object*)DoSuperMethodA(cl, obj, (Msg)msg)))
   {
      GET_DATA;

      DoMethod(obj, MMM_LockObject);

      DoMethod(obj, MMM_AddPort, 0);
      DoMethod(obj, MMM_SetPort, 0, MMA_Port_Type, MDP_TYPE_INPUT);
      DoMethod(obj, MMM_SetPort, 0, MMA_Port_FormatsTable, (ULONG)InputFormats);
      DoMethod(obj, MMM_SetPort, 0, MMA_Port_Format, MMF_STREAM);

      d->Outputs = NULL;
      d->SampleRate = 44100;

      DoMethod(obj, MMM_UnlockObject);
      newobj = (IPTR)obj;
   }

   if (!newobj) CoerceMethod(cl, obj, OM_DISPOSE);

   return newobj;
}
/*=*/

/*=----------------------------- Dispose() -----------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
IPTR Cleanup(Class *cl, Object *obj, struct mmopCleanup *msg);

IPTR Dispose(Class *cl, Object *obj, Msg msg)
{
   struct mmopCleanup cmsg = { MMM_Cleanup, 0 };

   Cleanup(cl, obj, &cmsg);    /* frees what an omitted MMM_Cleanup left behind */
   return DoSuperMethodA(cl, obj, msg);
}
/*=*/

/*=----------------------------- Get() ---------------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
IPTR Get(Class *cl, Object *obj, struct opGet *msg)
{
   GET_DATA;

   switch (msg->opg_AttrID)
   {
      case MMA_Sound_Channels:
         *msg->opg_Storage = 2;
      return TRUE;

      case MMA_Sound_BitsPerSample:
         *msg->opg_Storage = 16;
      return TRUE;

      case MMA_MediaType:
         *msg->opg_Storage = MMT_SOUND;
      return TRUE;

      case MMA_Sound_SampleRate:
         *msg->opg_Storage = d->SampleRate;
      return TRUE;

      case MMA_DataFormat:
         *(char**)msg->opg_Storage = d->DataFormat;
      return TRUE;

      default: return DoSuperMethodA(cl, obj, (Msg)msg);
   }
}
/*=*/

/****** sidplay.demuxer/MMA_Sound_FrameCount *********************************
*
* NAME
*   MMA_Sound_FrameCount (V51) [..G.Q], QUAD*
*
* FUNCTION
*   Frames the song of an output port plays: its length from the tune file
*   (PSID v5), from HVSC's Songlengths.md5, or the default length. Not
*   known for a port whose songs play without end (DefaultLength 0). For
*   port 1 with PlayAllSongs, the total of all songs; if a song crashes,
*   it is skipped and the total shortened.
*
*****************************************************************************
*
*/

/*=----------------------------- GetPort() -----------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
IPTR GetPort(Class *cl, Object *obj, struct mmopGetPort *msg)
{
   GET_DATA;
   struct PortData *pd = NULL;

   if (d->Outputs && (msg->Port >= 1) && (msg->Port <= d->Songs)) pd = &d->Outputs[msg->Port - 1];

   switch (msg->Attribute)
   {
      case MMA_Sound_Channels:
      case MMA_Sound_SampleRate:
      case MMA_Sound_BitsPerSample:
      case MMA_DataFormat:
      case MMA_MediaType:
      return DoMethod(obj, OM_GET, msg->Attribute, (ULONG)msg->Storage);

      case MMA_Sound_FrameCount:
         if (!pd || !pd->Port.frame_length) break;
         *(QUAD*)msg->Storage = pd->Port.frame_length;
      return TRUE;

      case MMA_Sound_Volume:
         *msg->Storage = 65536;
      return TRUE;

      case MMA_StreamPosFrames:
         if (!pd) break;
         *(QUAD*)msg->Storage = pd->Port.frame_counter;
      return TRUE;

      case MMA_StreamPosTime:
         if (!pd) break;
         *(QUAD*)msg->Storage = MediaAudioFrameToTime(pd->Port.frame_counter, d->SampleRate);
      return TRUE;
   }
   return (DoSuperMethodA(cl, obj, (Msg)msg));
}
/*=*/

/****** sidplay.demuxer/MMM_Pull *********************************************
*
* NAME
*   MMM_Pull (V51)
*
* SYNOPSIS
*   bytes = DoMethod(obj, MMM_Pull, ULONG port, APTR buffer, ULONG length);
*
* FUNCTION
*   Fetches block of emulated SID audio stream. Block length in bytes must
*   be evenly divisible by 4 (size of one stereo 16-bit audio frame). The
*   stream ends after the length of the song (see MMA_Sound_FrameCount),
*   or if the emulated C64 crashes.
*
* INPUTS
*   - obj, object to perform the method on.
*   - port, number of port, must be one of outputs.
*   - buffer, a memory buffer for pulled data, must be aligned to 16-byte
*     boundary (preferrably allocated with MediaAllocMem()).
*   - length, amount of pulled data in bytes.
*
* RESULT
*   - bytes, number of bytes pulled actually. Zero means end of data or
*     error, error code is available via MMA_ErrorCode attribute.
*
*****************************************************************************
*
*/

IPTR Pull(Class *cl, Object *obj, struct mmopPull *msg)
{
   GET_DATA;
   LONG bytes;

   bytes = DoMethod(obj, MMM_PrePull, msg->Port, (LONG)msg->Buffer, msg->Length);

   if (bytes == MMM_PREPULL_NOT_DONE)
   {
      struct PortData *pdat;
      LONG want, got;

      bytes = 0;

      if (!d->Outputs || (msg->Port < 1) || (msg->Port > d->Songs) || !d->Outputs[msg->Port - 1].Port.player)
      {
         SETERR(MMERR_WRONG_ARGUMENTS);
         return DoMethod(obj, MMM_PostPull, msg->Port, (LONG)msg->Buffer, 0);
      }

      pdat = &d->Outputs[msg->Port - 1];

      /* only whole audio frames, 4 bytes each; sp_port_render() stops at */
      /* the end of the song, or of the last song with PlayAllSongs       */

      want = msg->Length >> 2;
      got = (want > 0) ? sp_port_render(&pdat->Port, msg->Buffer, want) : 0;
      bytes = got << 2;

      if (got < want) SETERR(MMERR_END_OF_DATA);
   }

   return DoMethod(obj, MMM_PostPull, msg->Port, (LONG)msg->Buffer, bytes);
}
/*=*/

//==============================================================================================
// Setup()
//==============================================================================================

IPTR Setup(Class *cl, Object *obj, struct mmopSetup *msg)
{
   GET_DATA;
   IPTR result = FALSE;

   if (msg->Port == 0)
   {
      LONG err;
      char format[32];

      if ((err = load_tune(obj, d)))
      {
         SETERR(err);
         return FALSE;
      }

      add_meta(obj, 0, MMETA_Title, d->Info->title);
      add_meta(obj, 0, MMETA_Author, d->Info->author);
      add_meta(obj, 0, MMETA_Copyright, d->Info->released);

      format_name(d->Info->format, format, sizeof(format));

      if ((d->DataFormat = FmtNew("%s (%ld song%s)", (IPTR)format, d->Info->songs, (IPTR)((d->Info->songs == 1) ? "" : "s"))))
      {
         d->Songs = d->Info->songs;

         if ((d->Outputs = AllocVec(d->Songs * sizeof(struct PortData), MEMF_ANY | MEMF_CLEAR)))
         {
            ULONG port;

            for (port = 1; port <= d->Songs; port++)
            {
               struct PortData *pdat = &d->Outputs[port - 1];

               if (sp_port_init(&pdat->Port, port, d->PlayAll, d->TuneData, d->TuneSize, d->Info, &d->Settings, log_song, NULL))
                  MLOGV(LOG_INFO, "port 1 plays all %ld songs", d->Info->songs);
               else if ((port == 1) && d->PlayAll && (d->Info->songs > 1))
                  MLOGV(LOG_INFO, "PlayAllSongs: a song has no end (DefaultLength 0)", 0);

               if (!DoMethod(obj, MMM_AddPort, port)) break;
               DoMethod(obj, MMM_SetPort, port, MMA_Port_Type, MDP_TYPE_OUTPUT);
               DoMethod(obj, MMM_SetPort, port, MMA_Port_FormatsTable, (ULONG)OutputFormats);
               DoMethod(obj, MMM_SetPort, port, MMA_Port_Format, MMFC_AUDIO_INT16);
               add_port_meta(obj, d, port);
            }

            /* if not all ports could be added, play the songs that could */

            if (port > 1)
            {
               d->Songs = port - 1;
               result = TRUE;
            }
            else
            {
               FreeVec(d->Outputs);
               d->Outputs = NULL;
            }
         }

         if (!result)
         {
            d->Songs = 0;
            FmtFree(d->DataFormat);
            d->DataFormat = NULL;
         }
      }

      if (!result)
      {
         SETERR(MMERR_OUT_OF_MEMORY);
         FreeVec(d->Info);
         FreeVec(d->TuneData);
         d->Info = NULL;
         d->TuneData = NULL;
         d->TuneSize = 0;
      }
   }
   else if (d->Outputs && (msg->Port <= d->Songs))
   {
      struct PortData *pdat = &d->Outputs[msg->Port - 1];
      int err;

      /* (re)starts at the beginning, also if set up again; a failure is logged */

      if (!(err = sp_port_start(&pdat->Port, NULL, 0))) result = TRUE;
      else SETERR((err == SP_ERR_MEMORY) ? MMERR_OUT_OF_MEMORY : MMERR_WRONG_DATA);
   }

   return result;
}


//==============================================================================================
// Cleanup()
//==============================================================================================

IPTR Cleanup(Class *cl, Object *obj, struct mmopCleanup *msg)
{
   GET_DATA;

   if (msg->Port == 0)
   {
      ULONG song;

      if (d->Outputs)
      {
         for (song = 0; song < d->Songs; song++)
         {
            sp_port_stop(&d->Outputs[song].Port);
         }
         FreeVec(d->Outputs);
         d->Outputs = NULL;
      }

      d->Songs = 0;

      if (d->DataFormat)
      {
         FmtFree(d->DataFormat);
         d->DataFormat = NULL;
      }

      if (d->Info)
      {
         FreeVec(d->Info);
         d->Info = NULL;
      }

      if (d->TuneData)
      {
         FreeVec(d->TuneData);
         d->TuneData = NULL;
         d->TuneSize = 0;
      }

      return TRUE;
   }
   else if (d->Outputs && (msg->Port <= d->Songs))
   {
      sp_port_stop(&d->Outputs[msg->Port - 1].Port);
      return TRUE;
   }

   return FALSE;
}


/****** sidplay.demuxer/MMM_Seek *********************************************
*
* NAME
*   MMM_Seek -- seeks in audio stream.(V51)
*
* SYNOPSIS
*   success = DoMethod(obj, MMM_Seek, ULONG port, ULONG type, QUAD* pos);
*
* FUNCTION
*   The class does not support seeking.
*
* INPUTS
*   - obj, object to perform the method on.
*   - port.
*   - type, seek type.
*   - position, new, absolute byte position in the stream.
*
* RESULT
*   FALSE.
*
*****************************************************************************
*
*/

IPTR SeekStream(UNUSED Class *cl, Object *obj, struct mmopSeek *msg)
{
   LONG preseek = DoMethod(obj, MMM_PreSeek, msg->Port, msg->Type, (LONG)msg->Position, MMM_SEEKMASK_BYTES);

   if (preseek == MMM_PRESEEK_NOT_DONE)
   {
      preseek = MMM_PRESEEK_FAILED;
   }

   return DoMethod(obj, MMM_PostSeek, msg->Port, msg->Type, (LONG)msg->Position, preseek);
}


//==============================================================================================
// dispatcher
//==============================================================================================

IPTR ClassDispatcher(void)
{
   Class *cl = (Class*)REG_A0;
   Object *obj = (Object*)REG_A2;
   Msg msg = (Msg)REG_A1;

   switch(msg->MethodID)
   {
      case OM_NEW:                return New(cl, obj, (struct opSet*)msg);
      case OM_DISPOSE:            return Dispose(cl, obj, msg);
      case OM_GET:                return Get(cl, obj, (struct opGet*)msg);
      case MMM_Pull:              return Pull(cl, obj, (struct mmopPull*)msg);
      case MMM_Setup:             return Setup(cl, obj, (struct mmopSetup*)msg);
      case MMM_Cleanup:           return Cleanup(cl, obj, (struct mmopCleanup*)msg);
      case MMM_GetPort:           return GetPort(cl, obj, (struct mmopGetPort*)msg);
      case MMM_Seek:              return SeekStream(cl, obj, (struct mmopSeek*)msg);
      default:                    return DoSuperMethodA(cl, obj, msg);
   }
}
