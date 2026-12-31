/*
	SOUND.C - music and sound effects, with LibSnd.

	A stage has one VAB with all instruments (.VH and .VB), its music (.SEQ), and
	a file with the effects (.SFX). In the original every effect is a tiny piece
	of music, and here each one is still a small SEQ.
*/
#include "GAME.H"
#include <libsnd.h>
#include <libspu.h>

#define NUM_PLAYERS	8				/* effects at the same time */
#define NUM_SEQS	(NUM_PLAYERS + 1)
#define SEQ_BYTES	(54*1024)		/* stage 2-1 has two tunes, 28 and 26 KB */
#define SFX_BYTES	(16*1024)
#define VH_BYTES	(26*1024)
#define PART_BYTES	(64*1024)		/* the samples go to the sound memory in parts */

static char		table[SS_SEQ_TABSIZ * NUM_SEQS];
static u_long	vh[VH_BYTES/4], seq[SEQ_BYTES/4], sfx[SFX_BYTES/4];
static u_long	*second;					/* the music for the end of the stage, in seq too */
static short	vab = -1, music = -1;
static struct { short seq; short id; int age; } player[NUM_PLAYERS];
static int		age;

void SoundStart(void)
{
	int i;

	SsInit();
	SsSetTableSize(table, NUM_SEQS, 1);
	SsSetTickMode(SS_TICKVSYNC);
	SsUtSetReverbType(SS_REV_TYPE_STUDIO_B);
	SsUtReverbOn();
	SsSetMVol(127, 127);
	for (i = 0; i < NUM_PLAYERS; i++) player[i].seq = -1;
	SsStart();
}

/* The echo is the original's: the left side comes back after 180 ms and the right side after
   255 ms, and a part of both goes around again. LibSnd has nothing like it, so this sets the
   registers of the reverb unit. It has two delay lines here, one with the sound of the left
   side and one with the right, and each side hears both of them.
   The numbers are at the end of the list in the stage's .SFX file. Places are in units of
   8 bytes, which is 4 samples at 22050 Hz */
#define SPU			((volatile u_short *)0x1f801c00)
#define LINE		1408				/* a line is 255 ms long */
#define ECHO_UNITS	(2 * LINE + 18)
#define ECHO_BASE	(0x10000 - ECHO_UNITS)
#define ECHO_L		(14 + LINE)			/* here something new goes into the lines */
#define ECHO_R		(16 + 2 * LINE)

static void EchoSet(u_long *work)
{
	static u_short	places[32];
	volatile u_short *to = SPU + 0x1c0/2;
	u_long			*n = sfx + 120;
	int				i, first = n[1] & 0xffff, second = n[1] >> 16;

	bzero((u_char *)work, ECHO_UNITS * 8);			/* nothing old may be heard */
	SpuSetTransferMode(SPU_TRANSFER_BY_DMA);
	SpuSetTransferStartAddr(ECHO_BASE * 8);
	SpuWrite((u_char *)work, ECHO_UNITS * 8);
	SpuIsTransferCompleted(SPU_TRANSFER_WAIT);

	if (second > LINE) second = LINE;
	places[0] = places[1] = 1;						/* the two all-pass filters only pass it on */
	places[2] = n[4];								/* the echoes get duller */
	places[3] = places[4] = 0x4000;					/* half of each line */
	places[5] = places[6] = 0;
	places[7] = n[3];								/* what goes around again */
	places[8] = places[9] = 0;
	places[10] = ECHO_L;
	places[11] = ECHO_R;
	places[12] = ECHO_L - first;					/* the left side hears both lines here */
	places[13] = ECHO_L - second;					/* and the right side here */
	places[14] = ECHO_R - first;
	places[15] = ECHO_R - second;
	places[16] = ECHO_R - second;					/* each line gets some of the other one */
	places[17] = ECHO_L - first;
	places[18] = 10;								/* not used, but it writes there */
	places[19] = 12;
	for (i = 20; i < 24; i++) places[i] = 10;
	places[24] = 10;
	places[25] = 12;
	for (i = 0; i < 4; i++) places[26 + i] = 2 + i * 2;
	places[30] = places[31] = n[2];					/* how much goes in */

	for (i = 0; i < 32; i++) to[i] = places[i];
	SPU[0x1a2/2] = ECHO_BASE;
	SPU[0x184/2] = n[0] & 0xffff;					/* how loud it is, left and right */
	SPU[0x186/2] = n[0] >> 16;
}

void SoundsStop(void)
{
	int i;

	MusicStop();
	for (i = 0; i < NUM_PLAYERS; i++)
		if (player[i].seq >= 0)
		{
			SsSeqStop(player[i].seq);
			SsSeqClose(player[i].seq);
			player[i].seq = -1;
		}
}

void SoundMono(int on)
{
	if (on) SsSetMono(); else SsSetStereo();
}

void SoundFromDisc(int on)
{
	SsSetSerialAttr(SS_SERIAL_A, SS_MIX, on ? SS_SON : SS_SOFF);
	SsSetSerialVol(SS_SERIAL_A, on ? 127 : 0, on ? 127 : 0);
}

/* name: the stage's files without the ending, like "ST71". work: PART_BYTES of memory */
void SoundLoad(char *name, u_long *work)
{
	int		sector, size, n;

	if (vab >= 0)									/* the last stage's sounds have to go first */
	{
		SoundsStop();
		SsVabClose(vab);
		vab = -1;
	}

	CdLoad(DiscName(name, ".VH;1"), vh, VH_BYTES);
	if (name[0] == 'S')								/* the menu has no music of its own */
	{
		n = CdLoad(DiscName(name, ".SEQ;1"), seq, SEQ_BYTES);
		second = seq + (n + 2047) / 2048 * 512;
		if (!strcmp(name, "ST21")) CdLoad(DiscName(name, "B.SEQ;1"), second, SEQ_BYTES - ((char *)second - (char *)seq));
	}
	CdLoad(DiscName(name, ".SFX;1"), sfx, SFX_BYTES);
	vab = SsVabOpenHead((u_char *)vh, -1);
	if (vab < 0) { printf("The instruments were not accepted\n"); return; }

	for (sector = CdFind(DiscName(name, ".VB;1"), &size); size > 0; size -= n, sector += n / 2048)
	{
		n = size > PART_BYTES ? PART_BYTES : size;
		CdReadSectors(sector, (n + 2047) / 2048, work);
		SsVabTransBodyPartly((u_char *)work, n, vab);
		SsVabTransCompleted(SS_WAIT_COMPLETED);
	}
	EchoSet(work);
}

void MusicStop(void)
{
	if (music < 0) return;
	SsSeqStop(music);
	SsSeqClose(music);
	music = -1;
}

static void Play(u_long *tune)
{
	MusicStop();
	if (vab < 0) return;
	music = SsSeqOpen(tune, vab);
	if (music < 0) return;
	SsSeqSetVol(music, 111, 111);
	SsSeqPlay(music, SSPLAY_PLAY, 1);				/* the loop is inside the music */
}

void MusicStart(void) { Play(seq); }
void MusicSecond(void) { Play(second); }

void MusicPause(int on)
{
	if (music < 0) return;
	if (on) SsSeqPause(music); else SsSeqReplay(music);
}

/* id: the original's number */
int SoundPlays(int id)
{
	int i;

	for (i = 0; i < NUM_PLAYERS; i++) if (player[i].seq >= 0 && player[i].id == id && SsIsEos(player[i].seq, 0)) return 1;
	return 0;
}

void Sound(int id)
{
	int		i, best = 0, n = (id & 0x3f) + (id & 0x200 ? 64 : 0);
	short	s;

	if (vab < 0 || !sfx[n]) return;
	for (i = 0; i < NUM_PLAYERS; i++)
	{
		s = player[i].seq;
		if (s >= 0 && !SsIsEos(s, 0))				/* this one is done */
		{
			SsSeqClose(s);
			s = player[i].seq = -1;
		}
		if (s < 0) { best = i; break; }
		if (player[i].age < player[best].age) best = i;
	}
	if (player[best].seq >= 0)						/* all are busy: the oldest one stops */
	{
		SsSeqStop(player[best].seq);
		SsSeqClose(player[best].seq);
	}
	s = player[best].seq = SsSeqOpen((u_long *)((char *)sfx + sfx[n]), vab);
	if (s < 0) return;
	player[best].id = id;
	player[best].age = age++;
	SsSeqSetVol(s, 127, 127);
	SsSeqPlay(s, SSPLAY_PLAY, 1);
}

/* the sounds inside the animations: number + how many of it at the same time * 0x1000 */
void AnimSound(int value)
{
	int i, id = value & 0xfff, n = value >> 12 & 15;

	if (n)
	{
		for (i = 0; i < NUM_PLAYERS; i++)
			if (player[i].seq >= 0 && player[i].id == id && SsIsEos(player[i].seq, 0)) n--;
		if (n <= 0) return;
	}
	Sound(id);
}
