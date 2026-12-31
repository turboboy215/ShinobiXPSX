/*
	MAGIC.C - the player's magic, and the power of the sword.

	There are three of them, and only one works at a time:
	  - his own magic. The sign at the top of the screen shows that he has one. The dragon
	    ZIRYU comes in the clouds, and lightning hurts everything on the screen.
	  - the god BISYAMON sets his sword on fire (an item). It cuts twice as deep, the
	    ghost of the god appears behind every slash, and his shurikens burn.
	  - eight images of himself become a shield (an item). It stops the next hits, and he
	    leaves a shadow behind.
	The last two are gone after six points of damage, or when he dies.

	First he strikes a pose, then there is the spectacle, then the result. All that time
	everything else stands still (g_frozen).

	The original keeps the state in one word, and some of its rules depend on that:
	look for M_ below. For example the sword is not twice as strong any more once he has
	used his own magic, although it still burns.

	The Saturn could make all layers brighter or darker. Here a grey rectangle is added to
	the picture, or taken away from it.
*/
#include "GAME.H"

/* the state of the magic */
#define M_KIND		0x000f			/* what he does next, or did last: C_ */
#define M_POWER		0x00f0			/* which power is on: 0 = the shield */
#define M_SWORD		0x0040
#define M_CAST		0x2000			/* he begins as soon as he can */
#define M_ACTIVE	0x4000			/* a power is on */
#define M_RUNS		0x8000			/* the spectacle has begun */
#define C_SHIELD	0
#define C_OWN		2
#define C_SWORD		4
#define C_NYORAI	6				/* the last one: NYORAI.C */

int g_magic_ready, g_frozen, g_shake;
static int magic, strength;			/* strength: how much damage the power can still take */
static int before;					/* the state before he used his own magic, -1 = no power was on */

/* ---- the pictures --------------------------------------------------------- */
#define MAGIC_BYTES	(52*1024)
#define COLOURS		640
static u_long	file[MAGIC_BYTES/4];	/* offset of the SPRITES, 256 + 3 * 128 colours, SPRITES */
static SPRITES	*pictures;
static ANIM		one;

/* its frames */
#define P_CLOUDS	0
#define P_DRAGON	1				/* all of him, very small at first */
#define P_BODY		2
#define P_NECK		3
#define P_HEAD		4
#define P_BOLT		5
#define P_BRANCHES	6
#define P_DUST		7
#define P_RISES		8				/* BISYAMON */
#define P_STANDS	9
#define P_LIGHT		11
#define P_GHOST		12				/* of BISYAMON, 2 of them: on the ground, and in the air */
#define P_SHADOW	14

/* the colours: three rows of video memory below the sprites' */
#define HOT_CLUT	getClut(0, 250)		/* the hero with the burning sword */
#define GREY_Y		251
#define ROW_CLUT	getClut(0, 252)		/* of the spectacle, and from 128 of the ghosts */
#define GHOST_CLUT	getClut(128, 252)

void MagicLoad(void)
{
	CdLoad("\\HERO\\MAGIC.SPR;1", file, MAGIC_BYTES);
	pictures = (SPRITES *)((char *)file + file[0]);
	one.spr = pictures;
}

static void Colours(int x, int y, int first, int count)
{
	RECT r;

	setRECT(&r, x, y, count, 1);
	LoadImage(&r, (u_long *)((u_short *)(file + 1) + first));
}

void MagicColours(void)
{
	static u_short	grey[256];
	RECT			r;
	int				i;

	Colours(0, 250, 0, 256);
	Colours(128, 252, 512, 128);
	for (i = 1; i < 256; i++) grey[i] = 0x8000 | 16 << 10 | 16 << 5 | 16;
	setRECT(&r, 0, GREY_Y, 256, 1);
	LoadImage(&r, (u_long *)grey);
	DrawSync(0);
}

/* x, y: as on the original's screen of 224 lines */
static void Show(int frame, int x, int y, int z, int fade)
{
	one.frame = frame;
	g_z = z;
	SpriteDraw(&one, x, y + 8, 0, ROW_CLUT, fade);
}

static void ShowBig(int frame, int x, int y, int z, int sx, int sy, int angle, int fade)
{
	one.frame = frame;
	g_z = z;
	SpriteFree(&one, x, y + 8, 0, sx, sy, -angle, ROW_CLUT, fade);
}

static int		show = -1;			/* C_, -1 = there is none */

/* ---- light and dark ------------------------------------------------------- */
/* 0 = as usual, 255 = all white, -48 = darker */
#define DARK		-48
static int shade, shade_to, shade_speed;
static int shade_all;				/* 0 = only what is behind the sprites */

static void ShadeTo(int to, int speed, int all)
{
	shade_to = to;
	shade_speed = speed;
	shade_all = all;
}

static void ShadeTick(void)
{
	if (shade < shade_to && (shade += shade_speed) > shade_to) shade = shade_to;
	else if (shade > shade_to && (shade -= shade_speed) < shade_to) shade = shade_to;
}

/* for the tiles in front of the sprites: STAGE.C draws them once more in one grey */
int MagicShade(void) { return show == C_NYORAI ? NyoraiShade() : shade_all ? 0 : shade; }

static void ShadeDraw(void)
{
	TILE	*t = (TILE *)g_prim;
	int		z = shade_all ? Z_TEXT - 1 : Z_FAR, c = shade < 0 ? -shade : shade;

	if (!shade || g_prim > g_prim_end) return;
	setTile(t);
	setSemiTrans(t, 1);
	setRGB0(t, c, c, c);
	setXY0(t, 0, 0);
	setWH(t, SCREEN_W, SCREEN_H);
	PutPrim(z, t);
	g_prim = (char *)(t + 1);
	AddTPage(z, getTPage(0, shade < 0 ? 2 : 1, 0, 0));	/* 1 = add, 2 = take away */
}

/* ---- the spectacle -------------------------------------------------------- */
#define FOREVER		0xffff
static u_short	own_steps[8] = { 8, 8, 8, 80, 40, 20, 90, 2 };		/* ticks */
static u_short	sword_steps[6] = { FOREVER, 60, 1, 60, 2, 2 };
static u_short	shield_steps[4] = { FOREVER, 2, FOREVER, 2 };

static u_short	*steps;
static int		fresh;				/* it has just begun */
static int		step, time;			/* time: ticks since this step began */
static int		total;				/* since the beginning, or since BISYAMON raised his sword */

/* BISYAMON */
#define NUM_DUST	20
static struct { short left, x, y; } dust[NUM_DUST];
static int		home_x, home_y;		/* fixed: where the view was */
static int		rises;				/* half pixels: how low he is */
static int		dust_y, dust_n[4];	/* how far it is in its four tables */
static int		copies, copy_x[3], copy_fade[3];

/* the shield */
static int		pull;				/* ticks the images have been coming */

static void ShowStart(int kind)
{
	show = kind;
	fresh = 1;
	step = time = total = 0;
	if (kind == C_NYORAI) NyoraiBegins();
	else if (kind == C_OWN)
	{
		steps = own_steps;
		Colours(0, 252, 256, 128);
		Sound(SND_DRAGON);
	}
	else if (kind == C_SWORD)
	{
		steps = sword_steps;
		Colours(0, 252, 384, 128);
		home_x = g_view_x;
		home_y = g_view_y;
		rises = 848;
		bzero((u_char *)dust, sizeof(dust));
		bzero((u_char *)dust_n, sizeof(dust_n));
		dust_y = 30;
		copies = 0;
		Sound(SND_GOD_RISES);
		Sound(SND_GOD);
	}
	else
	{
		steps = shield_steps;
		pull = 0;
		Sound(SND_IMAGES);
		Sound(SND_SHIELD);
	}
}

static void NextStep(void)
{
	time = 0;
	step++;
	if (show == C_OWN)
	{
		if (step == 3) Sound(SND_FLASH);
		if (step == 5) Sound(SND_ROAR);
	}
	if (show == C_SWORD)
	{
		if (step == 3) { total = 1; Sound(SND_LIGHT); }
		if (step == 4) shade = 255;
	}
}

static void ShowEnd(void)
{
	show = -1;
	ShadeTo(0, 4, 1);
}

static void OwnTick(void)
{
	if (step == 6)
	{
		g_shake = 1;
		if (!(total & 31)) shade = 255;				/* lightning */
		ShadeTo(DARK, 10, 1);
		if (g_clock % 15 == 0) Sound(SND_THUNDER);
	}
	if (step == 7) { shade = 255; g_shake = 0; ShowEnd(); }
}

static int Around(int *n, int count)
{
	int was = *n;

	if (++*n >= count) *n = 0;
	return was;
}

/* Four new clouds of dust on every tick, all along the ground */
static void DustTick(int more)
{
	static short	x1[16] = { 20, 120, 200, 300, 40, 100, 220, 280, 60, 140, 180, 260, 80, 150, 170, 240 };
	static u_char	y1[11] = { 225, 223, 221, 227, 223, 218, 228, 223, 223, 216, 228 };
	static u_char	x2[35] = { 150, 180, 180, 140, 180, 140, 190, 120, 200, 120, 170, 150, 200, 120, 210, 110, 210, 100, 160,
						170, 200, 110, 210, 120, 160, 100, 190, 130, 190, 130, 200, 110, 180, 140, 210 };
	static u_char	y2[12] = { 214, 215, 213, 214, 214, 210, 215, 210, 210, 212, 208, 215 };
	int				i, n = more ? 4 : 0;

	for (i = 0; i < NUM_DUST; i++)
	{
		if (dust[i].left) dust[i].left--;
		if (dust[i].left || !n) continue;
		dust[i].left = 7;
		if (n-- == 1)
		{
			dust[i].x = x2[Around(&dust_n[2], 35)];
			dust[i].y = y2[Around(&dust_n[3], 12)] + dust_y;
		}
		else
		{
			dust[i].x = x1[Around(&dust_n[0], 16)];
			dust[i].y = y1[Around(&dust_n[1], 11)] + dust_y;
		}
	}
}

static void GodTick(void)
{
	int i;

	if (step < 3) DustTick(step < 2);
	if (step) dust_y++; else if (dust_y) dust_y--;
	if (step == 0)
	{
		g_shake = 1;
		rises -= 2;
		if (rises <= 416) { rises = 416; NextStep(); g_shake = 0; }
	}
	if (step == 3)									/* more and more of him */
	{
		for (i = 0; i < copies; i++) if ((copy_x[i] += 2) > 30 * (i + 1)) copy_x[i] = 30 * (i + 1);
		if (!copies) { copies = 1; copy_x[0] = copy_fade[0] = 0; }
		else if (total % 10 == 0 && copies < 3)
		{
			copy_x[copies] = copy_x[copies - 1];
			copy_fade[copies] = copies;
			copies++;
		}
	}
	if (step == 3 && total * total * 22 > 9 * 3600) ShadeTo(255, 10, 1);
	if (step == 5) ShowEnd();
}

#define FURTHEST	1390			/* the last of the eight images: how far away it is at first */

static void ShieldTick(void)
{
	if (step == 0)
	{
		if (FURTHEST + 220 - pull * 10 <= 0)
		{
			shade = 255;
			ShadeTo(0, 8, 1);
			Sound(SND_FLASH);
			NextStep();
		}
		pull++;
	}
	else if (step == 2 && !shade) NextStep();
	else if (step == 3) ShowEnd();
}

/* after everything else has had its turn */
void MagicTick(void)
{
	if (show == C_NYORAI)
	{
		if (NyoraiTick()) show = -1;
	}
	else if (show >= 0)
	{
		if (fresh) ShadeTo(DARK, 6, 0);
		fresh = 0;
		if (steps[step] != FOREVER && time >= steps[step]) NextStep();
		total++;
		time++;
		if (show == C_OWN) OwnTick();
		else if (show == C_SWORD) GodTick();
		else ShieldTick();
	}
	ShadeTick();
}

static void OwnDraw(void)
{
	static short	bolt[4] = { 112, 290, 36, 208 }, branches[3] = { 272, 144, 48 };
	int				size;

	Show(P_CLOUDS, 160, 88, Z_NEAR + 1, step < 3 ? 3 - step : 0);
	if (step == 3 || step == 4)
	{
		size = step == 4 ? ONE : time * time * ONE / 6400;
		ShowBig(P_DRAGON, 168, 112, Z_NEAR + 2, size, size, 0, step == 3);
		ShowBig(P_BODY, 272, 96, Z_NEAR + 1, size, size, 0, step == 3);
		ShowBig(P_NECK, 64, 60, Z_NEAR + 1, size, size, 64, step == 3);
	}
	if (step < 5) return;
	Show(P_NECK, 188, 64, Z_NEAR + 2, 0);
	Show(P_HEAD, 140, 56, Z_NEAR + 3, 0);
	Show(P_BODY, 272, 96, Z_NEAR + 1, 0);
	ShowBig(P_NECK, 64, 60, Z_NEAR + 1, ONE, ONE, 64, 0);
	if (step < 6) return;
	Show(P_BOLT, bolt[total & 3], 208, Z_NEAR + 2, 0);
	Show(P_BRANCHES, branches[g_clock % 3], 208, Z_NEAR + 4, 0);
}

static void GodDraw(void)
{
	int x = (home_x - g_view_x) >> 16, y = (home_y - g_view_y) >> 16, i, size;

	for (i = 0; i < NUM_DUST; i++)
		if (dust[i].left && step < 3)
		{
			size = ONE * 25 / 16 + (dust[i].left - 7) * 192;
			ShowBig(P_DUST, x + dust[i].x, y + dust[i].y, Z_NEAR + 2, size, size, 0, 1);
		}
	if (step < 2) Show(P_RISES, x + 160, y + (rises >> 1), Z_NEAR + 1, 0);
	if (step == 2 || step == 3) Show(P_STANDS, 159, 208, Z_NEAR + 2, 0);
	if (step == 3)
		for (i = copies - 1; i >= 0; i--)
		{
			Show(P_STANDS, 159 - copy_x[i], 208, Z_NEAR + 1, copy_fade[i] ? copy_fade[i] : 1);
			Show(P_STANDS, 159 + copy_x[i], 208, Z_NEAR + 1, copy_fade[i] ? copy_fade[i] : 1);
		}
	if (step == 3 || step == 4)						/* the light of his sword: up to 6 times as wide and 22 times as high */
		ShowBig(P_LIGHT, 152, 96, Z_NEAR + 4, total * total * 6 * ONE / 3600, total * total * 22 * ONE / 3600, 160, 0);
}

static void ShieldDraw(void)
{
	static u_char	way[8] = { 224, 96, 160, 32, 192, 64, 128, 0 };
	int				i, k, far;

	if (step) return;
	for (i = 0; i < 8; i++)
		for (k = 0; k < 12; k++)
		{
			far = 340 + i * 150 - pull * 10 + k * 20;
			if (far <= 0 || far > 400) continue;
			HeroImage((g_hero.x >> 16) - g_cam_x + (Cos(way[i]) * far >> 16),
				(g_hero.y >> 16) - g_cam_y - (Sin(way[i]) * far >> 16), k / 3);
		}
}

/* ---- the pose, and what comes of it --------------------------------------- */

/* does he begin now? pose = the state for it */
int MagicBegins(int pose, int pressed)
{
	if (!(magic & M_CAST) && !(g_magic_ready && pressed)) return 0;
	g_hero.state = pose;
	Sound(SND_POSE);
	g_frozen = 1;
	if (!(magic & M_CAST)) magic = (magic & ~M_KIND) | M_CAST | C_OWN;
	return 1;
}

/* an item with a power. It works at once */
void MagicItem(int sword)
{
	magic = (magic & ~M_KIND) | M_CAST | (sword ? C_SWORD : C_SHIELD);
}

void MagicNyorai(void)
{
	magic = (magic & ~M_KIND) | M_CAST | C_NYORAI;
}

/* he can not take anything now */
int MagicBusy(void) { return magic & (M_CAST | M_RUNS); }

/* everything on the screen is hurt. Not twice */
static void Strike(BODY *b, int damage)
{
	int dx = b->x - g_view_x - (160 << 16), dy = b->y - g_view_y - (128 << 16);

	if ((b->flags & F_HURT) || dx > 192 << 16 || dx < -(192 << 16) || dy > 160 << 16 || dy < -(160 << 16)) return;
	b->health -= damage;
	b->flags |= F_HURT;
}

static void Result(void)
{
	int i;

	switch (magic & M_KIND)
	{
	case C_SHIELD:
		magic = (magic & ~M_POWER) | M_ACTIVE;
		strength = 6;
		break;
	case C_SWORD:
		magic = (magic & ~M_POWER) | M_ACTIVE | M_SWORD;
		strength = 6;
		break;
	case C_OWN:
		for (i = 0; i < NUM_ENEMIES; i++) if (g_enemy[i].kind && g_enemy[i].kind != E_CAPSULE && (g_enemy[i].kind != E_KAZUMA || !(g_enemy[i].way & 0x4000))) Strike(&g_enemy[i].b, 8);
		for (i = 0; i < NUM_OBJECTS; i++)
			if (g_object[i].kind && g_object[i].kind != OB_PLANT && g_object[i].kind != OB_GROVE_LEAF && g_object[i].kind != OB_FALLING && !IS_HOUSE(g_object[i].kind) && !IS_TUNNEL(g_object[i].kind) && !IS_KAZUMA(g_object[i].kind) &&
				(g_object[i].kind != OB_VAN || (g_object[i].b.flags & F_NEW))) Strike(&g_object[i].b, 8);
		g_magic_ready = 0;
		if (before >= 0) magic = before & ~M_CAST;	/* his old power comes back */
		break;
	case C_NYORAI:
		for (i = 0; i < NUM_ENEMIES; i++) if (g_enemy[i].kind == E_KAZUMA)
		{
			g_enemy[i].b.health = -0x7fff;
			g_enemy[i].b.flags |= F_HURT;
		}
		break;
	}
}

/* on every tick of the pose */
void MagicPose(void)
{
	HERO *h = &g_hero;

	if (!h->a.step && !h->a.count) before = (magic & M_ACTIVE) && strength > 0 ? magic : -1;
	if (!h->a.ended || show >= 0) return;
	if (!(magic & M_RUNS))
	{
		ShowStart(magic & M_KIND);
		magic = (magic | M_RUNS) & ~M_ACTIVE;
		GhostsEnd();
		return;
	}
	magic &= ~(M_RUNS | M_CAST);
	h->state = 0;
	h->flags &= ~F_JUMP;
	h->safe = 80;
	h->vy = 0;
	g_frozen = 0;
	Result();
}

/* a new life. sections = he goes on from the first section of a stage to the second */
void MagicReset(int sections)
{
	if (!sections) magic = strength = 0;
	magic &= ~(M_RUNS | M_CAST);
	show = -1;
	g_frozen = g_shake = shade = shade_to = 0;
	GhostsEnd();
}

void MagicEnds(void) { magic &= ~M_ACTIVE; }

/* ---- the powers ------------------------------------------------------------ */

/* does his sword burn? */
int MagicSword(void) { return (magic & (M_ACTIVE | M_POWER)) == (M_ACTIVE | M_SWORD); }

int MagicShield(void) { return (magic & (M_ACTIVE | M_POWER)) == M_ACTIVE; }

/* what a slash takes from an enemy. A shuriken only takes 1, a burning one 2 */
int MagicSlash(void) { return (magic & (M_ACTIVE | M_KIND)) == (M_ACTIVE | C_SWORD) ? 4 : 2; }

/* a power gets weaker */
void MagicWeaker(int n)
{
	strength -= n;
	if (strength > 0) return;
	strength = 0;
	magic &= ~M_ACTIVE;
}

static int	shadow, shadow_x, shadow_y, shadow_left;	/* shadow: ticks + 1 */

/* the shield has stopped something */
void MagicStops(int damage)
{
	MagicWeaker(damage);
	shadow = 1;
	shadow_x = g_hero.x;
	shadow_y = g_hero.y;
	shadow_left = (g_hero.flags & F_LEFT) != 0;
	g_hero.safe = 80;
	Sound(SND_SHADOW);
}

/* ---- the ghosts ------------------------------------------------------------ */
/* They stay where the slash was for three seconds, and their swords hurt whoever comes near */
typedef struct { BODY b; int used, time; } GHOST;
static GHOST ghost[2];

void GhostsEnd(void)
{
	bzero((u_char *)ghost, sizeof(ghost));
}

/* the sword leaves one in the pictures that say so */
void GhostRises(void)
{
	GHOST	*f = ghost;
	HERO	*h = &g_hero;

	if (!MagicSword() || !(h->a.flags & 2)) return;
	h->a.flags &= ~2;
	if (f[0].used && (!f[1].used || f[1].time >= f[0].time)) f++;	/* a free place, or the older one */
	bzero((u_char *)f, sizeof(*f));
	f->used = 1;
	f->b.x = h->x;
	f->b.y = h->y;
	f->b.flags = (h->flags & F_LEFT) | F_NEW;
	f->b.a.spr = pictures;
	f->b.a.frame = P_GHOST;
	if (h->flags & F_AIR) { f->b.y -= 32 << 16; f->b.a.frame++; }
}

void GhostsTick(void)
{
	GHOST	*f;
	int		i;

	for (i = 0, f = ghost; i < 2; i++, f++)
	{
		if (!f->used) continue;
		if (f->b.flags & F_NEW) Sound(SND_GHOST);
		f->b.flags &= ~(F_NEW | F_ATTACK);
		if (f->time >= 16 && f->time <= 144) f->b.flags |= F_ATTACK;	/* only now it can hurt */
		if (!g_frozen && ++f->time >= 160) f->used = 0;
	}
	if (shadow && !g_frozen && ++shadow > 22) shadow = 0;
	if (shadow && !g_frozen) shadow_x += shadow_left ? 3 << 16 : -(3 << 16);
}

/* Does a ghost hurt this enemy? The original only looks at the first one that is there */
int GhostHits(BODY *b)
{
	int i;

	for (i = 0; i < 2; i++)
		if (ghost[i].used && (ghost[i].b.flags & F_ATTACK))
			return HitTest(b, BOX_BODY, &ghost[i].b, BOX_WEAPON) || HitTest(b, BOX_WEAK, &ghost[i].b, BOX_WEAPON);
	return 0;
}

/* ---- drawing ---------------------------------------------------------------- */

/* the colours of the hero: with the burning sword they change every other tick */
int MagicClut(int usual) { return MagicSword() && !(g_clock & 2) ? HOT_CLUT : usual; }

void MagicDraw(void)
{
	GHOST	*f;
	int		i, size;

	for (i = 0, f = ghost; i < 2; i++, f++)
	{
		if (!f->used || (f->b.flags & F_NEW)) continue;
		size = 0xa000 + f->time * 0x800;
		if (size > 0x14000) size = 0x14000;
		g_z = Z_DOOR;								/* behind him */
		SpriteFree(&f->b.a, (f->b.x >> 16) - g_cam_x, (f->b.y >> 16) - g_cam_y, (f->b.flags & F_LEFT) != 0,
			size >> 4, size >> 4, 0, GHOST_CLUT, f->time < 16 || f->time > 144 ? 3 : 2);
	}
	if (shadow)
	{
		one.frame = P_SHADOW;
		g_z = Z_SPRITES;
		SpriteDraw(&one, (shadow_x >> 16) - g_cam_x, (shadow_y >> 16) - g_cam_y, shadow_left, getClut(0, 243),
			shadow < 10 ? 1 : shadow < 21 ? 2 : 3);
	}
	if (show == C_OWN) OwnDraw();
	if (show == C_SWORD) GodDraw();
	if (show == C_SHIELD) ShieldDraw();
	NyoraiDraw();
	g_z = Z_SPRITES;
	ShadeDraw();
}
