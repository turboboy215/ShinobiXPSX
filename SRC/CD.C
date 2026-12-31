/* CD.C - reading files, and playing the tracks with music. */
#include "GAME.H"

void CdStart(void)
{
	while (!CdInit()) ;
	CdSetDebug(0);
}

/* Every stage has its own folder on the disc, because CdSearchFile only finds the first
   40 or so files of a folder. name "ST71", ending ".VH;1" -> "\ST71\ST71.VH;1" */
char *DiscName(char *name, char *ending)
{
	static char s[40];

	sprintf(s, "\\%s\\%s%s", name, name, ending);
	return s;
}

int CdFind(char *name, int *size)
{
	CdlFILE	f;
	int		i;

	for (i = 1; !CdSearchFile(&f, name); i++)
	{
		if (i % 20 == 0) printf("File not found: %s\n", name);
		VSync(3);
	}
	if (size) *size = f.size;
	return CdPosToInt(&f.pos);
}

void CdReadSectors(int sector, int count, void *dest)
{
	CdlLOC	loc;
	int		r;

	do
	{
		CdIntToPos(sector, &loc);
		CdControl(CdlSetloc, (u_char *)&loc, 0);
		CdRead(count, (u_long *)dest, CdlModeSpeed);
		while ((r = CdReadSync(1, 0)) > 0) ;
	} while (r < 0);						/* try again after a read error */
}

int CdLoad(char *name, void *dest, int max)
{
	int size, sector = CdFind(name, &size);

	if ((size + 2047) / 2048 * 2048 > max)
	{
		printf("%s is too big: %d, room for %d\n", name, size, max);
		size = max / 2048 * 2048;
	}
	CdReadSectors(sector, (size + 2047) / 2048, dest);
	return size;
}

/* ---- tracks of music -------------------------------------------------- */
static int track, wait, once;

void DiscMusicStart(int n)
{
	CdlLOC	loc[100];
	u_char	mode = CdlModeDA;

	DiscMusicStop();
	if (CdGetToc(loc) < n) return;
	CdControlB(CdlSetmode, &mode, 0);
	VSync(3);
	SoundFromDisc(1);
	CdControlB(CdlPlay, (u_char *)&loc[n], 0);
	track = n;
	wait = once = 0;
}

void DiscMusicOnce(int n)
{
	DiscMusicStart(n);
	once = 1;
}

/* is it over, or is the next track playing already? Then once more. The disc's answer
   to CdlGetlocP begins with the track, and it has two digits in one byte */
void DiscMusicTick(void)
{
	u_char r[8];

	if (!track || once || ++wait < 50) return;
	wait = 0;
	if (!CdControlB(CdlGetlocP, 0, r)) return;
	if (r[0] != (track / 10 << 4 | track % 10)) DiscMusicStart(track);
}

void DiscMusicStop(void)
{
	if (!track) return;
	track = 0;
	SoundFromDisc(0);
	CdControlB(CdlPause, 0, 0);
}
