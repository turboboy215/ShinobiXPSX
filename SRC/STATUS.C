/*
	STATUS.C - the original's display at the top of the screen: health, shurikens,
	spirits (ten are worth a life), lives, and below that a boss's health.
	The routine there is at 0x060619D4.

	It is made of pieces of 8 x 16 pixels, all in one small picture of the stage
	file (hud_picture in tools\make_ps1_data.py). x, y and the numbers of tiles
	are the original's, so a place is given in rows and columns of 8 pixels.
*/
#include "GAME.H"

int g_lives;

/* places in the picture */
#define HUD_DIGIT		0, 0			/* ten of them, 8 pixels each */
#define HUD_LINE		80, 0, 8
#define HUD_STAR		88, 0, 16
#define HUD_LIFE		104, 0, 16
#define HUD_SPIRIT		120, 0, 24
#define HUD_PLAYER		0, 16, 48
#define HUD_BOSS		48, 16, 40
#define HUD_EMPTY		0, 32, 8
#define HUD_END			136, 32, 8
#define BAR_CELLS		12
/* and two pictures of the shared set */
#define TEX_NOTCH		45
#define TEX_MAGIC		53

/* a piece. clut: 0 to 3 */
static void Piece(int column, int row, int u, int v, int wide, int high, int clut)
{
	PictureDraw(Z_TEXT, g_stage->hud_tpage, g_stage->hud_clut[clut], g_stage->hud_u + u, g_stage->hud_v + v,
		wide, high, column * 8, row * 8 + 8, 0);
}

static void Number(int column, int n)
{
	char *s;

	for (s = Num(n); *s; s++, column++) Piece(column, 1, (*s - '0') * 8, 0, 8, 16, 0);
}

/* 95 pixels are full health. The less there is, the redder it is */
static void HealthBar(int row, int health, int full)
{
	int wide, colour, i, n;

	if (health < 0) health = 0;
	wide = ((health << 8) / full * 95 + 128) >> 8;
	colour = 3 - wide / 23;
	if (colour < 0) colour = 0;
	for (i = 0; i < BAR_CELLS; i++)
	{
		n = wide > 8 ? 8 : wide;
		wide -= n;
		if (n) Piece(6 + i, row, 8 + ((colour & 1) * 8 + n - 1) * 8, 32 + (colour >> 1) * 16, 8, 16, 0);
		else Piece(6 + i, row, HUD_EMPTY, 16, 0);
	}
	Piece(6 + BAR_CELLS, row, HUD_END, 16, 0);
}

void StatusStage(int n)
{
	Piece(4, 24, n * 8, 0, 8, 16, 0);
	Piece(5, 24, HUD_LINE, 16, 0);
	Piece(6, 24, 8, 0, 8, 16, 0);
}

/* one of the pictures that all stages share */
static void Shared(int tex, int clut, int x, int y)
{
	TEX *t = &TEXS(StageSet(SET_COMMON))[tex];

	if (t->w) PictureDraw(Z_TEXT + 1, t->tpage, clut, t->u, t->v, t->w, t->h, x + t->trim_x, y + t->trim_y + 8, 0);
}

void Status(void)
{
	int i;

	for (i = 1; i < HERO_HEALTH; i++)				/* the lines between the parts of his health */
		Shared(TEX_NOTCH, StageSet(SET_EFFECTS)->clut[FX_STARS], 48 + 95 * i / HERO_HEALTH, 12);
	if (g_magic_ready) Shared(TEX_MAGIC, StageSet(SET_COMMON)->clut[5], 152, 8);	/* his magic is ready */
	Piece(0, 1, HUD_PLAYER, 16, 0);
	HealthBar(1, g_hero.health, HERO_HEALTH);
	Piece(22, 1, HUD_STAR, 16, 1);
	Piece(24, 1, HUD_LINE, 16, 0);
	Number(25, g_hero.stars);
	Piece(28, 0, HUD_SPIRIT, 24, 2);
	Piece(31, 1, HUD_LINE, 16, 0);
	Number(32, g_hero.scrolls);
	Piece(34, 1, HUD_LIFE, 16, 3);
	Piece(36, 1, HUD_LINE, 16, 0);
	Number(37, g_lives);
	if (g_boss_full)
	{
		Piece(1, 3, HUD_BOSS, 16, 0);
		if (g_stage->number != STAGE_9_2) HealthBar(3, g_boss, g_boss_full);	/* the spirits stand there: KAZUMA.C */
	}
}
