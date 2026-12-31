/*
	KAZUMA.C - stage 9-2 and Kazuma, the last boss, enemy 31. The original's routines are at 0x0606EA6A (the
	stage), 0x0607E8E8 (he), 0x06080908, 0x06082BA8 and 0x06083470 (his weapons), 0x0605F4E4 and up (the spirits).

	The sword alone can not kill him: he has 768 health. But each good hit frees a spirit, and Sho takes it by
	touching it. There are six of them, each with its own colour, and they stand at the top of the screen. A new
	colour only comes after a few more hits. The more there are the more Kazuma can do: first he only rushes
	through the room, then he calls a bird of fire, and in the end a dragon. With all six Sho calls
	NYORAI (NYORAI.C), and that is the end.

	His plans have the original's numbers: below 100 it is just the animation of that number, from 1000 on
	(P_) it is something longer.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)
#define FULL		768
#define LEFT_END	0						/* of the room */
#define RIGHT_END	PX(400)
#define MIDDLE		PX(200)
#define BOTTOM		PX(225)
#define STEP_ASIDE	PX(23)					/* his pictures in the air have their middle somewhere else */
#define FLOOR_NEAR	PX(174)

/* b.state, also the animation. The arcs of his sword are the animation behind it */
enum
{
	K_STANDS, K_BRACES, K_WALKS, K_RUNS, K_STOPS, K_JUMPS, K_FALLS, K_LANDS, K_SLASH, K_SLASH_ARC,
	K_HIGH, K_HIGH_ARC, K_LOW, K_LOW_ARC, K_THROWS, K_SPINS, K_WHEEL, K_WHEEL_ARC, K_DASH, K_DASH_ARC,
	K_POUNCES, K_CALLS, K_CALLS_ARC, K_POWER, K_HURT, K_BACKS, K_BACKS2, K_DIES, K_SPIRIT, K_SPARK, K_SPARK2,
	K_EDGE, K_HOPS, K_HOPS2, K_RISES, K_BURST
};

enum
{
	P_BEGINS = 1000, P_SLASH1, P_SLASH2, P_SLASH3, P_LEAPS_UP, P_DASH, P_LEAP, P_LEAP_FAR, P_FAN, P_PARRY,
	P_POUNCE, P_RUN, P_RUN1, P_RUN2, P_RUN3, P_RUSH, P_BIRD, P_DRAGON
};

/* e->mode */
#define M_IMAGES	1						/* he leaves images behind */
#define M_GLOWS		2						/* he uses his power: nothing hurts him, and his colours change */
#define M_LEAPT		4						/* the last attack was a leap: not another one */
#define M_READY		8						/* he may use his power */
#define M_FREED		16						/* Sho has a spirit more */
#define M_CORNER	32						/* he hops off the wall */
#define M_USED		64
#define M_SAFE		128						/* after a hit */
/* e->plan = what he does, timer = ticks to wait, repeats = how often it still comes, count = his angle in the air,
   which = how many times he had enough, told = where his colours are, order = ticks he is safe,
   e->fade = 4: he is not there at all */

/* the rows of colours in the stage's file */
#define L_DARK		0						/* layer 0 */
#define L_BRIGHT	1
#define L_HIS		2						/* 4 times 16 of his: usual, and for each power. Then the same for his arcs */

/* the animations behind those of the spirits in the objects' set */
#define A_PLUME		12						/* and two kinds of bits */
#define A_DRAGON	15						/* a bit, another one, his head, a piece of him */
/* its colours */
#define CL_PLUME	6
#define CL_DRAGON	7
/* and his: himself, his arcs, */
#define CL_BURST	2
#define CL_SPIRITS	3						/* 6 of them */
#define CL_SPARKS	9

static int		spirits, have;				/* how many Sho has, and which ones (bits) */
static int		colour;						/* of the next one */
static int		enough;						/* when his health is down to this */
static int		step, wait;					/* of the rush, the bird or the dragon */
static int		plumes, dragon;				/* there was one in this tick */
static int		aim, swing;				/* of the dragon: its angle, and which way it turns */
static int		his_x, his_y;
static int		flash[3];					/* red, green, blue: more or less light on everything */

/* the bird in the background */
static int		bird, bird_step, bird_time, bird_light, bird_y, bird_x, calls, wave, dim;
static int		next_plume, next_drop;

/* the stage */
static int		blast_chance, shakes, turn_wait;
static u_short	glow[256], lamps[32], suit[16], arcs[16];
static int		glows, new_glow, new_lamps, new_suit;
static int		beat[6];

static int Abs(int n) { return n < 0 ? -n : n; }
static int Left(ENEMY *e) { return (e->b.flags & F_LEFT) != 0; }
static int Forward(ENEMY *e, int n) { return e->b.flags & F_LEFT ? -n : n; }
static int Far(ENEMY *e) { return Abs(e->b.x - g_hero.x); }
static u_short *Colours(int row) { return (u_short *)((char *)g_stage + g_stage->boss_colours) + row * 256; }

static void Face(ENEMY *e)
{
	e->b.flags &= ~F_LEFT;
	if (e->b.x >= g_hero.x) e->b.flags |= F_LEFT;
}

/* ---- the images behind him ------------------------------------------------------------------- */

#define NUM_IMAGES	8
static struct { short frame, left, angle; int x, y; } image[NUM_IMAGES];
static int image_wait;

static void NoImages(void)
{
	int i;

	for (i = 0; i < NUM_IMAGES; i++) image[i].frame = -1;
	image_wait = 0;
}

static void KeepImages(ENEMY *e)
{
	int i;

	if (image_wait) { image_wait--; return; }
	image_wait = 3;
	for (i = NUM_IMAGES - 1; i > 0; i--) image[i] = image[i - 1];
	image[0].frame = e->mode & M_IMAGES ? e->b.a.frame : -1;
	image[0].x = e->b.x;
	image[0].y = e->b.y;
	image[0].left = Left(e);
	image[0].angle = e->count;
}

/* ---- the stage --------------------------------------------------------------------------------- */

static void Take16(u_short *to, u_short *from)
{
	memcpy(to, from, 32);
	to[0] = 0;
}

/* the stage begins, the first time or again */
void KazumaStart(void)
{
	int i;

	spirits = have = colour = step = wait = plumes = dragon = aim = swing = 0;
	bird = dim = calls = wave = next_plume = next_drop = 0;
	flash[0] = flash[1] = flash[2] = 0;
	blast_chance = shakes = turn_wait = glows = 0;
	for (i = 0; i < 6; i++) beat[i] = 0;
	NoImages();
	NyoraiStart();
	if (g_stage->number != STAGE_9_2) return;
	g_stage->layer[2].priority = 2;
	g_stage->layer[2].rate_x = 256;					/* it stays in the middle of the room */
	memcpy(glow, Colours(L_DARK), sizeof(glow));
	Take16(suit, Colours(L_HIS));
	Take16(arcs, Colours(L_HIS) + 64);
	ColoursGet(g_stage->layer[1].clut + 14, lamps);
	ColoursGet(g_stage->layer[1].clut + 15, lamps + 16);
	new_glow = new_suit = 1;
}

/* one step of 32 nearer. Returns 1 when they are the same */
static int Nearer(u_short *now, u_short *there)
{
	int i, k, a, b, c, same = 1;

	for (i = 1, now++, there++; i < 256; i++, now++, there++)
	{
		if (*now == *there) continue;
		for (k = 0, c = *now; k < 15; k += 5)
		{
			a = c >> k & 31;
			b = *there >> k & 31;
			if (a < b) c += 1 << k;
			else if (a > b) c -= 1 << k;
		}
		*now = c;
		if (c != *there) same = 0;
	}
	return same;
}

/* some colours of the far wall change places: from this one on, so many */
static void Around(int first, int count)
{
	u_short last;

	first -= 224;
	last = lamps[first + count - 1];
	for (count--; count > 0; count--) lamps[first + count] = lamps[first + count - 1];
	lamps[first] = last;
}

/* explosions everywhere in the room, more and more */
static void Blasts(int clock)
{
	int n, x, y;

	if (clock % (200 - spirits * 30) >= 20) { blast_chance = Rand(); return; }
	if (StarsOf(STAR_DRAGON)) n = 30;
	else
	{
		n = (blast_chance >> 8) % 18;
		if (n < 17 - (spirits >> 1)) n = 17 - (spirits >> 1);
	}
	if (clock % n) return;
	y = (Rand() >> 4) % 200;
	x = (Rand() >> 4) % 320;
	ObjectAdd(OB_BURST, PX(x), PX(y), 0, ITEM_NONE);
	Sound(SND_FLOOR_BURNS);
	if ((shakes += 10) > 30) shakes = 30;
}

/* also while everything stands still */
void KazumaStage(void)
{
	int clock = (g_clock - 1) & 0xffff, i;

	if (!g_frozen)
	{
		if (clock & 1)
		{
			if (Nearer(glow, Colours(glows ? L_DARK : L_BRIGHT))) glows ^= 1;
			new_glow = 1;
		}
		if (turn_wait > 0) turn_wait--;
		else
		{
			turn_wait = 15;
			Around(235, 3);
			Around(238, 2);
			Around(240, 5);
			Around(245, 5);
			Around(250, 2);
			Around(252, 4);
			new_lamps = 1;
		}
		Blasts(clock);
		g_shake = shakes > 0;
		if (shakes) shakes--;
		for (i = 0; i < 6; i++) if (++beat[i] > 12) beat[i] = 0;
	}
	if (bird) wave++;
	NyoraiFade();
}

static void RowPut(int clut, u_short *from)
{
	RECT r;

	setRECT(&r, (clut & 63) * 16, clut >> 6, 256, 1);
	LoadImage(&r, (u_long *)from);
}

/* light added to everything, or taken away. 255 = all of it */
void LightDraw(int z, int red, int green, int blue)
{
	TILE	*t;
	int		way, r, g, b;

	for (way = 0; way < 2; way++, red = -red, green = -green, blue = -blue)
	{
		r = red < 0 ? 0 : red > 255 ? 255 : red;
		g = green < 0 ? 0 : green > 255 ? 255 : green;
		b = blue < 0 ? 0 : blue > 255 ? 255 : blue;
		if (!(r | g | b) || g_prim > g_prim_end) continue;
		t = (TILE *)g_prim;
		setTile(t);
		setSemiTrans(t, 1);
		setRGB0(t, r, g, b);
		setXY0(t, 0, 0);
		setWH(t, SCREEN_W, SCREEN_H);
		PutPrim(z, t);
		g_prim = (char *)(t + 1);
		AddTPage(z, getTPage(0, way ? 2 : 1, 0, 0));		/* 1 = add, 2 = take away */
	}
}

/* the six spirits at the top of the screen. n: how bright, if they are all there */
static void SpiritColours(int which, int n)
{
	u_short	*from, *now;
	int		i, k, c, v;
	SPRITES	*s = StageSet(SET_OBJECTS);
	static u_short usual[6][16], shown[6][16];		/* these must stay until they are in video memory */
	static int have_them;

	if (!have_them)
	{
		for (i = 0; i < 6; i++) ColoursGet(s->clut[i], usual[i]);
		have_them = 1;
	}
	from = usual[which];
	now = shown[which];
	now[0] = 0;
	for (i = 1; i < 16; i++)
	{
		for (k = c = 0; k < 15; k += 5)
		{
			v = ((from[i] >> k & 31) * 8 + n) >> 3;
			c |= (v > 31 ? 31 : v) << k;
		}
		now[i] = c | 0x8000;
	}
	ColoursPut(s->clut[which], now);
}

void SpiritDraw(int which, int x, int y, int there, int bright)
{
	SPRITES	*s = StageSet(SET_OBJECTS);
	ANIM	a;

	SpiritColours(which, bright);
	bzero((u_char *)&a, sizeof(a));
	a.spr = s;
	a.frame = STEPS(s)[ANIMS(s)[which * 2 + !there].first].op & 0xfff;
	g_z = Z_TEXT;
	SpriteDraw(&a, x, y, 0, s->clut[which], 0);
	g_z = Z_SPRITES;
}

/* its colours, the light, and what is at the top of the screen */
void KazumaStageDraw(void)
{
	SPRITES		*s = EnemySet(E_KAZUMA);
	int			i;

	if (new_glow) RowPut(g_stage->layer[0].clut, glow);
	if (new_lamps)
	{
		ColoursPut(g_stage->layer[1].clut + 14, lamps);
		ColoursPut(g_stage->layer[1].clut + 15, lamps + 16);
	}
	if (new_suit)
	{
		ColoursPut(s->clut[0], suit);
		ColoursPut(s->clut[1], arcs);
	}
	new_glow = new_lamps = new_suit = 0;
	LightDraw(Z_TEXT - 1, flash[0], flash[1], flash[2]);
	if (NyoraiHasSpirits()) return;
	for (i = 0; i < 6; i++) SpiritDraw(i, 56 + i * 16, 40, have >> i & 1, have >> i & 1 ? Abs(beat[i] - 6) * 14 : 0);
}

/* a layer of the stage is about to be drawn: 0 = not now */
int KazumaLayer(int n)
{
	if (NyoraiHidesStage()) return 0;
	return n != 2 || bird;
}

/* the bird: made of tiles, but its lines wave. It is half see-through once it is all there */
void BirdDraw(LAYER *l, TILEDEF *tiles, int z)
{
	u_short	*blocks = (u_short *)((char *)g_stage + l->blocks), w;
	int		left = bird_x + g_cam_x, sx, sy, tx, ty, x, y, line, from, off, used = 0, light, i, block, y0, next;
	TILEDEF	*t;
	static signed char	offs[32];
	POLY_FT4 *p;

	light = (31 - dim) * 4 + 4;						/* 16 of 31 is as bright as it gets */
	for (i = 0; i < 32; i++) offs[i] = Mul(0x20000, Sin((wave + i) * 8 + 64)) >> 16;
	for (y = -8; y < 232; y = next)
	{
		ty = (y + bird_y) >> 4;
		next = ((ty + 1) << 4) - bird_y;
		if (ty < 0 || ty >= l->blocks_h * 32) continue;
		for (tx = left >> 4, sx = -(left & 15); sx < SCREEN_W; sx += 16, tx++)
		{
			if (tx < 0 || tx >= l->blocks_w * 32) continue;
			block = ((u_char *)g_stage + l->layout)[(ty >> 5) * l->blocks_w + (tx >> 5)];
			if (block == 255) continue;
			w = blocks[block * 1024 + (ty & 31) * 32 + (tx & 31)];
			t = &tiles[w & TILE_NUM];
			if (!(w & TILE_NUM) || t->page == 255) continue;
			for (line = y; line < next; line = from)		/* as many lines as move together */
			{
				off = offs[line & 31];
				for (from = line + 1; from < next && offs[from & 31] == off; from++) ;
				if (g_prim > g_prim_end) return;
				y0 = line + bird_y & 15;
				p = (POLY_FT4 *)g_prim;
				setPolyFT4(p);
				setSemiTrans(p, 1);
				setRGB0(p, light, light, light);
				x = sx - off;
				setXY4(p, x, line + 8, x + 16, line + 8, x, from + 8, x + 16, from + 8);
				i = w & TILE_HFLIP ? 1 : 0;
				if (w & TILE_VFLIP) setUV4(p, t->u + i * 15, t->v + 15 - y0, t->u + (i ? 0 : 15), t->v + 15 - y0,
					t->u + i * 15, t->v + 15 - y0 - (from - line - 1), t->u + (i ? 0 : 15), t->v + 15 - y0 - (from - line - 1));
				else setUV4(p, t->u + i * 15, t->v + y0, t->u + (i ? 0 : 15), t->v + y0,
					t->u + i * 15, t->v + y0 + (from - line - 1), t->u + (i ? 0 : 15), t->v + y0 + (from - line - 1));
				p->tpage = getTPage(1, 1, 320 + 128 * (t->page >> 1), (t->page & 1) << 8);
				p->clut = l->clut;
				PutPrim(z, p);
				g_prim = (char *)(p + 1);
			}
		}
	}
}

/* ---- the spirits, and what else flies around ---------------------------------------------------------- */

/* he has less health. When it is enough he may use his power, and most times there is a new colour */
static void Enough(ENEMY *e)
{
	static u_char	hits[3] = { 4, 6, 8 }, comes[12] = { 1, 1, 1, 0, 1, 0, 1, 1, 0, 0x4b, 0x41, 0x5a };

	if (e->b.health > enough) return;
	if (!(e->mode & M_FREED) && comes[e->which]) return;		/* Sho has not taken the last one */
	e->which++;
	e->mode &= ~M_FREED;
	enough = e->b.health - (e->which == 3 || e->which == 5 ? 1 : hits[g_level]);
	e->mode |= M_READY;
	if (comes[e->which]) colour = spirits;
}

static ENEMY *Him(void)
{
	int i;

	for (i = 0; i < NUM_ENEMIES; i++) if (g_enemy[i].kind == E_KAZUMA) return &g_enemy[i];
	return 0;
}

/* he uses his power: the spirits that nobody took go back to him */
static void SpiritsReturn(void)
{
	int i;

	flash[0] = flash[1] = flash[2] = 0;
	for (i = 0; i < NUM_OBJECTS; i++) if (g_object[i].kind == OB_SPIRIT && !g_object[i].v[0]) g_object[i].v[0] = 2;
}

void SpiritLight(int which)						/* -1 = none */
{
	static signed char	light[3][6] = { { 80, 80, 80, -80, 80, -80 }, { 80, -80, 80, -80, -80, 80 }, { 80, 80, -80, 80, -80, -80 } };
	int				i;

	for (i = 0; i < 3; i++) flash[i] = which < 0 ? 0 : light[i][which];
}

/* Sho looks at him */
void KazumaFaced(void)
{
	g_hero.flags &= ~F_LEFT;
	if (g_hero.x >= his_x) g_hero.flags |= F_LEFT;
}

static void SpiritTick(OBJECT *o)
{
	BODY	*b = &o->b;
	HERO	*h = &g_hero;
	int		a, bit = 1 << o->way;
	ENEMY	*e;

	if (b->flags & F_NEW)
	{
		AnimStart(&b->a, EnemySet(E_KAZUMA), K_SPIRIT);
		b->flags &= ~F_NEW;
		o->timer = 150;
		o->v[0] = 0;
	}
	if (spirits == 6) { o->kind = 0; return; }
	o->timer--;
	switch (o->v[0])
	{
	case 0:
		if (o->timer <= 0) { o->kind = 0; return; }
		if (!HitTest(b, BOX_BODY, h, BOX_BODY)) break;
		Sound(SND_ITEM);
		if (!(have & bit))
		{
			spirits++;
			have |= bit;
			if ((e = Him())) { e->mode |= M_FREED; Enough(e); }
			if (spirits == 6)
			{
				o->kind = 0;
				g_stage->layer[2].priority = 2;
				bird = 0;
				EffectsEnd();
				MusicStop();
				KazumaFaced();
				MagicNyorai();
			}
		}
		SpiritLight(o->way);
		o->timer = 15;
		o->v[0] = 1;
		break;
	case 1:												/* taken: the light flashes in its colour */
		if (o->timer <= 0) { SpiritLight(-1); o->kind = 0; return; }
		SpiritLight(o->timer & 1 ? -1 : o->way);
		b->y -= 0x18000;
		break;
	case 2:
		a = AimAt((his_x >> 16) - (b->x >> 16), ((his_y - PX(50)) >> 16) - (b->y >> 16));
		b->x += Mul(PX(6), Cos(a));
		b->y -= Mul(PX(6), Sin(a));
		if (Abs(b->x - his_x) < PX(32) && Abs(b->y - his_y + PX(50)) < PX(40)) { o->kind = 0; return; }
		break;
	}
	if (o->kind) AnimTick(&b->a);
}

/* The first time. They do this even while everything stands still */
static void Appears(OBJECT *o)
{
	BODY *b = &o->b;

	b->flags &= ~F_NEW;
	switch (o->kind)
	{
	case OB_BURST:									/* v0 = how big */
		AnimStart(&b->a, EnemySet(E_KAZUMA), K_BURST);
		o->v[0] = Rand() >> 3 & 0xffff;
		if (o->v[0] < 0x8000) o->v[0] = 0x8000;
		o->timer = 10;
		break;
	case OB_BIRD_BIT:								/* v0 = its angle, v1 = how it turns back */
		AnimStart(&b->a, StageSet(SET_OBJECTS), A_PLUME + o->way);
		b->vx = b->flags & F_LEFT ? -0x18000 : 0x18000;
		o->v[1] = (Rand() >> 8 & 0x7ff) + 0xc00;
		break;
	case OB_DRAGON_BIT:								/* v0 = its angle */
		AnimStart(&b->a, StageSet(SET_OBJECTS), A_DRAGON + o->way);
		o->timer = 26;
		break;
	}
}

void KazumaObject(OBJECT *o)
{
	BODY	*b = &o->b;
	int		left = b->flags & F_LEFT;

	if (o->kind == OB_SPIRIT) { SpiritTick(o); return; }
	if (b->flags & F_NEW) Appears(o);
	switch (o->kind)
	{
	case OB_BURST:
		if (b->a.ended) o->kind = 0;
		break;
	case OB_BIRD_BIT:
		b->y -= PX(2);
		b->x += b->vx;
		if (left) { if ((b->vx += o->v[1]) > PX(1)) b->vx = PX(1); }
		else if ((b->vx -= o->v[1]) < -PX(1)) b->vx = -PX(1);
		if (o->way == 1) o->v[0] += left ? -3 : 3;
		if (b->y < g_view_y) o->kind = 0;
		break;
	case OB_DRAGON_BIT:
		b->x += b->vx;
		b->y -= b->vy;
		o->v[0] += 3;
		if (!o->timer) o->kind = 0; else o->timer--;
		break;
	}
	if (o->kind) AnimTick(&b->a);
}

void KazumaObjectDraw(OBJECT *o, SPRITES *s)
{
	BODY	*b = &o->b;
	SPRITES	*his = EnemySet(E_KAZUMA);
	int		x = (b->x >> 16) - g_cam_x, y = (b->y >> 16) - g_cam_y, size;

	switch (o->kind)
	{
	case OB_SPIRIT:
		if (!o->v[0] && o->timer < 45 && (g_clock & 1)) break;		/* soon it is gone */
		g_z = Z_ITEMS;
		SpriteDraw(&b->a, x, y, 0, his->clut[CL_SPIRITS + o->way], 0);
		break;
	case OB_BURST:									/* these are places on the screen */
		size = o->v[0] >> 4;
		SpriteFree(&b->a, b->x >> 16, (b->y >> 16) + 8, 0, size, size, 0, his->clut[CL_BURST],
			NyoraiComes() ? 3 - o->timer / 3 : b->a.flags & 3);
		break;
	case OB_BIRD_BIT:
		g_z = Z_DOOR;
		SpriteFree(&b->a, x, y, (b->flags & F_LEFT) != 0, ONE, ONE, -o->v[0], s->clut[CL_PLUME], 1);
		break;
	case OB_DRAGON_BIT:
		g_z = Z_DOOR;
		SpriteFree(&b->a, x, y, 0, ONE, ONE, -o->v[0], s->clut[CL_DRAGON], o->timer > 13 ? 1 : o->timer > 8 ? 2 : 3);
		break;
	}
	g_z = Z_SPRITES;
}

/* While NYORAI comes the explosions fade and the feathers are gone. The rest stays until he strikes */
void KazumaWait(void)
{
	static int	ticks;
	OBJECT		*o = g_object;
	int			i;

	for (i = 0; i < NUM_OBJECTS; i++, o++)
		if ((o->b.flags & F_NEW) && (o->kind == OB_BURST || o->kind == OB_BIRD_BIT || o->kind == OB_DRAGON_BIT)) Appears(o);
		else if (o->kind == OB_SPIRIT && spirits == 6) o->kind = 0;		/* another one that is still there */
	if (!NyoraiComes()) { ticks = 0; return; }
	if (++ticks == 8) StarsGone(STAR_PLUME);
	for (i = 0; i < NUM_OBJECTS; i++) if (g_object[i].kind == OB_BURST && --g_object[i].timer <= 0) g_object[i].kind = 0;
}

/* ---- the bird's feathers --------------------------------------------------------------------------------- */
/* They swing like a pendulum on their way down. s->angle: 256 times the usual, over = its speed,
   b.state = 1: it swings back, fire = 1: only a small one, it hurts nobody.
   b.x, b.y is what it hangs from, b.old_x, b.old_y where it is */

#define ROPE		PX(320)

void PlumeTick(STAR *s)
{
	static u_char	begin[5] = { 64, 48, 96, 80, 32 };
	BODY			*b = &s->b;
	HERO			*h = &g_hero;
	int				x, y, a, part;

	plumes = 1;
	if (b->flags & F_NEW)
	{
		AnimStart(&b->a, StageSet(SET_OBJECTS), A_PLUME);
		b->flags &= ~F_NEW;
		s->angle = 0x4000;
		if (s->fire)
		{
			s->angle = begin[next_plume];
			if (++next_plume > 4) next_plume = 0;
		}
		s->over = 0;
	}
	b->y += 0x7000;
	x = b->x;
	y = b->y;
	a = s->angle >> 8;
	if (!s->fire)
	{
		part = s->angle & 255;
		b->x = Mul(ROPE, Cos(a));
		b->x += Mul(Mul(ROPE, Cos(a + 1)) - b->x, part << 8) + x;
		b->y = Mul(ROPE, Sin(a));
		b->y += Mul(Mul(ROPE, Sin(a + 1)) - b->y, part << 8) + y - ROPE;
		s->angle = (short)(s->angle + s->over);
		if (b->state)
		{
			if ((s->over -= 12) < -0x120) s->over = -0x120;
			if (s->angle <= 0x2800) b->state = 0;
		}
		else
		{
			if ((s->over += 12) > 0x120) s->over = 0x120;
			if (s->angle >= 0x5800) b->state = 1;
		}
		if (HitTest(h, BOX_WEAPON, b, BOX_WEAPON)) Sound(SND_CLANK);
		else if (!(h->flags & F_HURT) && !h->safe && !(h->signs & (SIGN_AUTO | SIGN_FROZEN)) && (HitTest(h, BOX_WEAK, b, BOX_WEAPON) || HitTest(h, BOX_BODY, b, BOX_WEAPON)))
		{
			Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
			WeaponHurts(2, g_hit_x, 0);
		}
		if (b->y >= BOTTOM + PX(20)) { s->used = 0; return; }
	}
	else
	{
		b->x = x + Mul(PX(20), Cos(a));
		b->y = y - PX(20) + Mul(PX(20), Sin(a));
		s->angle = (short)(s->angle + s->over);
		if (b->state)
		{
			if ((s->over -= 2) < -0x100) s->over = -0x100;
			if ((s->angle & 0xffff) <= 1) b->state = 0;	/* it nearly always misses it, and goes round */
		}
		else
		{
			if ((s->over += 2) > 0x100) s->over = 0x100;
			if ((s->angle & 0xffff) >= 0x7fff) b->state = 1;
		}
		if (b->y >= PX(144)) { s->used = 0; return; }
	}
	b->old_x = b->x;
	b->old_y = b->y;
	b->x = x;
	b->y = y;
	AnimTick(&b->a);
}

/* ---- the dragon ------------------------------------------------------------------------------------------------ */
/* Its head flies ahead and remembers where it was, and the 32 pieces of its body follow, each four ticks
   behind the one before. s->fire = 1: the head. b.state = what the head does, or which piece this is.
   over = ticks until it can hurt again, b.air = its age */

#define TRAIL		140
static struct { int x, y; short angle, left; } trail[TRAIL];
static int		trail_from, trail_count, pieces;

static int Outside(BODY *b)
{
	return b->y >= BOTTOM + PX(120) || b->y <= -PX(120) || b->x >= RIGHT_END + PX(120) || b->x <= LEFT_END - PX(120);
}

static void DragonGrows(void)
{
	STAR *s;

	if (trail_count >= TRAIL || !trail_count || (trail_count & 3) || trail_count / 4 > 32) return;
	s = (STAR *)StarThrow(STAR_DRAGON, trail[trail_from].x, trail[trail_from].y, trail[trail_from].angle, 0);
	if (!s) return;
	pieces++;
	s->b.flags |= trail[trail_from].left;
	s->b.state = trail_count / 4;
}

/* he goes up in smoke while the dragon is there */
static void HeFades(void)
{
	ENEMY *e = Him();

	if (--wait > 0) return;
	wait = 5;
	if (!e) return;
	if (e->fade < 4) e->fade++;
	if (e->fade == 4) wait = 10000;
}

static void DragonFlies(STAR *s)
{
	BODY	*b = &s->b;
	HERO	*h = &g_hero;
	int		left = b->flags & F_LEFT;

	switch (b->state)
	{
	case 0:											/* out of the room */
		if (left) { if (b->x > LEFT_END - PX(100)) b->x -= 0x4cc00; }
		else if (b->x < RIGHT_END + PX(100)) b->x += 0x4cc00;
		if (trail_count < TRAIL) DragonGrows();
		else if (left ? b->x <= LEFT_END - PX(100) : b->x >= RIGHT_END + PX(100)) b->state++;
		break;
	case 1: case 4: case 7:							/* in again, from the side where Sho is not */
		HeFades();
		DragonGrows();
		b->flags &= ~F_LEFT;
		b->x = LEFT_END - PX(60);
		if (h->x < MIDDLE) { b->flags |= F_LEFT; b->x = RIGHT_END + PX(60); }
		b->y = PX(100);
		aim = AimAt((h->x >> 16) - (b->x >> 16), ((h->y + PX(32)) >> 16) - (b->y >> 16));
		if (aim < 64 || aim > 242) aim = 242;
		else if (aim < 142) aim = 142;
		if (Abs(aim - 192) < 50) aim = aim >= 192 ? 242 : 142;
		s->angle = aim;
		swing = b->flags & F_LEFT ? -1 : 1;
		b->state++;
		break;
	case 2: case 5: case 8:							/* through the room, up and down */
		HeFades();
		DragonGrows();
		if (g_clock % 40 == 0) Sound(SND_CHAIN);
		s->angle += swing * 2;
		if (g_clock % 5) s->angle += swing;
		if (swing > 0) { if (s->angle >= aim + 52) swing = -1; }
		else if (s->angle <= aim - 52) swing = 1;
		b->x += Mul(0x4cc00, Cos(s->angle));
		b->y -= Mul(0x4cc00, Sin(s->angle));
		if (b->y > BOTTOM + PX(120) || b->y < -PX(120) || b->x > RIGHT_END + PX(120) || b->x < LEFT_END - PX(120)) b->state++;
		break;
	case 3: case 6: case 9:							/* until all of it is outside */
		if (pieces) break;
		trail_count = trail_from = 0;
		if (b->state == 9) { s->used = 0; return; }
		b->state++;
		break;
	}
}

/* a bit of fire falls off */
static void DragonBit(BODY *b, int angle)
{
	OBJECT	*o;
	int		x = b->x + (Rand() >> 8 & 0x1fffff), y = b->y + PX(16) - (Rand() >> 8 & 0x1fffff);
	int		vx = -Mul(0x39900, Cos(angle)), vy = Mul(0x39900, Sin(angle));

	o = ObjectAdd(OB_DRAGON_BIT, x, y, Rand() >> 8 & 1, ITEM_NONE);
	if (!o) return;
	o->b.vx = vx;
	o->b.vy = vy;
}

/* any part of it hurts: 24 pixels around its middle */
static void DragonHurts(STAR *s)
{
	HERO	*h = &g_hero;
	BOX		*k;
	int		n, a[4], r[4];

	if (!s->fire && s->b.state / 9 >= 3) return;				/* the tail is only smoke */
	if (h->y <= 0) return;
	if ((h->flags & F_HURT) || h->safe || s->over || h->a.frame < 0)
	{
		if (s->over) s->over--;
		return;
	}
	a[0] = s->b.x - PX(24);
	a[1] = s->b.y - PX(24);
	a[2] = s->b.x + PX(24);
	a[3] = s->b.y + PX(24);
	k = BOXES(h->a.spr, h->a.frame);
	for (n = FRAMES(h->a.spr)[h->a.frame].boxes; n > 0; n--, k++)
	{
		if (k->kind != BOX_BODY && k->kind != BOX_WEAK) continue;
		r[0] = h->x + PX(h->flags & F_LEFT ? -k->x1 : k->x0);
		r[2] = h->x + PX(h->flags & F_LEFT ? -k->x0 : k->x1);
		r[1] = h->y + PX(k->y0);
		r[3] = h->y + PX(k->y1);
		if (!AreasTouch(r, a)) continue;
		HeroHurt(2, h->flags & F_LEFT ? h->x - 1 : h->x, 0);		/* he does not turn around */
		s->over = 20;
		return;
	}
}

void DragonTick(STAR *s)
{
	BODY	*b = &s->b;
	int		n;

	dragon = 1;
	if (b->flags & F_NEW)
	{
		AnimStart(&b->a, StageSet(SET_OBJECTS), s->fire ? A_DRAGON + 2 : A_DRAGON + 3);
		b->flags &= ~F_NEW;
		if (s->fire) b->state = 0;
		s->over = b->air = 0;
	}
	b->air++;
	if (s->fire)
	{
		DragonFlies(s);
		if (!s->used) return;
		n = (trail_from + trail_count) % TRAIL;
		trail[n].x = b->x;
		trail[n].y = b->y;
		trail[n].angle = s->angle;
		trail[n].left = b->flags & F_LEFT;
		trail_count++;
		if (n == trail_from && trail_count > 1)			/* the oldest place is forgotten */
		{
			trail_count--;
			if (++trail_from >= TRAIL) trail_from = 0;
		}
	}
	else
	{
		n = trail_count;
		if (!b->state && --n < 0) n = 0;
		n = (short)(trail_from + n - b->state * 4);
		if (n >= TRAIL) n -= TRAIL;
		if (n < 0) n = 0;
		b->x = trail[n].x;
		b->y = trail[n].y;
		s->angle = trail[n].angle;
		b->flags = (b->flags & ~F_LEFT) | trail[n].left;
		if ((Rand() >> 7 & 255) == 255 && b->state / 9 < 3) DragonBit(b, s->angle);
		if (Outside(b))
		{
			pieces--;
			s->used = 0;
			return;
		}
	}
	DragonHurts(s);
	AnimTick(&b->a);
}

/* the blade of light that he throws. It flies like a shuriken: StarsTick */
void EdgeStart(STAR *s)
{
	AnimStart(&s->b.a, EnemySet(E_KAZUMA), K_EDGE);
	s->b.flags &= ~F_NEW;
	s->angle = 0;
}

void KazumaStarDraw(STAR *s, int x, int y)
{
	SPRITES	*set = StageSet(SET_OBJECTS);
	BODY	*b = &s->b;
	int		thin = b->state / 9, left = (b->flags & F_LEFT) != 0;

	if (!b->a.spr || (b->flags & F_NEW)) return;
	if (s->kind == STAR_EDGE)
	{
		SpriteFree(&b->a, x, y, 0, ONE, ONE, -s->angle, b->a.spr->clut[0], 0);
		return;
	}
	g_z = Z_NEAR;
	if (s->kind == STAR_PLUME)
	{
		x = (b->old_x >> 16) - g_cam_x;
		y = (b->old_y >> 16) - g_cam_y;
		if (s->fire) SpriteFree(&b->a, x, y, 0, ONE * 3 / 8, ONE * 3 / 8, (s->angle >> 8) + 192 & 255, set->clut[CL_PLUME], b->old_y >= PX(128) ? 3 : 2);
		else SpriteFree(&b->a, x, y, 0, ONE, ONE, (s->angle >> 8) + 192 & 255, set->clut[CL_PLUME], b->a.flags & 3);
	}
	else
	{
		if (s->fire) thin = 0;
		if (b->air <= 48)							/* at first it is hardly there */
		{
			if (s->fire || 3 - b->air / 16 >= thin) thin = 3 - b->air / 16;
		}
		if (thin > 3) thin = 3;
		if (s->fire) g_z = Z_NEAR + 1;
		SpriteFree(&b->a, x, y, !left, ONE, ONE, -(left ? s->angle - 128 : s->angle) & 255, set->clut[CL_DRAGON], thin);
	}
	g_z = Z_SPRITES;
}

/* ---- his plans ----------------------------------------------------------------------------------------------- */

static void Do(ENEMY *e, int plan)
{
	BODY	*b = &e->b;
	int		d, left = Left(e);

	switch (plan)
	{
	case K_STANDS:
		b->state = e->plan = K_STANDS;
		e->timer = 5;
		return;
	case K_SLASH:
		Sound(SND_KAZUMA_SLASH);
	case K_THROWS:
		e->mode &= ~M_USED;
		Face(e);
		b->state = e->plan = plan;
		e->repeats = (Rand() >> 6 & 0x7fff) % 5 + 1;
		return;
	case K_WHEEL:
		e->mode &= ~M_USED;
		b->state = e->plan = plan;
		e->count = 0;
		return;
	case K_POWER:
		if (b->health <= 0) { Do(e, K_STANDS); return; }
		b->state = e->plan = plan;
		SpiritsReturn();
		return;
	case K_DIES:
		b->vx = b->vy = 0;
		b->state = e->plan = plan;
		return;
	case K_HOPS:									/* back from him, or off the wall over him */
		Face(e);
		left = Left(e);
		b->state = e->plan = plan;
		d = Abs(b->x - (left ? RIGHT_END : LEFT_END));
		if (d < PX(120))
		{
			b->x += left ? STEP_ASIDE : -STEP_ASIDE;
			b->vx = left ? -0x39900 : 0x39900;
			b->vy = 0xf8000;
			e->mode |= M_CORNER;
		}
		else
		{
			b->vx = left ? 0x69880 : -0x69880;
			b->vy = 0x39900;
		}
		Sound(SND_ENEMY_JUMP);
		b->flags |= F_AIR;
		return;
	case P_BEGINS:
		e->mode &= ~M_USED;
		Do(e, K_STANDS);
		e->plan = plan;
		e->timer = 50;
		return;
	case P_SLASH1: case P_SLASH2: case P_SLASH3: case P_LEAPS_UP:
		e->mode &= ~M_USED;
		Sound(SND_KAZUMA_SLASH);
		Face(e);
		b->state = plan == P_SLASH1 ? K_HIGH : plan == P_SLASH2 ? K_LOW : plan == P_SLASH3 ? K_SLASH : K_JUMPS;
		e->plan = plan;
		return;
	case P_DASH:
		e->mode &= ~M_USED;
		b->state = K_BRACES;
		e->plan = plan;
		return;
	case P_LEAP: case P_LEAP_FAR:
		e->mode = (e->mode & ~M_USED) | M_LEAPT;
		Sound(SND_KAZUMA_SLASH);
		b->state = K_JUMPS;
		e->plan = plan;
		return;
	case P_FAN: case P_POUNCE:
		e->mode &= ~M_USED;
		b->state = K_JUMPS;
		e->plan = plan;
		return;
	case P_PARRY:
		b->state = K_LOW;
		e->plan = plan;
		b->flags |= F_ATTACK;
		return;
	case P_RUN: case P_RUN1: case P_RUN2: case P_RUN3:
		e->mode &= ~M_USED;
		if (plan != P_RUN) e->mode |= M_LEAPT;
		b->state = K_RUNS;
		e->plan = plan;
		return;
	case P_RUSH: case P_BIRD: case P_DRAGON:		/* into the middle of the room first */
		d = MIDDLE - b->x;
		if (Abs(d) > PX(80))
		{
			if (d > 0) b->flags &= ~F_LEFT; else b->flags |= F_LEFT;
		}
		b->state = K_JUMPS;
		e->plan = plan;
		step = 0;
		return;
	}
	b->state = e->plan = plan;
}

/* is there room behind him, and in front of him? */
static int RoomBehind(ENEMY *e) { return Abs(e->b.x - (Left(e) ? RIGHT_END : LEFT_END)) >= PX(120); }
static int RoomAhead(ENEMY *e) { return Abs(e->b.x - (Left(e) ? LEFT_END : RIGHT_END)) >= PX(120); }

/* can he use his power now? */
static int HasPower(ENEMY *e) { return e->b.health > 0 && !plumes && !(e->mode & M_USED); }

/* what each plan needs, and what he does instead */
#define NEEDS_NOTHING	0
#define NEEDS_POWER		1
#define NEEDS_ROOM		2
#define NEEDS_NO_LEAP	3
typedef struct { signed char above; u_char needs; short plan, other; } CHOICE;	/* above: of 100 */

static int Pick(ENEMY *e, CHOICE *c, int n)
{
	int ok;

	while (n <= c->above) c++;
	ok = c->needs == NEEDS_POWER ? HasPower(e) : c->needs == NEEDS_ROOM ? RoomAhead(e) : c->needs == NEEDS_NO_LEAP ? !(e->mode & M_LEAPT) : 1;
	return ok ? c->plan : c->other;
}

/* what next? It depends on how far away the hero is */
static int Choose(ENEMY *e)
{
	static CHOICE at60[7] =
	{
		{ 86, NEEDS_POWER, K_POWER, K_SLASH }, { 70, NEEDS_ROOM, P_DASH, K_SLASH }, { 56, NEEDS_NO_LEAP, P_LEAP, K_SLASH },
		{ 42, NEEDS_NO_LEAP, P_LEAP_FAR, P_LEAPS_UP }, { 28, 0, P_FAN, 0 }, { 15, 0, K_SLASH, 0 }, { -1, 0, P_LEAPS_UP, 0 }
	};
	static CHOICE at80[6] =
	{
		{ 86, NEEDS_POWER, K_POWER, P_FAN }, { 67, 0, P_FAN, 0 }, { 50, NEEDS_NO_LEAP, P_LEAP, P_LEAPS_UP },
		{ 33, NEEDS_NO_LEAP, P_LEAP_FAR, P_LEAPS_UP }, { 16, 0, P_LEAPS_UP, 0 }, { -1, NEEDS_ROOM, P_DASH, P_LEAPS_UP }
	};
	static CHOICE at120[8] =
	{
		{ 88, 0, P_LEAPS_UP, 0 }, { 76, NEEDS_ROOM, P_DASH, P_LEAPS_UP }, { 63, 0, K_THROWS, 0 }, { 51, 0, P_FAN, 0 },
		{ 38, 0, K_WALKS, 0 }, { 26, NEEDS_NO_LEAP, P_LEAP, P_LEAPS_UP }, { 19, NEEDS_POWER, K_POWER, K_WALKS },
		{ -1, NEEDS_NO_LEAP, P_LEAP_FAR, K_WALKS }
	};
	static CHOICE at160[9] =
	{
		{ 89, 0, K_THROWS, 0 }, { 78, 0, P_FAN, 0 }, { 67, 0, P_LEAPS_UP, 0 }, { 56, 0, P_POUNCE, 0 }, { 45, 0, K_WALKS, 0 },
		{ 34, NEEDS_NO_LEAP, P_LEAP, P_POUNCE }, { 23, 0, P_RUN, 0 }, { 15, NEEDS_POWER, K_POWER, P_RUN },
		{ -1, NEEDS_NO_LEAP, P_LEAP_FAR, P_POUNCE }
	};
	static CHOICE at240[11] =
	{
		{ 91, 0, K_THROWS, 0 }, { 82, 0, P_FAN, 0 }, { 75, NEEDS_POWER, K_POWER, P_LEAPS_UP }, { 64, 0, P_LEAPS_UP, 0 },
		{ 55, 0, P_POUNCE, 0 }, { 46, 0, P_RUN1, 0 }, { 37, 0, P_RUN2, 0 }, { 28, 0, P_RUN3, 0 },
		{ 19, NEEDS_NO_LEAP, P_LEAP, P_POUNCE }, { 9, 0, P_RUN, 0 }, { -1, NEEDS_NO_LEAP, P_LEAP_FAR, P_LEAPS_UP }
	};
	static CHOICE further[9] =
	{
		{ 89, 0, K_THROWS, 0 }, { 78, 0, P_FAN, 0 }, { 67, 0, P_RUN, 0 }, { 56, 0, P_RUN1, 0 }, { 45, 0, P_RUN2, 0 },
		{ 34, 0, P_RUN3, 0 }, { 23, NEEDS_NO_LEAP, P_LEAP, K_THROWS }, { 14, NEEDS_POWER, K_POWER, P_FAN },
		{ -1, NEEDS_NO_LEAP, P_LEAP_FAR, K_THROWS }
	};
	int n, d, plan;

	Face(e);
	n = (Rand() >> 4) % 101;
	d = Far(e);
	if (d < PX(32)) plan = RoomBehind(e) ? K_BACKS : P_LEAP_FAR;
	else if ((e->mode & M_READY) && HasPower(e))
	{
		e->mode &= ~M_READY;
		plan = K_POWER;
	}
	else plan = Pick(e, d < PX(60) ? at60 : d < PX(80) ? at80 : d < PX(120) ? at120 : d < PX(160) ? at160 : d < PX(240) ? at240 : further, n);
	e->mode &= ~M_LEAPT;
	return plan;
}

/* Does the hero do something that he must do something about? 1 = and he does */
static int Reacts(ENEMY *e)
{
	BODY	*b = &e->b;
	HERO	*h = &g_hero;
	int		d = Far(e), n;

	if (h->flags & F_AIR)
	{
		if (d < PX(60) && Abs(b->y - h->y) < PX(80)) { b->vx = 0; Do(e, K_HIGH); return 1; }
		if (Abs(b->y - h->y) > PX(140) && HeroSlash() != 3 && h->state != 6)
		{
			Face(e);
			b->vx = 0;
			Do(e, P_LEAPS_UP);
			return 1;
		}
	}
	n = Forward(e, PX(128));
	if (StarAhead(b->x + n, b->y - PX(64), b->x + (n >> 8), b->y)) { b->vx = 0; Do(e, P_PARRY); return 1; }
	if (d < PX(87) && (HeroSlash() != 6 || h->state == 6))
	{
		if ((h->state == 6 || HeroSlash() == 3) && (g_clock & 1)) { b->vx = 0; Do(e, P_DASH); }
		else Do(e, K_HOPS);
		return 1;
	}
	if (h->state == 59 && d > PX(80) && d < PX(160))
	{
		b->vx = 0;
		Face(e);
		Do(e, P_POUNCE);
	}
	return 0;
}

/* the sign in the animation: now he jumps. 1 = just now. Once he is slower the next picture has another middle */
static int Now(ENEMY *e, int then)
{
	if ((e->b.a.flags & 3) != 1) return 0;
	e->b.a.flags = (e->b.a.flags & ~3) | then;
	return 1;
}

static void TurnsInAir(ENEMY *e) { e->count += Left(e) ? 18 : -18; }

/* back to a picture that stands upright */
static void Upright(ENEMY *e, int state)
{
	e->count = 0;
	e->b.vx = 0;
	e->b.x -= Forward(e, STEP_ASIDE);
	if (state >= 0) e->b.state = state;
}

static void TurnsOver(ENEMY *e, int state)
{
	e->b.x += Forward(e, STEP_ASIDE);
	e->b.state = state;
}

/* the first jump of the rush, the bird and the dragon: into the middle. lands = ticks he waits there */
static void ToTheMiddle(ENEMY *e, int lands)
{
	BODY	*b = &e->b;
	int		d;

	switch (step)
	{
	case 0:
		if (!Now(e, 0)) return;
		d = MIDDLE - b->x;
		step = Abs(d) > PX(80) ? 1 : 2;
		b->vy = step == 1 ? 0xd0000 : 0x4cc00;
		b->vx = d / (step == 1 ? 58 : 22);
		Sound(SND_ENEMY_JUMP);
		return;
	case 1:
		if (b->state != K_SPINS)
		{
			if (b->vy < 0x40000) TurnsOver(e, K_SPINS);
			return;
		}
		TurnsInAir(e);
		if (b->flags & F_AIR) return;
		Upright(e, K_LANDS);
		break;
	case 2:
		if (b->flags & F_AIR) return;
		b->vx = 0;
		b->state = K_LANDS;
		break;
	}
	if (lands) e->timer = lands;
	step = 3;
}

/* after his power */
static void Tired(ENEMY *e, int next)
{
	e->mode &= ~M_GLOWS;
	e->way &= ~0x4000;
	Do(e, next);
}

/* he rushes through the room three times, a wheel with a sword */
static void Rush(ENEMY *e)
{
	BODY	*b = &e->b;

	if (step < 3) { ToTheMiddle(e, 8); return; }
	switch (step)
	{
	case 3:
		if (!b->a.ended || --e->timer > 0) return;
		Face(e);
		b->state = K_JUMPS;
		b->vy = 0x39900;
		step++;
		Sound(SND_ENEMY_JUMP);
		Sound(SND_KAZUMA_RUSH);
		return;
	case 4: case 6: case 8:
		if (b->state == K_WHEEL) TurnsInAir(e);
		b->vx = Forward(e, PX(6));
		if (b->vy < PX(1))
		{
			if (b->state == K_JUMPS)
			{
				b->x += Forward(e, STEP_ASIDE);
				b->y -= PX(43);
			}
			b->state = K_WHEEL;
		}
		if (b->vy < 0x6f00) b->vy = 0x6f00;				/* he does not fall */
		if (Left(e) ? b->x > LEFT_END + PX(24) : b->x < RIGHT_END - PX(24)) return;
		b->x = Left(e) ? LEFT_END + PX(24) : RIGHT_END - PX(24);
		Upright(e, K_FALLS);
		b->vy = 0;
		b->y += PX(43);
		step++;
		e->timer = 17;
		return;
	case 5: case 7: case 9:
		if (b->flags & F_AIR) return;
		if (b->state != K_STANDS)
		{
			b->state = K_LANDS;
			if (b->a.ended) { b->state = K_STANDS; b->flags ^= F_LEFT; }
			return;
		}
		if (--e->timer > 0) return;
		if (++step >= 9) return;
		b->state = K_JUMPS;
		b->vy = 0x39900;
		Sound(SND_ENEMY_JUMP);
		Sound(SND_KAZUMA_RUSH);
		return;
	case 10:
		e->fade = 0;
		e->mode &= ~M_IMAGES;
		Tired(e, K_STANDS);
		return;
	}
}

/* the wings beat: which of its three pictures, and for how long */
static u_char beats[4] = { 0, 1, 2, 1 }, beat_time[4] = { 10, 12, 14, 8 };

static void BirdPicture(void)
{
	static short x[3] = { -40, 472, -40 }, y[3] = { 320, 326, 834 };

	bird_x = x[beats[bird_step]];
	bird_y = y[beats[bird_step]];
}

static int BirdBeats(void)
{
	if (--bird_time > 0) { BirdPicture(); return 0; }
	bird_step = (bird_step + 1) & 3;
	bird_time = beat_time[bird_step];
	BirdPicture();
	return beats[bird_step] == 2;
}

/* small feathers fall */
static void SmallPlumes(ENEMY *e)
{
	static signed char	x[6] = { -70, 60, -80, 65, 90, -75 };
	STAR				*s;

	if (BirdBeats()) Sound(SND_WINGS);
	if (step >= 13 || g_clock % 25) return;
	s = (STAR *)StarThrow(STAR_PLUME, e->b.x + PX(x[next_drop]), e->b.y - PX(70), 0, 0);
	if (++next_drop > 5) next_drop = 0;
	if (!s) return;
	s->fire = 1;
	s->b.state = Rand() >> 8 & 1;
}

/* and one big one, which swings through the room. 1 = it is on its way */
static int BigPlume(ENEMY *e)
{
	BODY *b;

	if (BirdBeats())
	{
		b = StarThrow(STAR_PLUME, MIDDLE, e->b.y - PX(100), 0, 0);
		if (b) b->state = step != 7 && step != 11;
		calls--;
		Sound(SND_WINGS);
	}
	return calls <= 0;
}

/* he comes apart into little lights, and they become the bird */
static void Lights(ENEMY *e)
{
	int		way = (g_clock & 1) + 1, d = PX((Rand() >> 8 & 15) + 28);
	OBJECT	*o = ObjectAdd(OB_BIRD_BIT, e->b.x + Forward(e, d), e->b.y - PX(20), way, ITEM_NONE);

	if (o) o->b.flags |= e->b.flags & F_LEFT;
}

static void Bird(ENEMY *e)
{
	BODY *b = &e->b;

	if (step < 3)
	{
		if (!step && (b->a.flags & 3) == 1) wait = 5;
		ToTheMiddle(e, 0);
		return;
	}
	switch (step)
	{
	case 3:
		if (!b->a.ended) return;
		b->state = K_BRACES;
		e->mode &= ~M_IMAGES;
		step++;
		return;
	case 4:
		if (!b->a.ended) return;
		b->state = K_CALLS;
		step++;
		e->timer = 62;
		return;
	case 5:
		if (b->a.step > 7 && b->a.step < 12) { Lights(e); Lights(e); }
		if (b->a.ended && --wait <= 0)
		{
			wait = 5;
			if (e->fade < 4) e->fade++;
			if (e->fade == 4) { wait = 20; e->timer += 4; }
		}
		if (e->timer) e->timer--;
		if (e->timer <= 0 && e->fade == 4)
		{
			dim = 31;
			bird = 1;
			g_stage->layer[2].priority = 4;
			e->timer = 4;
			bird_step = 0;
			bird_time = beat_time[0];
			wait = 125;
			step++;
		}
		if (e->fade == 4) BirdPicture();
		return;
	case 6:
		if (--e->timer <= 0)
		{
			e->timer = 4;
			if (--dim <= 16) dim = 16;
		}
		SmallPlumes(e);
		if (--wait > 0) return;
		step++;
		calls = 1;
		return;
	case 7: case 9: case 11: case 13:
		if (!BigPlume(e)) return;
		wait = 125;
		step++;
		return;
	case 8: case 10: case 12:
		SmallPlumes(e);
		if (--wait > 0) return;
		step++;
		calls = 1;
		return;
	case 14:
		SmallPlumes(e);
		if (plumes) return;
		e->timer = 4;
		step++;
		return;
	case 15:
		SmallPlumes(e);
		if (--e->timer <= 0)
		{
			if (++dim >= 31) { step++; wait = 5; }
			e->timer = 4;
		}
		return;
	case 16:
		bird = 0;
		g_stage->layer[2].priority = 2;
		step++;
		return;
	case 17:
		if (--wait > 0) return;
		if (!--e->fade) step++;
		wait = 5;
		return;
	case 18:
		e->fade = 0;
		Tired(e, K_RISES);
		return;
	}
}

static void Dragon(ENEMY *e)
{
	BODY	*b = &e->b;
	STAR	*s;

	if (step < 3) { ToTheMiddle(e, 0); return; }
	switch (step)
	{
	case 3:
		if (!b->a.ended) return;
		b->state = K_BRACES;
		e->mode &= ~M_IMAGES;
		step++;
		return;
	case 4:
		if (!b->a.ended) return;
		b->state = K_CALLS;
		step++;
		trail_from = trail_count = pieces = 0;
		wait = 5;
		return;
	case 5:
		if (b->a.step < 9) return;
		s = (STAR *)StarThrow(STAR_DRAGON, b->x + Forward(e, PX(80)), b->y - PX(30), Left(e) ? 128 : 0, 0);
		if (s)
		{
			Sound(SND_CHAIN);
			s->fire = 1;
			s->b.flags |= b->flags & F_LEFT;
		}
		step++;
		return;
	case 6:
		if (dragon) return;
		wait = 5;
		step++;
		return;
	case 7:
		if (--wait > 0) return;
		if (!--e->fade) step++;
		wait = 5;
		return;
	case 8:
		Tired(e, K_RISES);
		return;
	}
}

/* what a plan does on every tick, while the animation is not over */
static void Act(ENEMY *e)
{
	BODY	*b = &e->b;
	HERO	*h = &g_hero;
	int		sign = b->a.flags & 3, air = b->flags & F_AIR, i, a, n;

	switch (e->plan)
	{
	case K_STANDS:
		Face(e);
		if (b->vy < 0) { Do(e, K_FALLS); return; }
		if (Reacts(e)) return;
		if (e->timer > 0) { e->timer--; return; }
		Do(e, Choose(e));
		return;
	case P_BEGINS:
		if (e->timer > 0) e->timer--; else Do(e, K_STANDS);
		return;
	case K_WALKS:
		Face(e);
		if (Reacts(e)) return;
		if (Far(e) < PX(60)) { b->vx = 0; Do(e, Choose(e)); }
		else b->vx = Forward(e, 0x1a620);
		return;
	case K_FALLS:
		if (!air) Do(e, K_LANDS);
		return;
	case K_LANDS:
		Reacts(e);
		return;
	case K_THROWS:
		if (sign == 1)
		{
			b->a.flags &= ~3;
			StarThrow(STAR_EDGE, b->x + Forward(e, PX(46)), b->y - PX(46), Left(e) ? 128 : 0, PX(6));
			Sound(SND_THROW);
		}
		else if (b->a.step < 3) Reacts(e);
		return;
	case K_WHEEL:									/* he comes down from his leap */
		TurnsInAir(e);
		if (b->y < FLOOR_NEAR) return;
		e->count = 0;
		b->vx = 0;
		Face(e);
		b->x -= Forward(e, STEP_ASIDE);
		Do(e, RoomBehind(e) ? K_BACKS : P_LEAP);
		return;
	case K_DASH:
		e->mode &= ~M_IMAGES;
		b->vx = 0;
		if (sign != 1) return;
		e->mode |= M_IMAGES;
		b->vx = Forward(e, PX(9));
		return;
	case K_POUNCES:
		if (air) return;
		Upright(e, -1);
		Do(e, K_FALLS);
		return;
	case K_POWER:
		e->fade = 1;
		if (sign != 1) return;
		Sound(SND_LIGHT);
		b->a.flags &= ~3;
		e->mode |= M_GLOWS | M_USED | M_IMAGES;
		e->way |= 0x4000;
		return;
	case K_HURT:
		if (!air && b->vy <= 0) b->vx = 0;
		return;
	case K_BACKS:
		if (sign == 1)
		{
			b->a.flags = (b->a.flags & ~3) | 2;
			b->vy = 0x4cc00;
			b->vx = -Forward(e, 0x4cc00);
			Sound(SND_ENEMY_JUMP);
		}
		else if (sign == 2 && !air) { b->vx = 0; Do(e, K_BACKS2); }
		return;
	case K_DIES:
		if (!air && b->vy <= 0) b->vx = 0;
		if (g_clock % 22 == 0)
		{
			if (b->a.step < 45)
			{
				i = b->y - (Rand() & 0x3fffff);
				Effect(FX_SPARK, b->x - PX(16) + (Rand() & 0x1fffff), i, 0, 0);
			}
			else if (b->a.step < 55)
			{
				i = b->y - (Rand() & 0x1fffff);
				Effect(FX_SPARK, b->x - PX(16) + (Rand() & 0xfffff), i, 0, 0);
			}
			else
			{
				n = Forward(e, Rand() >> 8 & 0x3fffff);
				Effect(FX_SPARK, b->x + n, b->y - (Rand() & 0xfffff), 0, 0);
			}
		}
		if (sign == 1) b->a.flags &= ~3;			/* the original loads other pictures now */
		if (sign == 2)
		{
			b->a.flags &= ~3;
			Sound(SND_KAZUMA_DIES);
		}
		return;
	case K_HOPS:
		if (sign) e->mode &= ~M_IMAGES; else e->mode |= M_IMAGES;
		if (b->vy > 0x50000 && b->y < PX(128)) b->vy -= 0x6f00;
		if ((e->mode & M_CORNER) && b->vy <= 0x20000)
		{
			e->mode &= ~(M_CORNER | M_IMAGES);
			b->x += Forward(e, STEP_ASIDE);
			Do(e, P_FAN);
			b->state = K_SPINS;
			return;
		}
		if (air) return;
		b->vx = 0;
		e->mode &= ~M_IMAGES;
		Do(e, K_HOPS2);
		return;
	case P_LEAPS_UP:
		if (Now(e, 2))
		{
			b->vy = 0xe6000;
			b->vx = (h->x - b->x) / 66;
			Sound(SND_ENEMY_JUMP);
		}
		else if (sign == 2 && b->vy < 0x7cc00)
		{
			b->x += Forward(e, STEP_ASIDE);
			Do(e, K_WHEEL);
		}
		return;
	case P_LEAP: case P_LEAP_FAR: case P_FAN:
		if (b->state == K_SPINS)
		{
			TurnsInAir(e);
			if (e->plan == P_FAN && !sign)					/* eight blades at once */
			{
				b->a.flags |= 1;
				a = AimAt((h->x >> 16) - (b->x >> 16), (h->y >> 16) - (b->y >> 16)) - 32;
				for (i = 0; i < 8; i++, a += 8)
					StarThrow(STAR_EDGE, b->x + Mul(PX(16), Cos(a)), b->y - Mul(PX(16), Sin(a)), a, PX(6));
				Sound(SND_THROW_ALL);
			}
			if (b->y < FLOOR_NEAR) return;
			Upright(e, -1);
			Do(e, K_LANDS);
			return;
		}
		if (Now(e, 2))
		{
			b->vy = 0xd0000;
			b->vx = e->plan == P_FAN ? 0 : Forward(e, PX(e->plan == P_LEAP ? 143 : 263)) / 58;
			Sound(SND_ENEMY_JUMP);
		}
		else if (sign == 2 && b->vy < 0x40000) TurnsOver(e, K_SPINS);
		return;
	case P_POUNCE:									/* so that he comes down right on him */
		if (sign != 1) return;
		Sound(SND_KAZUMA_RUSH);
		b->a.flags &= ~3;
		b->vx = Forward(e, 0x4cc00);
		n = Abs(h->x - b->x) / 0x4cc00 + 3;
		b->vy = (n >> 1) * 0x6f00;
		for (i = a = 0; i < PX(192) - h->y; ) { a += 0x6f00; i += a; }
		b->vy += a;
		b->x += Forward(e, STEP_ASIDE);
		if (b->vy > 0xa3180) b->vy = 0xa3180;
		Do(e, K_POUNCES);
		Sound(SND_ENEMY_JUMP);
		return;
	case P_RUN: case P_RUN1: case P_RUN2: case P_RUN3:
		n = e->plan;								/* Reacts may change it, but he still ends this step */
		if (n == P_RUN) { if (sign != 1 || Reacts(e)) return; }
		else if (b->state != K_RUNS || Reacts(e) || sign != 1) return;
		if (g_clock % 7 == 0) Sound(SND_LAND);
		b->vx = Forward(e, 0x3e5c0);
		if (Far(e) >= PX(n == P_RUN || e->plan == P_RUN1 ? 60 : e->plan == P_RUN2 ? 80 : 120)) return;
		b->vx = 0;
		if (n == P_RUN) Do(e, K_SLASH); else b->state = K_STOPS;
		return;
	case P_RUSH:	Rush(e); return;
	case P_BIRD:	Bird(e); return;
	case P_DRAGON:	Dragon(e); return;
	}
}

static void Dies(ENEMY *e)
{
	Face(e);
	g_hero.signs |= SIGN_FROZEN;
	Do(e, K_DIES);
}

static void Calm(ENEMY *e)
{
	e->count = e->fade = e->b.vx = 0;
	e->mode &= ~(M_IMAGES | M_CORNER);
}

/* the animation is over */
static void Ended(ENEMY *e)
{
	BODY *b = &e->b;

	switch (e->plan)
	{
	case K_SLASH: case P_SLASH3:					/* three slashes, one after another */
		Do(e, --e->repeats && Far(e) < PX(60) ? P_SLASH1 : K_STANDS);
		return;
	case P_SLASH1:
		Do(e, --e->repeats && Far(e) < PX(60) ? P_SLASH2 : K_STANDS);
		return;
	case P_SLASH2:
		Do(e, --e->repeats && Far(e) < PX(60) ? P_SLASH3 : K_STANDS);
		return;
	case K_THROWS:									/* again, if the hero is still on that side */
		if (--e->repeats && Left(e) == (b->x >= g_hero.x)) b->a.ended = b->a.step = b->a.count = 0;
		else Do(e, K_STANDS);
		return;
	case K_POWER:
		Do(e, e->which < 3 ? P_RUSH : e->which <= 4 ? P_BIRD : e->which <= 7 ? P_DRAGON : K_STANDS);
		return;
	case K_HURT:
		e->count = e->fade = b->vx = 0;
		e->mode &= ~M_IMAGES;
		if (b->health <= 0) { Dies(e); return; }
		Do(e, K_STANDS);
		e->order = 25;
		e->mode |= M_SAFE;
		return;
	case K_DIES:
		g_clear = 2;
		return;
	case P_DASH:	Do(e, K_DASH); return;
	case P_PARRY:	b->flags &= ~F_ATTACK; Do(e, K_STANDS); return;
	case P_RUSH:	Rush(e); return;
	case P_BIRD:	Bird(e); return;
	case P_DRAGON:	Dragon(e); return;
	}
	Do(e, K_STANDS);
}

/* a hit: a spirit comes out, if there is one that Sho does not have */
static void IsHit(ENEMY *e)
{
	BODY *b = &e->b;

	if (b->health > 0) Sound(SND_KAZUMA_HURT);
	Enough(e);
	if (spirits < 6)
	{
		if (Abs(g_hit_x - b->x) > PX(40)) g_hit_x = b->x;
		if (Abs(g_hit_y - b->y + PX(50)) > PX(100)) g_hit_y = b->y - PX(50);
		if (!(have >> colour & 1)) ObjectAdd(OB_SPIRIT, g_hit_x, g_hit_y, colour, ITEM_NONE);
	}
	Calm(e);
	Face(e);
	if (b->health <= 0) Dies(e);
	else
	{
		b->vy = 0x39900;
		b->vx = Left(e) ? 0x2ff80 : -0x2ff80;
		Do(e, K_HURT);
	}
	EnemyNewState(e);
}

/* he glows with his power, in a colour for each one */
static void HisColours(ENEMY *e)
{
	int which = e->which < 3 ? 1 : e->which <= 4 ? 2 : e->which <= 7 ? 3 : 0;

	new_suit = 1;
	if (e->mode & M_GLOWS)
	{
		if (e->told) { if (Towards(suit, Colours(L_HIS), 1)) e->told = 0; }
		else if (Towards(suit, Colours(L_HIS) + which * 16, 1))
		{
			Take16(arcs, Colours(L_HIS) + 64 + which * 16);
			e->told = 1;
		}
	}
	else if (e->told != 2)
	{
		if (Towards(suit, Colours(L_HIS), 1))
		{
			e->told = 2;
			Take16(arcs, Colours(L_HIS) + 64);
		}
	}
}

static void Begins(ENEMY *e)
{
	BODY *b = &e->b;

	b->x = PX(288);
	b->y = PX(192);
	Do(e, P_BEGINS);
	AnimStart(&b->a, EnemySet(E_KAZUMA), b->state);
	b->flags = F_LEFT;
	b->health = FULL;
	e->mode = e->timer = e->repeats = e->count = e->told = e->which = e->fade = e->order = 0;
	b->vx = b->vy = 0;
	enough = FULL - (g_level * 2 + 4);
	NoImages();
}

/* which picture the arc of his sword shows for each step of the slash. -1 = none */
static int Arc(ENEMY *e)
{
	static signed char	first[5] = { K_SLASH, K_HIGH, K_LOW, K_DASH, K_CALLS }, from[5] = { 4, 7, 8, 8, 6 }, count[5] = { 5, 5, 5, 7, 7 };
	int					i, n;

	if (e->b.state == K_WHEEL) return 0;
	for (i = 0; i < 5; i++) if (e->b.state == first[i]) break;
	if (i == 5) return -1;
	n = e->b.a.step - from[i];
	if (n < 0 || n >= count[i]) return -1;
	if (e->b.state == K_DASH) { if (n == 3) return -1; if (n > 3) n--; }
	return n;
}

void KazumaTick(ENEMY *e)
{
	BODY	*b = &e->b;

	if (b->flags & F_NEW) Begins(e);
	g_boss_full = FULL;
	g_boss = b->health > 0 ? b->health : 0;

	if (EnemyTouch(e, e->plan == P_RUSH ? 2 : 1, 1) == 1) Sound(b->state == K_POUNCES ? SND_HERO_HIT : SND_HIT);
	if (!(e->mode & (M_GLOWS | M_SAFE)) && (e->plan != K_HOPS || (b->a.flags & 3))) HeroHitsEnemy(e);
	if (b->health <= 0 && b->state != K_DIES)
	{
		Calm(e);
		Dies(e);
		EnemyNewState(e);
	}
	if ((b->flags & F_HURT) && !(e->mode & M_SAFE) && b->state != K_DIES && b->state != K_HURT) IsHit(e);
	if (e->mode & M_SAFE)
	{
		if (e->order) e->order--;
		if (e->order <= 0)
		{
			if (b->health > 0) b->flags &= ~F_HURT;
			else { Calm(e); Dies(e); EnemyNewState(e); }
			e->order = 0;
			e->mode &= ~M_SAFE;
		}
	}
	if (b->a.ended) Ended(e); else Act(e);
	BodyMove(b);
	EnemyInside(e);
	BodyGround(b, 1, 1);
	HisColours(e);
	EnemyNewState(e);
	if (b->state != K_DIES) KeepImages(e);
	if (e->fade < 4)
	{
		AnimTick(&b->a);
		if (!Arc(e) && b->state != K_WHEEL && !b->a.count) Sound(SND_SWISH);
	}
	plumes = dragon = 0;
	his_x = b->x;
	his_y = b->y;
	e->show = 1;
}

/* shurikens fly through him while he is not there, and stop while he is half there */
int KazumaThin(ENEMY *e) { return e->fade; }

void KazumaDraw(ENEMY *e)
{
	BODY	*b = &e->b;
	SPRITES	*s = b->a.spr;
	ANIM	a;
	int		i, x = (b->x >> 16) - g_cam_x, y = (b->y >> 16) - g_cam_y;

	if (b->state != K_DIES && !g_frozen)
	{
		g_z = Z_DOOR;
		a = b->a;
		for (i = NUM_IMAGES - 1; i >= 0; i--)
		{
			a.frame = image[i].frame;
			SpriteFree(&a, (image[i].x >> 16) - g_cam_x, (image[i].y >> 16) - g_cam_y, image[i].left, ONE, ONE,
				-image[i].angle, s->clut[0], i / 2 ? i / 2 : 1);
		}
		g_z = Z_SPRITES;
	}
	if (e->fade > 3) return;
	SpriteFree(&b->a, x, y, Left(e), ONE, ONE, -e->count, s->clut[0], e->fade);
	i = Arc(e);
	if (i < 0) return;
	a = b->a;
	a.frame = STEPS(s)[ANIMS(s)[b->state + 1].first + i].op & 0xfff;
	g_z = Z_ITEMS;
	SpriteFree(&a, x, y, Left(e), ONE, ONE, b->state == K_WHEEL ? -e->count : 0, s->clut[1], e->fade);
	g_z = Z_SPRITES;
}
