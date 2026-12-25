/* recognition code for SID tunes played by sidplay.demuxer:                  */
/*   - PSID: "PSID" + version 1-5 (big endian word) at offset 0               */
/*   - RSID: "RSID" + version 2-5 at offset 0                                 */
/*   - Compute!'s Sidplayer MUS: no signature; the three voices' lengths in   */
/*     the header must each point at a halt command (see mus_detect.h).      */
/*     That needs up to 54 KB of the file, so it is peeked only when the     */
/*     header's lengths fit, and only if the file isn't a PSID/RSID.          */

#define SYSTEM_PRIVATE

#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/multimedia.h>
#include <clib/alib_protos.h>
#include <classes/multimedia/multimedia.h>
#include "class_version.h"

#include "debug.h"
#include "mus_detect.h"

#define PROB_SID         9000
#define PROB_MUS         7000      /* a check, not a signature */

#define SID_HEADER_V1    0x76      /* the smallest PSID header */

ULONG Recognize(struct DtCodeContext *dcc, ULONG recog_type);

const struct TagItem ClassTags[] = {
	{ MMA_RecognizeCode, (IPTR)Recognize },
	{ MMA_MediaType,     MMT_SOUND },
	{ MMA_ClassType,     MMCLASS_DEMUXER },
	{ MMA_DataFormat,    (IPTR)"SID Tune" },
	{ MMA_MimeType,      (IPTR)"audio/prs.sid" },
	{ TAG_END,           0 }
};


const struct TagItem* ClassAttributes(void)
{
	return ClassTags;
}


/*
AMTD
1
Name SID Tune
Type audio/prs.sid
Match
	PatternHint (#?.(sid|psid|rsid)|(psid|rsid).#?)
	Match sPSID
	OR
	Match sRSID
	End
End

(MUS files, #?.mus, can't be described by a Match: see is_mus() below.)
*/


/* Peeks the voice data of a MUS file, as far as the end of voice 3. */

static ULONG is_mus(struct DtCodeContext *dcc, const UBYTE *h, LONG got)
{
	struct ExecBase *SysBase = (struct ExecBase*)dcc->dcc_SysBase;
	struct Library *MultimediaBase = dcc->dcc_MultimediaBase;
	ULONG need, found = FALSE;
	UBYTE *buf;

	if ((got < MUS_HEADER_SIZE) || !(need = mus_needed(h))) return FALSE;
	if ((LONG)need <= got) return mus_check(h, got);

	if ((buf = AllocVec(need, MEMF_ANY)))
	{
		got = DoMethod(dcc->dcc_Source, MMM_Peek, dcc->dcc_Port, (ULONG)buf, need);
		if (got > 0) found = mus_check(buf, got);
		DoMethod(dcc->dcc_Source, MMM_Restore, dcc->dcc_Port);
		FreeVec(buf);
	}

	MLOGV(LOG_INFO, "MUS check over %ld bytes: %ld - %s (%d)", need, found, __func__, __LINE__);
	return found;
}


ULONG Recognize(struct DtCodeContext *dcc, ULONG recog_type)
{
	ULONG header[SID_HEADER_V1 / 4 + 1], probability = 0;
	UBYTE *h = (UBYTE*)header;
	LONG got;
	ULONG version;
	struct Library *IntuitionBase = dcc->dcc_IntuitionBase;
	struct Library *MultimediaBase = dcc->dcc_MultimediaBase;

	MLOGV(LOG_INFO, "%s (%d)", __func__, __LINE__);

	header[0] = 0;
	got = DoMethod(dcc->dcc_Source, MMM_Peek, dcc->dcc_Port, (ULONG)header, SID_HEADER_V1);

	if (got >= 8)
	{
		version = (h[4] << 8) | h[5];

		if ((header[0] == MAKE_ID('P','S','I','D')) && (version >= 1) && (version <= 5)) probability = PROB_SID;
		else if ((header[0] == MAKE_ID('R','S','I','D')) && (version >= 2) && (version <= 5)) probability = PROB_SID;
	}

	/* every MMM_Peek is followed by an MMM_Restore, before the next one */

	DoMethod(dcc->dcc_Source, MMM_Restore, dcc->dcc_Port);

	if ((probability == 0) && is_mus(dcc, h, got)) probability = PROB_MUS;

	if (probability == 0) MLOGV(LOG_INFO, "not recognized - %s (%d)", __func__, __LINE__);

	return probability;
}
