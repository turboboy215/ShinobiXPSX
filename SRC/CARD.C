/*
	CARD.C - saving on a memory card in slot 1. The original game can not save.

	All of this is only in the program if BUILD_PAL.BAT has SAVE=1 (-DMEMORY_CARD=1).
	After "stage clear" the player is asked if he wants to save, and the title has
	LOAD GAME, which begins at the next stage with everything he had.

	The controllers and the card use the same wires. If both libraries run, the card may
	not answer (in Beetle PSX it never did). So the card library only runs for the short
	time that something is read or written, and the controllers are off then.

	The save takes one block: the title and the icon that the PlayStation's own memory
	card screen shows, and then a SAVE (GAME.H).
*/
#include "GAME.H"
#if MEMORY_CARD
#include <libmcrd.h>
#include "ICON.H"

/* "BE" = Europe, ten characters for the product, and up to eight of our own */
#define SAVE_NAME	"BESXPT-00001SHINOBIX"
#define PORT		0				/* slot 1 */

typedef struct						/* parts of 128 bytes, because the card is written in those */
{
	char	magic[2];				/* "SC" */
	u_char	icons, blocks;
	u_char	title[64];				/* Shift-JIS */
	u_char	spare[28];
	u_short	colours[16];
	u_char	icon[ICON_PICTURES][128];
	SAVE	save;
	char	rest[128 - sizeof(SAVE)];
} CARDFILE;

static CARDFILE	file;

static void CardOn(void)
{
	PadsOff();
	MemCardInit(1);
	MemCardStart();
}

static void CardOff(void)
{
	MemCardStop();
	MemCardEnd();
	PadStart();
	PadWait();
}

/* waits until the card has done what it was told to. Returns a McErr number */
static int Wait(void)
{
	long cmd, result = McErrNone;

	MemCardSync(0, &cmd, &result);
	return result;
}

/* is there a card? */
static int Look(void)
{
	int i, result = McErrCardNotExist;

	for (i = 0; i < 3; i++)						/* right after it was put in it may take a moment */
	{
		MemCardAccept(PORT);
		result = Wait();
		if (result == McErrNewCard) result = McErrNone;
		if (result == McErrNone || result == McErrNotFormat) break;
		VSync(10);
	}
	return result;
}

static int Sum(SAVE *s)
{
	u_char	*p = (u_char *)s;
	int		i, sum = 0;

	for (i = 0; i < sizeof(SAVE); i++) if (i < 4 || i >= 8) sum = sum * 5 + p[i];	/* all but the sum */
	return sum;
}

static int Read(void)
{
	MemCardReadFile(PORT, SAVE_NAME, (u_long *)&file, 0, sizeof(file));
	return Wait();
}

static int Good(SAVE *s)
{
	return !strncmp(s->magic, "SXP1", 4) && s->sum == Sum(s);
}

/* the wide letters of the memory card screen */
static void CardTitle(char *s)
{
	int i, c;

	for (i = 0; *s && i < 64; s++, i += 2)
	{
		c = *s == '-' ? 0x817c : *s >= '0' && *s <= '9' ? 0x824f + *s - '0' : *s >= 'A' && *s <= 'Z' ? 0x8260 + *s - 'A' : 0x8140;
		file.title[i] = c >> 8;
		file.title[i + 1] = c;
	}
}

static int Write(SAVE *s)
{
	static char	title[] = "SHINOBI-X  STAGE 0";
	int			result;

	bzero((u_char *)&file, sizeof(file));
	file.magic[0] = 'S';
	file.magic[1] = 'C';
	file.icons = 0x10 + ICON_PICTURES;
	file.blocks = 1;
	title[17] = '0' + s->number;
	CardTitle(title);
	memcpy(file.colours, icon_colours, sizeof(icon_colours));
	memcpy(file.icon, icon_pictures, sizeof(icon_pictures));
	memcpy(s->magic, "SXP1", 4);
	s->sum = Sum(s);
	file.save = *s;
	result = MemCardCreateFile(PORT, SAVE_NAME, 1);
	if (result != McErrNone && result != McErrAlreadyExist) return result;
	MemCardWriteFile(PORT, SAVE_NAME, (u_long *)&file, 0, sizeof(file));
	return Wait();
}

/* what went wrong. Returns 1 if the player wants to try it again */
static int Trouble(int result)
{
	switch (result)
	{
	case McErrCardNotExist:	return MenuAsk("NO MEMORY CARD IN SLOT 1", 0, "TRY AGAIN", 1);
	case McErrBlockFull:	return MenuAsk("THERE IS NO FREE BLOCK", "ON THE MEMORY CARD", "TRY AGAIN", 1);
	case McErrFileNotExist:	return MenuAsk("THERE IS NO SAVED GAME", "ON THE MEMORY CARD", "TRY AGAIN", 1);
	}
	return MenuAsk("THE MEMORY CARD CAN NOT BE USED", 0, "TRY AGAIN", 1);
}

void CardSave(SAVE *s)
{
	static char	old[] = "A GAME AT STAGE 0 IS SAVED THERE";
	int			result, there;

	if (!MenuAsk("SAVE YOUR PROGRESS", 0, 0, 1)) return;
	while (1)
	{
		MenuShow("CHECKING THE MEMORY CARD", 0);
		CardOn();
		result = Look();
		there = result == McErrNone && Read() == McErrNone && Good(&file.save);
		CardOff();
		if (result == McErrNotFormat)
		{
			if (!MenuAsk("THE MEMORY CARD IS NOT FORMATTED", "FORMATTING ERASES EVERYTHING ON IT", "FORMAT IT", 0)) return;
			MenuShow("FORMATTING - DO NOT REMOVE", "THE MEMORY CARD");
			CardOn();
			result = MemCardFormat(PORT);
			CardOff();
		}
		else if (result == McErrNone && there && file.save.number > s->number)
		{
			old[16] = '0' + file.save.number;		/* he was further already */
			if (!MenuAsk(old, 0, "REPLACE IT", 0)) return;
		}
		if (result == McErrNone)
		{
			MenuShow("SAVING - DO NOT REMOVE", "THE MEMORY CARD");
			CardOn();
			result = Write(s);
			CardOff();
			if (result == McErrNone)
			{
				Sound(SND_ITEM);
				MenuTell("YOUR PROGRESS IS SAVED");
				return;
			}
		}
		if (!Trouble(result)) return;
	}
}

int CardLoad(SAVE *s)
{
	int result;

	while (1)
	{
		MenuShow("CHECKING THE MEMORY CARD", 0);
		CardOn();
		result = Look();
		if (result == McErrNotFormat) result = McErrFileNotExist;
		if (result == McErrNone) result = Read();
		CardOff();
		if (result == McErrNone && Good(&file.save))
		{
			*s = file.save;
			return 1;
		}
		if (!Trouble(result == McErrNone ? McErrCardInvalid : result)) return 0;
	}
}
#endif
