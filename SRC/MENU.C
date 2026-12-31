/*
	MENU.C - the first screens: the logo, the title, the options, and "now loading".
	They work like the original's routines from 0x0604108C to 0x060421CA in
	DIRECTOR.PPB. The pictures are in MENU.DAT, see tools\make_ps1_menu.py.

	The Saturn showed 224 lines, so everything is 8 lines lower here.
*/
#include "GAME.H"

#define MENU_FILE		"\\MENU\\MENU.DAT;1"
#define TOP				8
#ifndef TITLE_TICKS
#define TITLE_TICKS		7500			/* nobody does anything: a demo begins */
#endif
#define LOGO_TICKS		240
#define SPLASH_FILE		"\\MENU\\LOGOS.DAT;1"
#define SPLASH_PICTURES	6				/* two, each in three parts */
#define SPLASH_TICKS	150				/* how long each one stays, without the fades */

/* the pictures in the file */
#define PIC_PAGE		0				/* the small ones */
#define PIC_LOGO		1
#define PIC_TITLE		7
#define PIC_END			13
#define PIC_CLEAR		13				/* its letters and numbers, then the picture */
#define PIC_CLEAR_END	17
#define PIC_STAFF		17				/* the staff roll */
#define PIC_STAFF_END	24

/* the small ones' colours */
#define CL_KNIFE		0
#define CL_ITEM			1
#define CL_HEADING		2
#define CL_PRESS		3
#define CL_LETTERS		4
#define CL_LOADING		6
#define CL_SIGNS		7
#define CL_CREDIT		8
#define CL_CLEAR		9				/* the words, and the number */
#define CL_CLEAR_NUM	10

#define Z_BACK			0
#define Z_MENU			10

int g_level = 1, g_knives = 20, g_control, g_mono;
int g_slash = PAD_SQUARE, g_jump = PAD_X, g_throw = PAD_CIRCLE;

/* what square, X and circle do: 0 = knife, 1 = katana, 2 = jump */
static u_char control[6][3] =
{
	{ 1, 2, 0 }, { 0, 2, 1 }, { 2, 1, 0 }, { 1, 0, 2 }, { 0, 1, 2 }, { 2, 0, 1 }
};
static int	clock;

static void Small(int clut, int u, int v, int w, int h, int x, int y, int dim)
{
	PictureBlend(dim);
	PictureDraw(Z_MENU, getTPage(0, 0, 960, 0), getClut(960 + (clut & 3) * 16, 240 + (clut >> 2)), u, v, w, h, x, y + TOP, 0);
	PictureBlend(0);
}

static void Letters(int x, int y, char *s, int dim)
{
	int c;

	for (; *s; s++, x += 8)
	{
		c = *s;
		if (c >= '0' && c <= '9') c -= '0';
		else if (c >= 'A' && c <= 'Z') c -= 'A' - 10;
		else if (c == '.') c = 36;
		else if (c == ':') c = 37;
		else if (c == '-') c = 38;
		else continue;
		Small(CL_LETTERS, (c & 31) * 8, (c >> 5) * 16, 8, 16, x, y, dim);
	}
}

/* a 320 x 224 picture with 15 bits for a pixel. A sprite can only be 256 wide */
static void Background(int vx, int vy)
{
	int i;

	for (i = 0; i < 2; i++)
		PictureDraw(Z_BACK + i, getTPage(2, 0, vx + i * 256, vy), 0, 0, 0, i ? 64 : 256, 224, i * 256, TOP, 0);
}

/* one more frame. Returns how many ticks went by; the pad's new presses are in hit */
static int	hit;
static int MenuFrame(int dark)
{
	if (dark) ScreenFade(dark);
	FrameEnd();
	PadUpdate();
	hit = g_pad_hit;
	clock += g_ticks;
	DiscMusicTick();
	return g_ticks;
}

/* up, down, left, right: once, and after a moment again and again */
static int Direction(void)
{
	static int	held, next;
	int			d = g_pad & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT);

	if (!d) { held = 0; next = 20; return 0; }
	held += g_ticks;
	if (hit & d) { held = 0; next = 20; return hit & d; }
	if (held < next) return 0;
	next += 4;
	return d;
}

#if START_SPLASH
/* ---- our own two pictures ----------------------------------------------------- */
/* only once, before everything else. START goes on to the next one */
void SwiftLogos(void)
{
	int n, i, time, dark;

	PicturesLoad(SPLASH_FILE, 0, SPLASH_PICTURES);
	for (n = 0; n < 2; n++)
	{
		time = 0;
		dark = 256;
		hit = 0;
		while (dark < 256 || !time)
		{
			FrameBegin();
			for (i = 0; i < 2; i++)						/* a sprite can only be 256 wide */
				PictureDraw(Z_BACK + i, getTPage(2, 0, 512 + i * 256, n * 256), 0, 0, 0, i ? 64 : 256, 240, i * 256, 0, 0);
			i = MenuFrame(dark);
			if (hit & PAD_ST) time = SPLASH_TICKS;
			if (time >= SPLASH_TICKS) { dark += i * 8; continue; }
			if (dark > 0 && (dark -= i * 8) < 0) dark = 0;
			if (!dark || !time) time += i;
		}
	}
	FrameBegin(); FrameEnd();
	FrameBegin(); FrameEnd();
	SetDispMask(0);
}
#endif

/* ---- the logo --------------------------------------------------------------- */
/* meanwhile everything that is always needed is loaded */
void Logo(void)
{
	int start;

	PicturesLoad(MENU_FILE, PIC_LOGO, PIC_TITLE);	/* right onto the screen */
	VideoShow();
	start = VSync(-1);
	HeroLoad();
	while (VSync(-1) - start < LOGO_TICKS)
	{
		PadUpdate();
		if (g_pad_hit & PAD_ST) break;
	}
	SetDispMask(0);
}

#if MEMORY_CARD
/* ---- questions about the memory card -------------------------------------------- */
static void Centred(int y, char *s, int dim)
{
	if (s) Letters(160 - strlen(s) * 4, y, s, dim);
}

int MenuAsk(char *line1, char *line2, char *question, int yes)
{
	int n, dark = 256, chosen = 0;

	hit = 0;
	while (!chosen || dark < 256)
	{
		FrameBegin();
		Centred(64, line1, 0);
		Centred(82, line2, 0);
		Centred(112, question, 0);
		Letters(116, 144, "YES", !yes || (chosen && (clock & 8)));
		Letters(180, 144, "NO", yes || (chosen && (clock & 8)));
		n = MenuFrame(dark);
		if (chosen) { dark += n * 16; continue; }
		if ((dark -= n * 16) < 0) dark = 0;
		if (hit & (PAD_LEFT | PAD_RIGHT)) { yes ^= 1; Sound(0x10c); }
		if (hit & (PAD_ST | PAD_X | PAD_CIRCLE)) { chosen = 1; Sound(0x108); }
	}
	FrameBegin(); FrameEnd();
	FrameBegin(); FrameEnd();
	return yes;
}

void MenuShow(char *line1, char *line2)
{
	int i;

	for (i = 0; i < 3; i++)							/* on both pictures, because nothing moves now */
	{
		FrameBegin();
		Centred(88, line1, 0);
		Centred(106, line2, 0);
		FrameEnd();
	}
}

void MenuTell(char *line)
{
	int time = 0;

	hit = 0;
	while (time < 100 && !(hit & (PAD_ST | PAD_X | PAD_CIRCLE)))
	{
		FrameBegin();
		Centred(88, line, 0);
		time += MenuFrame(0);
	}
}
#endif

/* ---- now loading ------------------------------------------------------------- */
void NowLoading(void)
{
	int i;

	PicturesLoad(MENU_FILE, PIC_PAGE, PIC_PAGE + 1);
	HeroForget();									/* his pictures were in the same place */
	for (i = 0; i < 3; i++)
	{
		FrameBegin();
		Small(CL_LOADING, 0, 80, 200, 19, 69, 102, 0);
		FrameEnd();
	}
}

/* ---- the end of a stage ---------------------------------------------------------- */
/* with zeros in front */
static void Digits(int x, int y, int n, int count, int dim)
{
	char s[12];

	s[count] = 0;
	while (count) { s[--count] = '0' + n % 10; n /= 10; }
	Letters(x, y, s, dim);
}

static void ClearPiece(int clut, int page, int u, int v, int w, int h, int x, int y, int z)
{
	PictureDraw(z, getTPage(0, 0, 832 + page * 64, 0), getClut(960 + (clut & 3) * 16, 240 + (clut >> 2)), u, v, w, h, x, y + TOP, 0);
}

static int AddBonus(int *bonus)
{
	int n = *bonus > 100 ? 100 : *bonus;

	*bonus -= n;
	Score(n);
	return *bonus;
}

void StageClear(int number)
{
	int time = 0, dark = 256, n;

	BonusCount();
	SoundsStop();
	Sound(SND_CLEAR_TUNE);
	PicturesLoad(MENU_FILE, PIC_PAGE, PIC_PAGE + 1);
	HeroForget();
	PicturesLoad(MENU_FILE, PIC_CLEAR, PIC_CLEAR_END);
	number--;
	while (dark < 256 || time < 480)
	{
		FrameBegin();
		Background(512, 0);
		if (number < 8) ClearPiece(CL_CLEAR_NUM, number >> 2, (number & 3) * 64, 64, 64, 88, 128, 8, Z_BACK + 2);
		else ClearPiece(CL_CLEAR_NUM, 0, 0, 152, 72, 88, 128, 8, Z_BACK + 2);
		ClearPiece(CL_CLEAR, 0, 0, 0, 256, 64, 16, 24, Z_BACK + 3);
		ClearPiece(CL_CLEAR, 1, 0, 0, 32, 64, 272, 24, Z_BACK + 4);
		Letters(48, 88, "HIGH SCORE", 0);
		Digits(208, 88, g_high, 8, 0);
		Letters(88, 112, "SCORE", 0);
		Digits(208, 112, g_score, 8, 0);
		Letters(48, 144, "LIFE BONUS", 0);
		Digits(232, 144, g_life_bonus, 5, 0);
		Letters(48, 168, "NO KNIVES BONUS", 0);
		Digits(232, 168, g_knife_bonus, 5, 0);
		Letters(48, 192, "NO DAMAGE BONUS", 0);
		Digits(232, 192, g_damage_bonus, 5, 0);
		for (n = MenuFrame(dark); n > 0; n--)
		{
			if (time >= 480) { dark += 8; continue; }
			if (dark > 0) dark -= 16;
			if (++time <= 160) continue;
			/* a hundred points of each go over on every tick */
			if (!(AddBonus(&g_life_bonus) + AddBonus(&g_knife_bonus) + AddBonus(&g_damage_bonus)) &&
				(hit & (PAD_ST | PAD_X | PAD_CIRCLE | PAD_SQUARE))) time = 480;
		}
	}
	SoundsStop();
	FrameBegin(); FrameEnd();
	FrameBegin(); FrameEnd();
}

/* ---- the last life is gone ------------------------------------------------------- */
/* Sho looks at you, and a number counts down. If nobody presses START, the same movie
   goes on to GAME OVER. How many continues are left stands above it */
int AskContinue(int credits)
{
	static u_char	picture[128 * 16];
	static u_short	part[2][32 * 16];				/* four bits for a pixel */
	static u_short	colours[16];
	RECT			r;
	int				i, k, start;

	PicturesLoad(MENU_FILE, PIC_PAGE, PIC_PAGE + 1);
	HeroForget();
	if (!credits)
	{
		MoviePlay("\\MOVIES\\GAMEOVER.STR;1", 1);
		return 0;
	}
	for (start = 1; start >= 0; start--)
	{
		/* CREDIT and a digit, from the page of small pictures */
		setRECT(&r, 960, 104, 28, 16);
		StoreImage(&r, (u_long *)part[0]);
		setRECT(&r, 960 + (credits - !start) * 4, 120, 4, 16);
		StoreImage(&r, (u_long *)part[1]);
		setRECT(&r, 960 + (CL_CREDIT & 3) * 16, 240 + (CL_CREDIT >> 2), 16, 1);
		StoreImage(&r, (u_long *)colours);
		DrawSync(0);
		for (i = 0; i < 16; i++) for (k = 0; k < 128; k++)
			picture[i * 128 + k] = (k < 112 ? part[0][i * 28 + (k >> 2)] : part[1][i * 4 + (k - 112 >> 2)]) >> (k & 3) * 4 & 15;
		MovieSign(picture, colours);
		if (!start) break;
		MovieButton(50, 520);
		if (MoviePlay("\\MOVIES\\CNTCOUNT.STR;1", 1)) { MovieSign(0, 0); return 0; }
	}
	MoviePlay("\\MOVIES\\CONTINUE.STR;1", 0);
	MovieSign(0, 0);
	return 1;
}

void FinalScore(void)
{
	RECT	r;
	int		time = 0, dark = 0, n, dim;

	MoviePicture(512, 0);
	setRECT(&r, 512 + 176, 16, 128, 16);			/* CREDIT goes away. The picture is black there */
	ClearImage(&r, 0, 0, 0);
	while (dark < 256)
	{
		dim = time < 32;							/* the letters come slowly */
		FrameBegin();
		Background(512, 0);
		Letters(80, 160, "HIGH SCORE", dim);
		Digits(184, 160, g_high, 8, dim);
		Letters(120, 184, "SCORE", dim);
		Digits(184, 184, g_score, 8, dim);
		n = MenuFrame(dark);
		time += n;
		if (hit & PAD_ST) time = 600;
		if (time >= 600) dark += n * 8;
	}
	FrameBegin(); FrameEnd();
	FrameBegin(); FrameEnd();
}

/* ---- the staff roll ---------------------------------------------------------------- */
/* 0x06043374 in DIRECTOR.PPB. The names go up, three pixels in four ticks, and the music is track 3 of
   the disc. Then the last line stays for 20 seconds, or until START */
#define STAFF_LINES		63
#define STAFF_LAST		61				/* this one is a picture, 56 high. The others are 24 */

void StaffRoll(void)
{
	/* how far each line is below the one before it, and the last line below the end */
	static short	down[STAFF_LINES + 1] =
	{
		336, 72, 48, 48, 48, 48, 48, 48, 48, 48, 48, 48, 48, 48, 168, 72, 48, 48, 48, 48, 72, 48, 48, 48, 72, 48, 48, 48, 48, 72, 24, 48,
		48, 72, 24, 72, 24, 72, 24, 48, 24, 48, 48, 168, 48, 48, 72, 72, 72, 240, 72, 48, 48, 24, 48, 24, 48, 48, 48, 48, 48, 144, 288, 128
	};
	int				i, n, y, col, v, up = 0, over = 0, time = 0, light = 0;

	PicturesLoad(MENU_FILE, PIC_STAFF, PIC_STAFF_END);
	HeroForget();
	DiscMusicOnce(3);
	while (light < 256)
	{
		FrameBegin();
		for (i = y = 0; i <= STAFF_LINES; i++)
		{
			y += down[i];
			n = y - (up >> 2);						/* on the screen */
			if (i == STAFF_LINES) { if (n <= SCREEN_H - 16) over = 1; break; }
			if (n <= -56 || n >= SCREEN_H) continue;
			col = i / 10;							/* where it is in video memory: ten lines below each other */
			v = i % 10 * 24 + (i > STAFF_LAST ? 32 : 0);
			col = 512 + (col & 3) * 128;
			PictureDraw(Z_MENU, getTPage(0, 0, col, i / 40 << 8), getClut(512, 240), 0, v, 256, i == STAFF_LAST ? 56 : 24, 0, n + TOP, 0);
			PictureDraw(Z_MENU + 1, getTPage(0, 0, col + 64, i / 40 << 8), getClut(512, 240), 0, v, 64, i == STAFF_LAST ? 56 : 24, 256, n + TOP, 0);
		}
		if (light) LightDraw(OT_LEN - 1, light, light, light);
		n = MenuFrame(0);
		if (!over) { up += n * 3; continue; }
		time += n;
		if (time > 120 && (hit & PAD_ST)) time = 1000;
		if (time >= 1000) light += n * 8;
	}
	DiscMusicStop();
	FrameBegin(); FrameEnd();
	FrameBegin(); FrameEnd();
}

/* ---- the options ----------------------------------------------------------------- */
#define NUM_MUSIC	24
#define NUM_EFFECTS	40
static struct { char *name, *file; int sound; } tune[NUM_MUSIC] =	/* file 0 = a track of the disc */
{
	{ "TITLE", 0, 2 }, { "STAGE START", "MENU", 0x13d }, { "STAGE CLEAR", "MENU", SND_CLEAR_TUNE }, { "DEATH", "MENU", SND_DEAD_TUNE },
	{ "STAGE 1-1", "ST71" }, { "STAGE 1-2", "ST72" }, { "STAGE 2-1", "ST21" }, { "STAGE 2-2", "ST22" },
	{ "STAGE 2-3", "ST23" }, { "STAGE 3-1", "ST31" }, { "STAGE 3-2", "ST32" }, { "STAGE 4-1", "ST41" },
	{ "STAGE 4-2", "ST42" }, { "STAGE 5-1", "ST51" }, { "STAGE 5-2", "ST52" }, { "STAGE 6-1", "ST61" },
	{ "STAGE 6-2", "ST62" }, { "STAGE 7-1", "ST11" }, { "STAGE 7-2", "ST12" }, { "STAGE 8-1", "ST81" },
	{ "STAGE 8-2", "ST82" }, { "STAGE 9-1", "ST91" }, { "STAGE 9-2", "ST92" }, { "ENDING", 0, 3 }
};
static char *loaded;								/* whose sounds are in the sound memory */

static void MenuSounds(char *name)
{
	if (loaded == name) return;
	SoundLoad(name, StageWork());
	loaded = name;
}

static void Quiet(void)
{
	DiscMusicStop();
	SoundsStop();
}

static void PlayTune(int n)
{
	Quiet();
	if (!tune[n].file) { DiscMusicStart(tune[n].sound); return; }
	MenuSounds(tune[n].file);
	if (tune[n].sound) Sound(tune[n].sound);
	else MusicStart();
}

static void Wrap(int *n, int d, int count)
{
	if (d & PAD_RIGHT) if (++*n >= count) *n = 0;
	if (d & PAD_LEFT) if (--*n < 0) *n = count - 1;
}

void SetControls(void)
{
	static u_short	button[3] = { PAD_SQUARE, PAD_X, PAD_CIRCLE };
	int				*what[3], i;

	what[0] = &g_throw;
	what[1] = &g_slash;
	what[2] = &g_jump;
	for (i = 0; i < 3; i++) *what[control[g_control][i]] = button[i];
}

static void OptionsDraw(int line, int music, int effect)
{
	static char	*levels[3] = { "EASY", "NORMAL", "HARD" }, *jobs[3] = { "KNIFE", "KATANA", "JUMP" };
	static char	*names[7] = { "LEVEL", "KNIVES", "CONTROL TYPE", "MUSIC", "S.E.", "AUDIO", "EXIT" };
	static short rows[7] = { 56, 72, 88, 136, 152, 168, 184 };
	int			i, y;
	char		*s;

	Background(512, 256);
	Small(CL_HEADING, 0, 48, 112, 16, 104, 24, 0);
	for (i = 0; i < 7; i++)
	{
		y = rows[i];
		Letters(48, y, names[i], i != line);
		s = 0;
		switch (i)
		{
		case 0: s = levels[g_level]; break;
		case 1: s = Num(g_knives); break;
		case 2: s = Num(g_control + 1); break;
		case 3: s = tune[music].name; break;
		case 4: s = Num(effect); break;
		case 5: s = g_mono ? "MONO" : "STEREO"; break;
		}
		if (s) Letters(i == 1 && g_knives < 100 ? g_knives ? 168 : 176 : 160, y, s, i != line);
	}
	for (i = 0; i < 3; i++)							/* the buttons are always bright enough to read */
	{
		y = 88 + i * 16;
		Small(CL_SIGNS, 128 + i * 16, 16, 12, 12, 183, y + 1, line != 2);
		Letters(196, y, ":", line != 2);
		Letters(208, y, jobs[control[g_control][i]], line != 2);
	}
}

static void Options(void)
{
	int line = 0, music = 0, effect = 0, dark = 256, leave = 0, d, old, n;

	Quiet();
	while (1)
	{
		FrameBegin();
		OptionsDraw(line, music, effect);
		n = MenuFrame(dark);
		if (leave) { if ((dark += n * 8) >= 256) break; continue; }
		if (dark > 0 && (dark -= n * 16) < 0) dark = 0;
		d = Direction();
		if (d & (PAD_UP | PAD_DOWN))
		{
			line += d & PAD_DOWN ? 1 : 6;
			line %= 7;
			Sound(0x10c);
		}
		switch (line)
		{
		case 0: Wrap(&g_level, d, 3); break;
		case 1:
			if (d & PAD_RIGHT) g_knives = g_knives >= 100 ? 0 : g_knives + 10;
			if (d & PAD_LEFT) g_knives = g_knives ? g_knives - 10 : 100;
			break;
		case 2:
			Wrap(&g_control, d, 6);
			SetControls();
			break;
		case 3:
			Wrap(&music, d, NUM_MUSIC);
			if (hit & (PAD_X | PAD_CIRCLE)) PlayTune(music);
			if (hit & (PAD_SQUARE | PAD_TRI)) Quiet();
			break;
		case 4:
			Wrap(&effect, d, NUM_EFFECTS);
			if (hit & (PAD_X | PAD_CIRCLE)) { Quiet(); Sound(0x100 + effect); }
			if (hit & (PAD_SQUARE | PAD_TRI)) Quiet();
			break;
		case 5:
			old = g_mono;
			Wrap(&g_mono, d, 2);
			if (old != g_mono) SoundMono(g_mono);
			break;
		case 6:
			if (hit & (PAD_X | PAD_CIRCLE)) leave = 1;
			break;
		}
		if (hit & PAD_ST) leave = 1;
	}
	Quiet();
	MenuSounds("MENU");
}

/* ---- the title ---------------------------------------------------------------------- */
/* Returns 1 = the game begins, 2 = a saved one, 0 = nobody is there. movie = with the picture's own little film */
int Title(int movie)
{
	static signed char	swing[24] = { -4, -4, -3, -3, -2, -1, 1, 2, 3, 3, 4, 4, 4, 4, 3, 3, 2, 1, -1, -2, -3, -3, -4, -4 };
	static short		rows[2][3] = { { 157, 179 }, { 155, 171, 187 } };
	int					menu = 0, choice = 0, chosen, dark, idle, n, i;
	short				*row = rows[MEMORY_CARD];
	int					lines = 2 + MEMORY_CARD;		/* GAME START, maybe LOAD GAME, and OPTIONS */

	PicturesLoad(MENU_FILE, PIC_PAGE, PIC_PAGE + 1);
	HeroForget();
	PicturesLoad(MENU_FILE, PIC_TITLE, PIC_END);
	loaded = 0;
	MenuSounds("MENU");
	dark = movie && MoviePlay("\\MOVIES\\TITLE.STR;1", 1) ? 0 : 256;
	while (1)
	{
		DiscMusicStart(2);
		for (idle = chosen = 0; !chosen || dark < 256; )
		{
			FrameBegin();
			Background(512, 0);
			if (!menu)
			{
				if (clock & 16) Small(CL_PRESS, 0, 64, 152, 13, 85, 164, 0);
			}
			else
			{
				Small(CL_KNIFE, 0, 32, 40, 10, 88 + swing[clock % 24], row[choice], 0);
				for (i = 0; i < lines; i++)
				{
					if (chosen == i + 1 && (clock & 8)) continue;
					if (!i) Small(CL_ITEM, 48, 32, 80, 12, 136, row[i], choice != i);
					else if (i == lines - 1) Small(CL_ITEM, 136, 32, 64, 12, 136, row[i], choice != i);
					else Small(CL_ITEM, 0, 140, 80, 12, 132, row[i], choice != i);
				}
			}
			n = MenuFrame(dark);
			if (TITLE_DEMOS || chosen) idle += n;	/* without the demos it waits for ever */
			if (chosen || idle > TITLE_TICKS)		/* the choice blinks for a moment, then the screen gets dark */
			{
				if (!chosen) { chosen = 9; idle = 64; }
				if (idle > 64) dark += n * 8;
				continue;
			}
			if (dark > 0 && (dark -= n * 8) < 0) dark = 0;
			if (hit) idle = 0;
			if (menu && (hit & (PAD_UP | PAD_DOWN))) 
			{
				choice = (choice + (hit & PAD_DOWN ? 1 : lines - 1)) % lines;
				Sound(0x10c);
			}
			if ((hit & PAD_ST) || (menu && (hit & (PAD_X | PAD_CIRCLE))))
			{
				Sound(0x108);
				if (menu) chosen = choice + 1;
				menu = 1;
			}
		}
		DiscMusicStop();
		if (chosen != lines) break;
		Options();
		dark = 256;
	}
	FrameBegin(); FrameEnd();
	FrameBegin(); FrameEnd();
	return chosen == 9 ? 0 : chosen;
}
