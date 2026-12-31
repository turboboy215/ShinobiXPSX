/*
	HOUSE.C - stage 4-1, the house full of traps: lanterns, folding screens, walls that
	slide open, spears, lifts, and a floor that gives way. The original's routines are from
	0x06052ED4 to 0x06056034, and HouseTick is its 0x0606D94C.

	A lift hangs from a rope. It goes down slowly, waits, and goes up again, and whoever is
	in between two things is crushed. Slash the rope and it falls, also on an enemy.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)
#define GRAVITY		0x6f00

/* animations of the object set */
#define A_FIRE		0
#define A_LOWER		1				/* two halves of a lantern */
#define A_UPPER		2
#define A_LANTERN	3
#define A_LIFT		4
#define A_ROPE		5
#define A_TRAP		6
#define A_WALL		7
#define A_SPEAR		9
#define A_PANEL		10				/* the other half is one of two kinds */
#define A_PANEL2	11
#define A_SCREEN	13
#define A_ROPE_BIT	15
#define A_SPEAR_DOWN 16
#define A_PULLEY	17
#define A_POLE		18

/* single pictures */
#define TEX_SPEAR	14
#define TEX_SCREEN	18				/* the part that falls off */

static int Abs(int n) { return n < 0 ? -n : n; }

/* the original looks at how far something is from a point a bit below the middle of the screen */
static int Far(OBJECT *o, int wide, int high)
{
	return Abs(o->b.x - g_view_x - PX(160)) >= PX(wide) || Abs(o->b.y - g_view_y - PX(160)) >= PX(high);
}

/* a slash that cuts things: not the two that go low */
static int Slashed(OBJECT *o)
{
	int slash;

	if (!ObjSlashed(o)) return 0;
	slash = HeroSlash();
	return slash != 4 && slash != 5;
}

/* somebody was waiting here. Bits 1 to 3 of o->way: who */
static ENEMY *ComesOut(OBJECT *o)
{
	if (o->way & 8) return EnemyAdd(E_SWORD, o->b.x, o->b.y, 0, o->item);
	return EnemyAdd(E_STAFF, o->b.x, o->b.y, o->way & 4 ? 1 : 0, o->item);
}

/* ---- lanterns ------------------------------------------------------------------------ */
/* v: 0 = the upper half: 1 falls, 2 is gone   1 = ticks it has been falling
   2 = the fire: 1 burns, 2 gets smaller, 3 stays small   3 = ticks it has been burning
   timer = how big the fire is */

static void LanternTick(OBJECT *o)
{
	BODY *b = &o->b;

	if (b->flags & F_NEW)
	{
		ObjStart(o, A_LANTERN, 0);
		o->v[4] = b->x;
		o->v[5] = b->y;
	}
	if (!o->v[0] && Far(o, 256, 256)) return;
	if (!(b->flags & F_HURT) && Slashed(o))
	{
		Sound(SND_CRATE);
		Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
		b->flags |= F_HURT;
		o->v[0] = o->v[2] = 1;
		AnimStart(&b->a, b->a.spr, A_FIRE);
		if (o->item != ITEM_NONE)
		{
			Effect(FX_SMOKE, b->x, b->y, 0, 0);
			ItemDrop(o->item, b->x, b->y);
		}
	}
	else
	{
		if (o->v[0] == 1)
		{
			b->x -= o->v[1] * 0x800;
			b->y -= 0x40000 - o->v[1] * 0x2000;
			if (o->v[1]++ == 56) o->v[0] = 2;
		}
		if (o->v[2] == 1)
		{
			if (o->v[3] == 336) o->v[2] = 2; else o->v[3]++;
			o->timer++;
		}
		if (o->v[2] == 2) { if (o->timer >= 96) o->timer--; else o->v[2] = 3; }
	}
	if (!o->v[2] || (g_clock & 1)) AnimTick(&b->a);
}

static void LanternDraw(OBJECT *o, SPRITES *s)
{
	int		x = (o->v[4] >> 16) - g_cam_x, y = (o->v[5] >> 16) - g_cam_y, size = o->timer * 16;
	ANIM	a;

	if (!o->v[2]) { SpriteDraw(&o->b.a, x, y, 0, s->clut[0], 0); return; }
	if (size > ONE) size = ONE;
	/* the first that is drawn is behind the others */
	if (o->v[2] == 1 && (o->v[3] <= 64 || !(o->v[3] & 1)))
	{
		AnimStart(&a, s, A_LOWER);
		AnimTick(&a);
		SpriteDraw(&a, x, y, 0, s->clut[0], 0);
	}
	SpriteFree(&o->b.a, x, y, 0, size, size, 0, s->clut[0], 2);
	if (o->v[0] == 1 && (o->v[1] & 1))
	{
		AnimStart(&a, s, A_UPPER);
		AnimTick(&a);
		SpriteFree(&a, (o->b.x >> 16) - g_cam_x, (o->b.y >> 16) - g_cam_y - 22, 0, ONE, ONE, -(o->v[1] * 12) & 255, s->clut[0], o->v[1] >> 4 & 3);
	}
}

/* ---- folding screens -------------------------------------------------------------------- */
/* Somebody may be behind one (way & 1). v[0] = it is broken, timer = ticks since then */

static void ScreenTick(OBJECT *o)
{
	static signed char	bits[6][2] = { { -36, -20 }, { -18, -23 }, { -4, -26 }, { 4, -29 }, { 18, -32 }, { 36, -36 } };
	BODY				*b = &o->b;
	int					i, broke = 0;

	if (b->flags & F_NEW) ObjStart(o, A_SCREEN, 0);
	if (!o->v[0] && Far(o, 256, 256)) return;
	if (!(b->flags & F_HURT) && Slashed(o))
	{
		broke = 1;
		if (!(o->way & 1) && o->item != ITEM_NONE)
		{
			Effect(FX_SMOKE, b->x, b->y, 0, 0);
			ItemDrop(o->item, b->x, b->y);
		}
	}
	else if (!o->v[0] && (o->way & 1) && Abs(b->y - g_hero.y) < PX(16) && Abs(b->x - g_hero.x) < PX(160)) broke = 2;
	if (broke)
	{
		Sound(SND_CRATE);
		for (i = 0; i < 6; i++) Effect(FX_HIT, b->x + PX(bits[i][0]), b->y + PX(bits[i][1]), 0, i * 2);
		b->flags |= F_HURT;
		o->v[0] = 1;
		if (broke == 2) ComesOut(o);
	}
	if (o->v[0] && o->timer < 128) o->timer++;
	AnimTick(&b->a);
}

static void ScreenDraw(OBJECT *o, SPRITES *s)
{
	int		x = (o->b.x >> 16) - g_cam_x, y = (o->b.y >> 16) - g_cam_y, t = o->timer, x0 = x - 40, y0 = y - 22;
	short	xy[8];

	SpriteDraw(&o->b.a, x, y, 0, s->clut[0], 0);
	if (t >= 24 || (t & 1)) return;
	xy[0] = x0 - t;			xy[1] = y0 + t * 2 - 46;
	xy[2] = x0 + 71 + t;	xy[3] = y0 + t - 46;
	xy[4] = x0;				xy[5] = y0;
	xy[6] = x0 + 71;		xy[7] = y0;
	CornersDraw(s, TEX_SCREEN, xy, s->clut[0], t >> 3 & 3);
}

/* ---- sliding panels ----------------------------------------------------------------------- */
/* Two halves with a picture on them. They open, and somebody steps out. When he is dead, another
   one comes some time later. v[0]: 0 shut, 1 opens, 2 open, 3 shuts, 4 waits. v[1] = how far it is open */

static void PanelTick(OBJECT *o)
{
	BODY *b = &o->b;

	if (b->flags & F_NEW) ObjStart(o, A_PANEL, 0);
	if (o->rider && !o->rider->kind)
	{
		if (!o->v[0] || o->v[0] == 4)
		{
			o->v[0] = 4;
			o->timer = 320;
		}
		o->rider = 0;
	}
	if (!o->v[0] && Far(o, 256, 256)) return;
	if (!o->v[0] && !o->rider && Abs(b->y - g_hero.y) < PX(16) && Abs(b->x - g_hero.x) < PX(240))
	{
		o->v[0] = 1;
		o->v[1] = 0;
		o->timer = 20;
		Sound(SND_PANEL);
		o->rider = ComesOut(o);
	}
	else if (o->v[0])
	{
		if (o->timer)
		{
			o->timer--;
			if (o->v[0] == 1) o->v[1] += 2;
			if (o->v[0] == 3) o->v[1] -= 2;
		}
		else switch (o->v[0])
		{
		case 1:	o->v[0] = 2; o->timer = 32; o->item = ITEM_NONE; break;
		case 2:	o->v[0] = 3; o->timer = 20; break;
		case 3:	o->v[0] = 4; o->timer = 320; break;
		case 4:	o->v[0] = 0; break;
		}
	}
	AnimTick(&b->a);
}

static void PanelDraw(OBJECT *o, SPRITES *s)
{
	int		x = (o->b.x >> 16) - g_cam_x, y = (o->b.y >> 16) - g_cam_y;
	ANIM	a;

	AnimStart(&a, s, A_PANEL2 + (o->way & 1));
	AnimTick(&a);
	SpriteDraw(&a, x - o->v[1], y, 0, s->clut[0], 0);
	SpriteDraw(&o->b.a, x + o->v[1], y, 0, s->clut[0], 0);
}

/* ---- spears ----------------------------------------------------------------------------------- */
/* Four in a row, each with its own time. way: 1 = to the left, 2 = far apart, 4 = later,
   8 = they stay away longer, 16 = from above.
   v[0] to v[3] = ticks until the next step, v[4] = the steps, 2 bits for each */

#define STEP(o,i)	((o)->v[4] >> (i) * 2 & 3)

static int SpearX(OBJECT *o, int i)
{
	i *= o->way & 2 ? 64 : 16;
	return o->way & 1 ? -i : i;
}

/* how far it is out of sight: 0 = not at all, 64 */
static int SpearIn(OBJECT *o, int i)
{
	int n = 0;

	switch (STEP(o, i))
	{
	case 1:	n = 64 - o->v[i] * 4; break;
	case 2:	n = 64; break;
	case 3:	n = o->v[i] * 4; break;
	}
	return o->way & 16 ? -n : n;
}

static void SpearTick(OBJECT *o)
{
	BODY	*b = &o->b;
	int		i, x, y, step;

	if (b->flags & F_NEW)
	{
		ObjStart(o, o->way & 16 ? A_SPEAR_DOWN : A_SPEAR, 0);
		for (i = 0; i < 4; i++) o->v[i] = i * 4 + (o->way & 4 ? 16 : 0);
	}
	for (i = 0; i < 4; i++)
	{
		if (o->v[i]) { o->v[i]--; continue; }
		step = STEP(o, i) + 1 & 3;
		o->v[4] = (o->v[4] & ~(3 << i * 2)) | step << i * 2;
		o->v[i] = step & 1 ? 16 : step == 2 && (o->way & 8) ? 93 : 40;
		if (step == 3 && (o->way & 16) && !Far(o, 256, 256)) Sound(SND_CLANK);
	}
	if (!(o->way & 1) || Abs(g_hero.x - b->x) < PX(384)) for (i = 0; i < 4; i++)
	{
		x = b->x;
		y = b->y;
		b->x += PX(SpearX(o, i));
		b->y += PX(SpearIn(o, i));
		ObjHurts(o, 1);
		b->x = x;
		b->y = y;
	}
	if (!Far(o, 384, 384)) AnimTick(&b->a);
}

static void SpearDraw(OBJECT *o, SPRITES *s)
{
	int i, x = (o->b.x >> 16) - g_cam_x, y = (o->b.y >> 16) - g_cam_y, high = TEXS(s)[TEX_SPEAR].full_h;

	g_z = Z_NEAR;
	for (i = 0; i < 4; i++)
		if (o->way & 16) PieceDraw(s, TEX_SPEAR, x + SpearX(o, i), y + SpearIn(o, i), -1, 54 - high, 2, ONE, ONE, 0, s->clut[0], 0);
		else SpriteDraw(&o->b.a, x + SpearX(o, i), y + SpearIn(o, i), 0, s->clut[0], 0);
}

/* ---- heavy walls -------------------------------------------------------------------------------- */
/* v[0] = what it does, timer, v[1] = 1: somebody guards it (o->rider).
   way & 8: comes down behind the hero, and goes up when the trap in the floor has shut again.
   Otherwise the wall goes up when its guard is dead, and the hero runs through by himself */
enum { W_WAITS, W_SOON, W_MOVES, W_BACK, W_DONE };

static void WallTick(OBJECT *o)
{
	BODY	*b = &o->b;
	HERO	*h = &g_hero;
	int		i;

	if (b->flags & F_NEW)
	{
		ObjStart(o, A_WALL, 0);
		o->timer = 32;
		if (!(o->way & 8)) for (i = 0; i < NUM_ENEMIES; i++)
			if (g_enemy[i].kind == E_SICKLE && (g_enemy[i].way & 3) == (o->way & 3)) o->rider = &g_enemy[i];
	}
	if (o->v[0] == W_DONE && Far(o, 256, 256)) return;
	ObjHeroOn(o);
	ObjStopsSword(o);
	for (i = 0; i < NUM_ENEMIES; i++)
		if (g_enemy[i].kind && Abs(b->x - g_enemy[i].b.x) < PX(32) && Abs(b->y - g_enemy[i].b.y) < PX(96)) ObjEnemyOn(o, &g_enemy[i], 2, 12);
	if (o->way & 8)
	{
		if (o->v[0] == W_WAITS && Abs(h->y - b->y) < PX(64) && h->x > b->x - PX(64) && h->x < b->x - PX(16))
		{
			o->v[0] = W_SOON;
			o->timer = 72;
		}
		if (o->v[0] == W_SOON)
		{
			if (o->timer) o->timer--;
			else
			{
				Sound(SND_STONE);
				o->v[0] = W_MOVES;
				o->timer = 80;
			}
		}
		if (o->v[0] == W_MOVES && o->timer) { b->y += PX(1); o->timer--; }
		if (o->v[0] == W_BACK) { if (o->timer) { b->y -= PX(1); o->timer--; } else o->v[0] = W_WAITS; }
	}
	else
	{
		if (o->v[0] == W_WAITS && o->rider && !o->rider->kind)
		{
			o->v[0] = W_SOON;
			o->timer = 32;
			o->rider = 0;
		}
		if (o->v[0] == W_SOON)
		{
			if (o->timer) o->timer--;
			else if (h->x > b->x - PX(256) && Abs(h->y - b->y) < PX(96))
			{
				h->signs |= SIGN_FROZEN;
				o->v[0] = W_MOVES;
				o->timer = 96;
				Sound(SND_STONE);
			}
		}
		if (o->v[0] == W_MOVES)
		{
			if (o->timer) { b->y -= PX(1); o->timer--; }
			else
			{
				h->signs |= SIGN_AUTO;
				if (h->x - b->x > PX(112))
				{
					h->signs &= ~SIGN_AUTO;
					o->v[0] = W_BACK;
					o->timer = 96;
					Sound(SND_STONE);
				}
			}
		}
		if (o->v[0] == W_BACK)
		{
			if (o->timer) { b->y += PX(1); o->timer--; }
			else
			{
				o->v[0] = W_DONE;
				h->signs &= ~SIGN_FROZEN;
			}
		}
	}
	AnimTick(&b->a);
}

static void WallDraw(OBJECT *o, SPRITES *s)
{
	int x = (o->b.x >> 16) - g_cam_x;

	if (o->v[0] == W_MOVES || o->v[0] == W_BACK) x += o->timer & 1 ? 1 : -1;
	g_z = Z_NEAR;
	SpriteDraw(&o->b.a, x, (o->b.y >> 16) - g_cam_y, 0, s->clut[0], 0);
}

/* ---- the trap in the floor -------------------------------------------------------------------------- */
/* A piece of the floor fades away some time after he steps on it. v[0]: 0 is there, 1 goes away,
   2 is gone, 3 comes back */

static void TrapTick(OBJECT *o)
{
	OBJECT	*wall;
	int		i;

	if (o->b.flags & F_NEW) ObjStart(o, A_TRAP, 0);
	if (Far(o, 256, 512)) return;
	if (!o->v[0])
	{
		if (ObjHeroOn(o) == 2) { o->v[0] = 1; o->timer = 104; }
		ObjStopsSword(o);
	}
	if (o->v[0] == 1)
	{
		if (!o->timer) { o->v[0] = 2; Sound(SND_STONE); }
		else
		{
			if (o->timer > 32) { ObjHeroOn(o); ObjStopsSword(o); }
			o->timer--;
		}
	}
	if (o->v[0] == 2 && g_hero.y - o->b.y > PX(192)) { o->v[0] = 3; o->timer = 104; }
	if (o->v[0] == 3)
	{
		if (o->timer) o->timer--;
		else
		{
			o->v[0] = 0;
			Sound(SND_STONE);
			for (i = 0, wall = g_object; i < NUM_OBJECTS; i++, wall++) if (wall->kind == OB_WALL && (wall->way & 8))
			{
				wall->v[0] = W_BACK;
				wall->timer = 80;
			}
		}
	}
	if (o->v[0] != 2) AnimTick(&o->b.a);
}

static void TrapDraw(OBJECT *o, SPRITES *s)
{
	int fade = o->v[0] == 1 ? 3 - (o->timer >> 5) : o->v[0] == 3 ? o->timer >> 5 : 0;

	if (o->v[0] == 2) return;
	g_z = Z_HEAD;
	SpriteDraw(&o->b.a, (o->b.x >> 16) - g_cam_x, (o->b.y >> 16) - g_cam_y, 0, s->clut[0], fade);
}

/* ---- ropes --------------------------------------------------------------------------------------------- */
/* b.state: what it does. v: 0 = how long it is   1 = and at the top
   2 = the swinging, or ticks   3 = 1: cut, or it never held anything   4 = how fast it goes down
   b.vy = where its end is: the lift hangs there */
enum { R_DOWN, R_THERE, R_CALM, R_UP, R_TOP, R_CUT, R_STILL };

#define IS_POLE(o)	((o)->way >= 10 && (o)->way < 16)		/* this kind can not be cut */

static void RopeStart(OBJECT *o)
{
	/* length / 8, and R_STILL: 1 = with a lift, 2 = without one */
	static u_char	kinds[19][2] =
	{
		{ 0, 0 }, { 16, 0 }, { 10, 2 }, { 20, 0 }, { 18, 1 }, { 12, 2 }, { 16, 2 }, { 16, 0 }, { 40, 1 }, { 20, 0 },
		{ 4, 0 }, { 4, 0 }, { 4, 0 }, { 4, 0 }, { 4, 0 }, { 4, 0 }, { 13, 0 }, { 32, 0 }, { 10, 2 }
	};

	ObjStart(o, IS_POLE(o) ? A_POLE : A_ROPE, 0);
	o->v[0] = o->v[1] = kinds[o->way & 31][0] * 8;
	if (kinds[o->way & 31][1]) o->b.state = R_STILL;
	o->v[3] = kinds[o->way & 31][1] == 2;
	o->b.vy = -PX(1024);
	AnimTick(&o->b.a);
}

/* does the sword hit it between the pulley and the lift? */
static int RopeSlashed(OBJECT *o)
{
	BOX		*k = BOXES(o->b.a.spr, o->b.a.frame);
	int		hit, slash;

	k->y0 = 16;							/* the picture is only one piece of the rope */
	k->y1 = o->v[0] - 16;
	if (k->y1 <= 16 && !IS_POLE(o))
	{
		k->y0 = k->y1 = 0;
		o->b.flags |= F_HURT;
		o->v[0] = 0;
	}
	if (o->b.flags & F_HURT) return 0;
	hit = ObjSlashed(o);
	slash = HeroSlash();
	return hit && slash != 4 && slash != 5;
}

static void RopeCut(OBJECT *o)
{
	BODY	*b = &o->b;
	OBJECT	*bit;
	int		d, i, n = o->v[0] / 16;

	Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
	b->flags |= F_HURT;
	if (g_hit_y < b->y) g_hit_y = b->y;
	d = (g_hit_y - b->y) >> 16 & 0xfff0;
	b->state = R_CUT;
	o->v[3] = 1;
	o->v[2] = 64;
	Sound(SND_CRATE);
	for (i = d >> 4; i < n; i++)
	{
		bit = ObjectAdd(OB_ROPE_BIT, b->x, b->y + PX(i * 16), 0, ITEM_NONE);
		if (bit && (i & 1)) bit->b.flags |= F_LEFT;
	}
	o->v[0] = n > 0 ? (o->v[0] & 15) + d : 0;
}

/* returns when it has changed to something else */
static void RopeMoves(OBJECT *o)
{
	BODY *b = &o->b;

	switch (b->state)
	{
	case R_DOWN:
		if (StageKind(b->x, b->y + PX(o->v[0] + 16)) != 15)
		{
			if (IS_POLE(o)) o->v[0] &= ~15;
			b->state = R_THERE;
			o->v[2] = o->v[4] = o->timer = 0;
			if (!IS_POLE(o)) Sound(SND_LAND2);
			return;
		}
		o->v[0] += IS_POLE(o) ? o->v[4] : 1;
		if ((o->timer & 1) && o->v[4] < 11) o->v[4]++;
		break;
	case R_THERE:
		if (o->v[2] == 8) { b->state = R_CALM; o->timer = 0; return; }
		if ((o->timer & 3) == 2) o->v[2]++;
		break;
	case R_CALM:
		if (!o->v[2]) { b->state = R_UP; o->timer = 0; Sound(SND_LIFT); return; }
		if ((o->timer & 3) == 2) o->v[2]--;
		break;
	case R_UP:
		if (o->v[0] <= o->v[1]) { b->state = R_TOP; o->v[2] = 40; o->timer = 0; return; }
		o->v[0] -= IS_POLE(o) ? 2 : 1;
		break;
	case R_TOP:
		if (!o->v[2]) { b->state = R_DOWN; o->timer = 0; Sound(SND_LIFT); return; }
		o->v[2]--;
		break;
	case R_CUT:
		if (!o->v[2]) { b->state = R_STILL; o->timer = 0; b->flags &= ~F_HURT; }
		else o->v[2]--;
		return;
	case R_STILL:
		return;
	}
	o->timer++;
}

static void RopeTick(OBJECT *o)
{
	BODY *b = &o->b;

	if (b->flags & F_NEW) RopeStart(o);
	if (Far(o, 272, 640)) return;
	if (g_hero.health <= 0) b->state = R_STILL;
	if (!IS_POLE(o) && RopeSlashed(o)) RopeCut(o); else RopeMoves(o);
	b->vy = b->y + PX(o->v[0]);
	AnimTick(&b->a);
}

static void RopeDraw(OBJECT *o, SPRITES *s)
{
	int		x = (o->b.x >> 16) - g_cam_x, y = (o->b.y >> 16) - g_cam_y, i, n = o->v[0] / 16, turn = 0;
	ANIM	pulley;

	if (o->b.state == R_THERE || o->b.state == R_CALM) turn = o->v[2];
	AnimStart(&pulley, s, A_PULLEY);
	AnimTick(&pulley);
	g_z = Z_BEHIND + 1;
	SpriteDraw(&pulley, x, y + 16, 0, s->clut[0], 0);
	g_z = Z_BEHIND;
	for (y += o->v[0] & 15, i = 0; i < n; i++, y += 16)
	{
		if (y < -32 || y > SCREEN_H + 32) continue;
		SpriteFree(&o->b.a, x, y, 0, ONE, ONE, i & 1 ? -turn : turn, s->clut[0], 0);
	}
}

/* a bit of it. b.a.step 0: until it touches the floor. v[0] = how fast it falls, v[1] = how it is turned */
static void RopeBitTick(OBJECT *o)
{
	BODY	*b = &o->b;
	int		way = b->flags & F_LEFT ? -1 : 1;

	if (b->flags & F_NEW) ObjStart(o, A_ROPE_BIT, 0);
	if (!b->a.step)
	{
		b->x += way * (int)(Rand() >> 12 & 7) * o->v[0] * 256;
		b->y -= 0x20000 - o->v[0] * GRAVITY;
		if (o->v[0] > 16 && StageKind(b->x, b->y) != 15)
		{
			b->a.step = 1;
			o->v[0] = 0;
			Sound(SND_LAND2);
			AnimTick(&b->a);
			return;
		}
	}
	else
	{
		b->x += way * o->v[0] * 256;
		b->y -= 0x40000 - o->v[0] * GRAVITY;
	}
	o->v[1] = Rand() >> 12;
	o->v[0]++;
	AnimTick(&b->a);
	if (b->a.ended) o->kind = 0;
}

/* ---- lifts --------------------------------------------------------------------------------------------------- */
/* timer = how long it has been falling, v[0] = it lies on the floor, v[1] = its rope */

static OBJECT *RopeOf(OBJECT *o)
{
	OBJECT	*rope;
	int		i;

	for (i = 0, rope = g_object; i < NUM_OBJECTS; i++, rope++) if (rope->kind == OB_ROPE && rope->way == o->way) return rope;
	return o;
}

static void LiftTick(OBJECT *o)
{
	BODY	*b = &o->b;
	OBJECT	*rope;
	ENEMY	*e;
	int		i, y, on, down = 0;

	if (b->flags & F_NEW)
	{
		ObjStart(o, A_LIFT, 0);
		o->v[1] = RopeOf(o) - g_object;
	}
	rope = &g_object[o->v[1]];
	if (!rope->v[3]) b->y = rope->b.vy;
	if (Far(o, 272, 640) && (!rope->v[3] || o->v[0])) return;
	y = b->y;
	b->y -= PX(2);
	on = ObjHeroOn(o);
	b->y = y;
	if (!rope->v[3])
	{
		if (on == 2 && rope->b.state == R_DOWN)
		{
			down = PX(2);
			g_hero.lift -= PX(2);
		}
	}
	else if (StageKind(b->x, b->y + PX(16)) == 15) b->y += o->timer++ * GRAVITY;
	else
	{
		if (!o->v[0]) { o->v[0] = 1; Sound(SND_LAND2); }
		b->y &= ~0xfffff;
	}
	if (o->way < 11 || o->way > 16) for (i = 0, e = g_enemy; i < NUM_ENEMIES; i++, e++)
	{
		if (!e->kind || !ObjEnemyUnder(o, e, 2, 8)) continue;
		if (e->b.touch & T_STUCK)
		{
			e->b.health = 0;
			e->b.flags |= F_HURT;
		}
		else if (e->b.touch & T_ONTOP) e->b.y += down;
	}
	AnimTick(&b->a);
}

static void LiftDraw(OBJECT *o, SPRITES *s)
{
	g_z = Z_DOOR;
	SpriteDraw(&o->b.a, (o->b.x >> 16) - g_cam_x, (o->b.y >> 16) - g_cam_y + 1, 0, s->clut[0], 0);
}

/* ================================================================================================================ */

void HouseObject(OBJECT *o)
{
	switch (o->kind)
	{
	case OB_CANDLE:	LanternTick(o); break;
	case OB_LIFT:		LiftTick(o); break;
	case OB_ROPE:		RopeTick(o); break;
	case OB_TRAP:		TrapTick(o); break;
	case OB_WALL:		WallTick(o); break;
	case OB_SPEARS:		SpearTick(o); break;
	case OB_PANEL:		PanelTick(o); break;
	case OB_FOLDING:	ScreenTick(o); break;
	case OB_ROPE_BIT:	RopeBitTick(o); break;
	}
}

void HouseObjectDraw(OBJECT *o, SPRITES *s)
{
	if (Abs(o->b.y - g_view_y - PX(112)) > PX(o->kind == OB_ROPE ? 640 : 256)) return;
	switch (o->kind)
	{
	case OB_CANDLE:	LanternDraw(o, s); break;
	case OB_LIFT:		LiftDraw(o, s); break;
	case OB_ROPE:		RopeDraw(o, s); break;
	case OB_TRAP:		TrapDraw(o, s); break;
	case OB_WALL:		WallDraw(o, s); break;
	case OB_SPEARS:		SpearDraw(o, s); break;
	case OB_PANEL:		PanelDraw(o, s); break;
	case OB_FOLDING:	ScreenDraw(o, s); break;
	case OB_ROPE_BIT:
		g_z = Z_DOOR;
		SpriteFree(&o->b.a, (o->b.x >> 16) - g_cam_x, (o->b.y >> 16) - g_cam_y, 0, ONE, ONE, -(o->v[1] * 4) & 255, s->clut[0], o->b.a.flags & 3);
		break;
	}
}

void HouseTick(void)
{
	/* where there is nothing to see below him he can not look down */
	static short	place[3][4] = { { 1013, 456, 1731, 618 }, { 2334, 249, 2803, 352 }, { 2992, 264, 3336, 352 } };
	HERO			*h = &g_hero;
	int				i;

	if (h->x > PX(5024) && h->y > PX(767)) h->signs |= SIGN_AUTO;
	g_camera_lock &= ~LOCK_LOOK_DOWN;
	for (i = 0; i < 3; i++)
		if (h->x > PX(place[i][0]) && h->y > PX(place[i][1]) && h->x < PX(place[i][2]) && h->y < PX(place[i][3])) g_camera_lock |= LOCK_LOOK_DOWN;
}
