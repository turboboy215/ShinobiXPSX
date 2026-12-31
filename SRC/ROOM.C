/*
	ROOM.C - stage 3-2, the room of the mutant: the glass he breaks out of, the plants on the
	floor, and the screens. They work like the original's routines from 0x06051F3C, and
	RoomTick is its 0x0606D87A. The mutant himself is in MUTANT.C.

	The glass is a scroll layer of its own, half see-through. When it breaks the layer goes
	away, and 64 bits of glass that have been waiting there fly off.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)

/* animations of the object set */
#define A_CUT		0				/* a bit of a plant */
#define A_SCREEN	1
#define A_GLOW		2
#define A_GLASS		3				/* 4 kinds */
#define A_PLANT		7				/* 2 kinds */

#define BREAKS		64				/* the tick on which the glass breaks */

static int	clock;					/* stands still while everything else does */
static ENEMY *mutant;

static int Dice(int n) { return (Rand() / 7 >> 5) % n; }

/* ---- plants ------------------------------------------------------------------------ */
/* o->v: 0 = is swaying because of someone, 1 = ticks until it can be cut again,
   2 = ticks until it does anything, 3 = who made it sway */

static void Cut(OBJECT *o, int dx, int dy, int way, BODY *who)
{
	OBJECT *bit = ObjectAdd(OB_PLANT_BIT, o->b.x + PX(dx), o->b.y + PX(dy), way, ITEM_NONE);

	if (!bit) return;
	bit->v[1] = Dice(16);							/* waits for so long */
	bit->b.flags |= who->flags & F_LEFT;
	bit->v[0] = Dice(32);							/* how it is turned */
}

static void PlantTick(OBJECT *o)
{
	static signed char	place[5][2] = { { 0, -40 }, { 8, -32 }, { -8, -28 }, { 16, -30 }, { -16, -34 } };
	BODY				*who;
	int					i, k, slash;

	if (o->b.flags & F_NEW)
	{
		o->b.state = A_PLANT + (o->way & 1);
		if (o->way & 2) o->b.flags |= F_LEFT;
		ObjStart(o, o->b.state, 0);
		o->v[0] = o->v[3] = 0;
		o->v[1] = 64;
		o->v[2] = 128;
		for (mutant = g_enemy; mutant->kind != E_MUTANT; mutant++) if (mutant == &g_enemy[NUM_ENEMIES - 1]) break;
	}
	if (o->v[2]) o->v[2]--;
	else for (i = 0; i < 2; i++)					/* the hero, and the mutant */
	{
		who = i ? &mutant->b : &g_hero;
		if (!(o->b.flags & F_HURT) && who->a.frame >= 0 && HitTest(&o->b, BOX_BODY, who, BOX_WEAPON))
		{
			slash = HeroSlash();
			if (slash != 4 && slash != 5)
			{
				if (!i)
				{
					Sound(SND_LEAVES);
					Cut(o, 0, -34, 0, who);
					Cut(o, -8, -30, 0, who);
				}
				else if (who->state == 3)			/* while he runs */
				{
					Sound(SND_LEAVES);
					for (k = 0; k < 5; k++) Cut(o, place[k][0], place[k][1], 1, who);
				}
				o->b.flags |= F_HURT;
			}
		}
		if (o->b.flags & F_HURT)
		{
			if (o->v[1]) o->v[1]--;
			else
			{
				o->v[1] = 64;
				o->b.flags &= ~F_HURT;
			}
		}
		if (who->x > o->b.x - PX(16) && who->x < o->b.x + PX(16) && who->y > o->b.y - PX(32) && who->y < o->b.y + PX(16))
		{
			if (!o->v[0] && !o->b.a.step)
			{
				o->b.a.step = i ? 10 : 1;			/* the mutant makes it sway faster */
				o->v[0] = 1;
				o->v[3] = i + 2;
			}
		}
		else if (o->v[3] == i + 2) o->v[0] = o->v[3] = 0;
	}
	AnimTick(&o->b.a);
}

static void PlantBitTick(OBJECT *o)
{
	BODY *b = &o->b;

	if (b->flags & F_NEW)
	{
		ObjStart(o, A_CUT, 0);
		b->vy = o->way & 1 ? -0x28000 : -0x22000;
	}
	if (o->v[1]) { o->v[1]--; return; }
	if (b->vy < 0) b->vy += o->timer * 0x600;
	else
	{
		b->vy += o->timer * 0x40;
		o->v[0]++;
	}
	b->vx += 0x400;
	b->x += b->flags & F_LEFT ? b->vx : -b->vx;
	b->y += b->vy;
	if (o->timer++ > 62) { o->kind = 0; return; }
	AnimTick(&b->a);
}

/* ---- screens -------------------------------------------------------------------------- */
/* A bright line runs down each of them. o->v[0] = ticks until it starts again, v[1] = it does not show */

static void ScreenTick(OBJECT *o)
{
	if (o->b.flags & F_NEW)
	{
		ObjStart(o, A_SCREEN, (o->way & 31) * 4);
		o->v[0] = 16;
	}
	o->timer++;
	o->v[1] = 0;
	if (o->b.a.flags & 1)
	{
		if (o->v[0]) { o->v[0]--; o->v[1] = 1; return; }
		o->b.a.flags &= ~1;
		o->v[0] = 16;
	}
	AnimTick(&o->b.a);
}

static void ScreenDraw(OBJECT *o, SPRITES *s, int x, int y)
{
	ANIM	glow;
	int		step = o->b.a.step, fade = 0;

	if (o->timer & 1)
	{
		AnimStart(&glow, s, A_GLOW);
		AnimTick(&glow);
		SpriteDraw(&glow, x, y, 0, s->clut[0], 0);
	}
	if (o->v[1]) return;
	if (step < 3) fade = step;
	else if (step > 7) fade = 10 - step & 3;
	SpriteDraw(&o->b.a, x, y, 0, s->clut[0], fade);
}

/* ---- the bits of glass ------------------------------------------------------------------ */
/* o->way: the kind, and 4 * how fast. b.y is the direction it flies in at first. o->timer = how long
   it has been flying, counted from the start further out that some have.
   v: 0 = ticks until it breaks, 1 = age, 2 = size */

static void GlassTick(OBJECT *o)
{
	static u_short	across[4] = { 0x3100, 0x3300, 0x3400, 0x3200 }, down[4] = { 0x3100, 0x3180, 0x3200, 0x3380 };
	static u_char	ahead[4] = { 8, 12, 16, 18 };
	BODY			*b = &o->b;
	int				way = o->way >> 2 & 3, angle, n;

	if (b->flags & F_NEW)
	{
		b->state = A_GLASS + (o->way & 3);
		ObjStart(o, b->state, 0);
		angle = (b->y >> 16) - 386;
		b->y = PX(386);
		b->vx = Mul(Cos(angle), across[way]);
		b->vy = Mul(Sin(angle), down[way]);
		for (; o->timer < ahead[way]; o->timer++)
		{
			b->x += b->vx * o->timer;
			b->y += b->vy * o->timer;
		}
		if (b->vx < 0) b->flags |= F_LEFT;
		o->v[0] = BREAKS;
		return;
	}
	if (o->v[0]) { o->v[0]--; return; }
	if (o->v[2] < 288) o->v[2] = o->timer * 8;
	n = o->v[1];
	if (b->vx && (b->flags & F_LEFT))
	{
		if (b->vx + n * 19 < 0) b->vx += n * 7;
		else if (b->vx - n * 19 > 0) b->vx -= n * 7;
	}
	b->x += b->vx * o->timer;
	b->y += b->vy * o->timer;
	if (n > 3) b->y += (n - 3) * 0x5000;
	o->v[1]++;
	o->timer++;
	if (b->y > PX(467) || b->x > PX(433) || b->x < PX(30)) { o->kind = 0; return; }
	AnimTick(&b->a);
}

/* ========================================================================================== */

void RoomObject(OBJECT *o)
{
	switch (o->kind)
	{
	case OB_PLANT:		PlantTick(o); break;
	case OB_PLANT_BIT:	PlantBitTick(o); break;
	case OB_SCREEN:		ScreenTick(o); break;
	case OB_BROKEN:		GlassTick(o); break;
	}
}

void RoomObjectDraw(OBJECT *o, SPRITES *s)
{
	int x = (o->b.x >> 16) - g_cam_x, y = (o->b.y >> 16) - g_cam_y, left = (o->b.flags & F_LEFT) != 0;

	switch (o->kind)
	{
	case OB_PLANT:
		g_z = Z_NEAR;
		SpriteDraw(&o->b.a, x, y, 0, s->clut[0], 0);
		return;
	case OB_PLANT_BIT:
		if (o->v[1]) return;
		g_z = Z_NEAR;
		SpriteFree(&o->b.a, x, y, left, ONE, ONE, left ? o->v[0] * 2 : -o->v[0] * 2, s->clut[0], o->timer >> 4 & 3);
		return;
	case OB_SCREEN:
		ScreenDraw(o, s, x, y);
		return;
	case OB_BROKEN:
		if (o->v[0]) return;
		g_z = Z_NEAR;
		SpriteFree(&o->b.a, x, y, left, ONE * 3 / 4 + o->v[2], ONE * 3 / 4 + o->v[2], o->timer * 3 & 255, s->clut[0], 2);
		return;
	}
}

void RoomStart(void)
{
	clock = 0;
}

void RoomTick(void)
{
	/* he can not look up while he hangs from the bar */
	g_camera_lock &= ~LOCK_LOOK_UP;
	if (g_hero.flags & F_HANG) g_camera_lock |= LOCK_LOOK_UP;
	if (++clock == BREAKS) Sound(SND_GLASS);
}

int RoomGlass(void) { return clock < BREAKS; }
