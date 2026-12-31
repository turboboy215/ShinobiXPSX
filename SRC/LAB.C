/*
	LAB.C - stage 3-1, the laboratory: the glass tubes, the dinosaur, the pistons, and the
	lights. The objects work like the original's routines from 0x0605088C to 0x06051F1A.

	The dinosaur is made of two things: his neck is a scroll layer of its own, and only his
	head is a sprite. LabTick moves them. It is the original's 0x0606CAF8.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)
#define GRAVITY		0x6f00

/* animations of the object set. The first six are the bits of glass */
#define A_BREAKS	6
#define A_GLASS		7
#define A_TOP		8				/* of a tube that stands on the ground */
#define A_STAND		9
#define A_STAND_ALONE 10
#define A_HOLDER_ALONE 11
#define A_HOLDER	12				/* of a tube that hangs down */
#define A_END		13
#define A_BITES		14
#define A_ROARS		15
#define A_LIGHT		16
#define A_PISTON	17
#define A_PISTON_END 18

/* its colours: those of the three layers */
#define CL_STEEL	0
#define CL_HEAD		1
#define CL_GLASS	2

static int Abs(int n) { return n < 0 ? -n : n; }

/* ---- the lights ---------------------------------------------------------- */
/* Two rows of colours change all the time: those of the furthest layer, and those of the glass
   tubes. The dinosaur has the last 64 colours of the furthest layer, his head and his neck.
   So both flash together after a hit, and the glow of the tubes does not touch him. */
#define L_USUAL		0				/* rows of colours in the stage file */
#define L_FLASH		1
#define L_DARK		2
#define L_GLASS		3
#define L_GLASS_A	4
#define L_GLASS_B	5
#define HEAD		192				/* the first colour of his head */

static u_short	lights[2][256];		/* what is in video memory: 0 = the furthest layer, 1 = the tubes */
static int		changed[2];
static int		flicker, flicker_time, pulse, pulse_time;

static u_short *Colours(int which) { return (u_short *)((char *)g_stage + g_stage->boss_colours) + which * 256; }

static void SetLights(int row, int first, int count, int which)
{
	memcpy(lights[row] + first, Colours(which) + first, count * 2);
	changed[row] = 1;
}

/* one step of 32 closer. Returns 1 when it is there */
static int FadeLights(int row, int first, int count, int which)
{
	u_short	*to = Colours(which) + first, *now = lights[row] + first;
	int		bit, d, c, done = 1;

	for (; count > 0; count--, to++, now++)
	{
		c = *now;
		if (c == *to) continue;
		for (bit = 0; bit < 15; bit += 5)
		{
			d = (*to >> bit & 31) - (c >> bit & 31);
			if (d > 0) c += 1 << bit;
			else if (d < 0) c -= 1 << bit;
		}
		*now = c;
		if (c != *to) done = 0;
		changed[row] = 1;
	}
	return done;
}

static void LightsTick(void)
{
	static u_char	flicker_ticks[9] = { 240, 3, 10, 3, 14, 3, 120, 180, 180 };
	static u_char	pulse_ticks[8] = { 15, 60, 15, 60, 15, 60, 15, 60 };
	static u_char	pulse_to[8] = { L_GLASS, L_GLASS_A, L_GLASS_A, L_GLASS, L_GLASS, L_GLASS_B, L_GLASS_B, L_GLASS };
	int				n = flicker, done = 0;

	/* three flashes, and then it gets dark for a while */
	if (!flicker_time && n < 7) SetLights(0, 0, HEAD, n & 1 ? L_FLASH : L_USUAL);
	if (n >= 7)
	{
		if (!flicker_time) FadeLights(0, 0, HEAD, n == 7 ? L_DARK : L_USUAL);
		if ((flicker_time + 1) % 12 == 0) FadeLights(0, 0, HEAD, n == 7 ? L_DARK : L_USUAL);
	}
	if (++flicker_time >= flicker_ticks[n])
	{
		flicker_time = 0;
		flicker = n < 8 ? n + 1 : 0;
	}

	n = pulse;
	if (!pulse_time)
	{
		if (n & 1) FadeLights(1, 0, 256, pulse_to[n]);
		else SetLights(1, 0, 256, pulse_to[n]);
	}
	if ((++pulse_time & 3) == 0 && (n & 1)) done = FadeLights(1, 0, 256, pulse_to[n]);
	if (done || pulse_time >= pulse_ticks[n])
	{
		pulse_time = 0;
		pulse = n + 1 & 7;
	}
}

/* ---- glass tubes --------------------------------------------------------- */
/* A tube is three objects in a row: what it stands on (or hangs from), the glass, and the
   other end, which falls off when the glass breaks. b.state = the animation.
   way: the low 3 bits say which part it is, and
	 8 = a creature is inside
	16 = and it breaks the glass when the hero comes near
   timer = ticks until a falling end is gone.
   v: 0 = the other end (for that end: the glass), 1 = 1 while it falls, 2 = its angle,
      3 = what the glass stands on, 4 = the signs below */
#define P_GLASS		0
#define P_STANDS	1
#define P_TOP		2
#define P_HANGS		3
#define P_END		4
#define P_STAND_ALONE 5
#define P_HOLDER_ALONE 6
#define W_CREATURE	8
#define W_BREAKS_OUT 24

#define V_HANGS		1
#define V_NO_HERO	2
#define V_NO_ENEMIES 4

static int NewPart(OBJECT *o, int down, int way, int item)
{
	OBJECT *p = ObjectAdd(OB_TUBE, o->b.x, o->b.y + PX(down), way, item);

	return p ? p - g_object : -1;
}

static void TubeStart(OBJECT *o)
{
	static u_char	anim[8] = { A_GLASS, A_STAND, A_TOP, A_HOLDER, A_END, A_STAND_ALONE, A_HOLDER_ALONE, A_GLASS };
	int				kind = o->way & 7, glass, end;

	if (kind == P_STANDS || kind == P_HANGS)
	{
		glass = NewPart(o, kind == P_STANDS ? -32 : 97, o->way & W_BREAKS_OUT, o->item);
		end = NewPart(o, kind == P_STANDS ? -96 : 96, kind == P_STANDS ? P_TOP : P_END, ITEM_NONE);
		if (glass >= 0 && end >= 0)
		{
			g_object[glass].v[0] = end;
			g_object[glass].v[3] = o - g_object;
			g_object[glass].v[4] = kind == P_HANGS ? V_HANGS : 0;
			g_object[end].v[0] = glass;
		}
	}
	o->b.state = anim[kind];
	ObjStart(o, o->b.state, 0);
}

/* 17 bits of glass, the end comes off, and what was inside comes out */
static void GlassBreaks(OBJECT *o)
{
	static signed char	place[17] = { 0, 5, -8, 14, -2, 22, -14, 30, -20, 8, -28, 30, -8, 16, -10, 20, -20 };
	OBJECT				*p;
	int					i, hangs = o->v[4] & V_HANGS;

	Sound(SND_GLASS);
	for (i = 0; i < 17; i++)
	{
		p = ObjectAdd(OB_GLASS_BIT, o->b.x + PX(place[i]), o->b.y + PX(hangs ? i * 4 - 64 : -i * 4), i % 6, ITEM_NONE);
		if (!p) break;
		if (hangs)
		{
			p->b.vy = (17 - i) * 0x6000;
			p->timer = 35;
		}
		else
		{
			p->b.vx = place[i] * 0xe00;
			p->b.vy = Mul(0x50000, Sin(AimAt(place[i], 64 - i * 4))) + 0x80000;
			p->timer = 60;
		}
	}
	p = &g_object[o->v[0]];
	p->v[1] = 1;
	p->v[2] = 0;
	p->b.vx = 0;
	p->b.vy = hangs ? 0 : 0x88000;
	p->timer = hangs ? 30 : 60;
	if (o->way & W_CREATURE) EnemyAdd(E_WINGED, o->b.x, o->b.y, 0, o->item);
	else ItemDrop(o->item, o->b.x, o->b.y - (hangs ? PX(48) : 0));

	p = &g_object[o->v[3]];							/* what is left is another picture */
	p->b.state = p->b.state == A_STAND ? A_STAND_ALONE : p->b.state == A_HOLDER ? A_HOLDER_ALONE : p->b.state;
	AnimStart(&p->b.a, p->b.a.spr, p->b.state);
	o->kind = 0;
}

static void EndFalls(OBJECT *o)
{
	o->v[4] |= V_NO_HERO | V_NO_ENEMIES;
	o->b.x += o->b.vx;
	o->b.y -= o->b.vy;
	o->b.vy -= GRAVITY;
	if (o->b.state == A_TOP) o->v[2] = o->v[2] + 5 & 255;
	if (--o->timer <= 0) o->kind = 0;
}

/* The winged ones are the only enemies that mind the tubes. There are more than 50 tubes, so
   this looks for them only once in a tick */
static ENEMY	*winged[24];
static int		num_winged, winged_clock;

static void FindWinged(void)
{
	int i;

	winged_clock = g_clock;
	for (i = num_winged = 0; i < NUM_ENEMIES && num_winged < 24; i++)
		if (g_enemy[i].kind == E_WINGED && g_enemy[i].show) winged[num_winged++] = &g_enemy[i];
}

static void TubeTick(OBJECT *o)
{
	BODY	*b = &o->b;
	HERO	*h = &g_hero;
	int		i;

	if (b->flags & F_NEW) TubeStart(o);
	if (winged_clock != g_clock) FindWinged();
	if (!(o->v[4] & V_NO_ENEMIES))
		for (i = 0; i < num_winged; i++)
			if (Abs(winged[i]->b.x - b->x) < PX(80)) ObjEnemyOn(o, winged[i], 4, 7);
	if ((Abs(b->x - g_view_x - PX(160)) >= PX(256) || Abs(b->y - g_view_y - PX(160)) >= PX(256)) &&
		!(b->flags & F_HURT) && !o->v[1]) return;
	if (!(o->v[4] & V_NO_HERO)) ObjHeroOn(o);
	if (b->state == A_BREAKS && b->a.ended) { GlassBreaks(o); return; }
	switch (b->state)
	{
	case A_GLASS:
		if ((o->way & W_BREAKS_OUT) == W_BREAKS_OUT && Abs(b->x - h->x) < PX(160) && h->y - b->y < PX(40)) b->flags |= F_HURT;
		if (ObjSlashed(o))
		{
			b->flags |= F_HURT;
			Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
		}
		if (!(b->flags & F_HURT)) break;
		b->state = A_BREAKS;
		AnimStart(&b->a, b->a.spr, A_BREAKS);
		break;
	case A_TOP:
		o->v[4] |= V_NO_HERO;
		if (o->v[1]) EndFalls(o);
		else if (b->y + PX(1) >= h->y)				/* he is not below it */
		{
			ObjHeroOn(o);
			if (ObjSlashed(o)) g_object[o->v[0]].b.flags |= F_HURT;
		}
		break;
	case A_END:
		if (o->v[1]) EndFalls(o);
		break;
	}
	AnimTick(&b->a);
}

/* a missile: does it hit glass? */
int GlassStops(BODY *b)
{
	OBJECT	*o;
	int		i;

	for (i = 0, o = g_object; i < NUM_OBJECTS; i++, o++)
		if (o->kind == OB_TUBE && o->b.state == A_GLASS && Abs(o->b.x - b->x) <= PX(48) &&
			HitTest(&o->b, BOX_BODY, b, BOX_WEAPON)) return 1;
	return 0;
}

/* an explosion breaks all glass in this area */
void GlassBlast(int x, int *area)
{
	OBJECT	*o;
	BOX		*k;
	int		i, r[4];

	for (i = 0, o = g_object; i < NUM_OBJECTS; i++, o++)
	{
		if (o->kind != OB_TUBE || o->b.state != A_GLASS || o->b.a.frame < 0 || Abs(o->b.x - x) > PX(96)) continue;
		k = BOXES(o->b.a.spr, o->b.a.frame);
		r[0] = o->b.x + PX(k->x0);
		r[1] = o->b.y + PX(k->y0);
		r[2] = o->b.x + PX(k->x1);
		r[3] = o->b.y + PX(k->y1);
		if (AreasTouch(r, area)) o->b.flags |= F_HURT;
	}
}

static void GlassBitTick(OBJECT *o)
{
	BODY *b = &o->b;

	if (b->flags & F_NEW)
	{
		AnimStart(&b->a, StageSet(SET_OBJECTS), o->way);
		b->flags &= ~F_NEW;
	}
	if (Abs(b->x - g_view_x - PX(160)) >= PX(256) || Abs(b->y - g_view_y - PX(160)) >= PX(256)) { o->kind = 0; return; }
	b->x += b->vx;
	b->y -= b->vy;
	b->vy -= GRAVITY;
	if (b->vy < -0x180000) b->vy = -0x180000;
	if (--o->timer <= 0) { o->kind = 0; return; }
	o->v[2] = o->v[2] + 2 & 255;
	AnimTick(&b->a);
}

/* ---- the dinosaur -------------------------------------------------------- */
/* He looks in from the side at two places of the stage, sways, and lunges across the screen
   after every hit. neck_x, neck_y = where his layer is, next_x, next_y = where it will be
   one tick later, both as the original counts: a bigger number moves him to the left and up */
enum { D_AWAY = 0, D_COMES = 1, D_FALLS = 4, D_BACK_1 = 5, D_LUNGES_1 = 6, D_BACK_2 = 7, D_LUNGES_2 = 8 };

#define AWAY_X		PX(1024)
#define AWAY_Y		PX(320)
#define PLACE_X		PX(1064)
#define PLACE_Y		PX(224)
#define EDGE_X		PX(864)			/* he has left the screen on the right */
#define FAR_X		PX(1152)

static int		dino, step, waited, seen, stopped, reached, turn;
static int		neck_x, neck_y, next_x, next_y, speed_x, speed_y;

static void DinoState(int state)
{
	dino = state;
	step = speed_x = speed_y = 0;
}

/* can he bite and be hurt? */
static int DinoFights(void)
{
	return dino == 1 || dino == 2 || dino == 3 || dino == D_LUNGES_1 || dino == D_LUNGES_2;
}

static void DinoAppears(void)
{
	static struct { short x, y; int from_x, from_y; } place[2] =
	{
		{ 1407, 735, PX(1024), PX(320) }, { 4543, 737, PX(912), PX(170) }
	};
	int i, k;

	for (i = 0; i < 2; i++)
	{
		if ((seen >> i & 1) || Abs(g_hero.x - PX(place[i].x)) >= PX(80) || PX(place[i].y) - g_hero.y >= PX(160)) continue;
		seen |= 1 << i;
		DinoState(i + 1);
		waited = reached = turn = 0;
		g_camera_lock |= LOCK_LEFT | LOCK_RIGHT | LOCK_UP;
		neck_x = next_x = place[i].from_x;
		neck_y = next_y = place[i].from_y;
		for (k = 0; k < NUM_OBJECTS; k++) if (g_object[k].kind == OB_DINO) { g_object[k].b.flags |= F_NEW; break; }
		return;
	}
}

/* to his place in front of the hero, and then from side to side */
static void DinoSways(void)
{
	if (!step)
	{
		if (Abs(neck_x - PLACE_X) < Abs(speed_x))
		{
			reached |= 1;
			speed_x += speed_x > 0 ? -0x2a00 : 0x2a00;
			neck_x = PLACE_X;
		}
		else if (neck_x < PLACE_X) { if ((speed_x -= 0x1600) < -0x3b000) speed_x = -0x3b000; }
		else if ((speed_x += 0x1600) > 0x3b000) speed_x = 0x3b000;
		if (Abs(neck_y - PLACE_Y) < Abs(speed_y))
		{
			reached |= 2;
			neck_y = PLACE_Y;
		}
		else if (neck_y < PLACE_Y) { if ((speed_y -= 0x3000) < -0x50000) speed_y = -0x50000; }
		else if ((speed_y += 0x3000) > 0x50000) speed_y = 0x50000;
		if (reached != 3) return;
		step = 1;
		reached = 0;
		turn = speed_x > 0;
		return;
	}
	if (Abs(neck_x - PLACE_X) > PX(80)) turn = neck_x >= PLACE_X;
	if (turn)
	{
		if (speed_x > 0x48000) turn = 0;
		speed_x += 0x2800;
	}
	else
	{
		if (speed_x < -0x48000) turn = 1;
		speed_x -= 0x2800;
	}
	if (speed_x > 0x30000) speed_x = 0x30000;
	if (speed_x < -0x30000) speed_x = -0x30000;
	if (!reached)
	{
		if (neck_y < PX(264)) { if ((speed_y -= 0x1000) < -0x28000) speed_y = -0x28000; }
		else { reached = 1; speed_y += 0x1000; }
	}
	else if (neck_y > PX(184)) { if ((speed_y += 0x1000) > 0x28000) speed_y = 0x28000; }
	else { reached = 0; speed_y -= 0x1000; }
}

/* up and down while he goes across */
static void DinoWaves(int first, int second)
{
	int n = turn ? first : second;

	if (n > 0 ? speed_y > 0x28000 : speed_y < -0x28000)
	{
		turn = !turn;
		if (dino == D_LUNGES_1) return;
	}
	speed_y += n;
}

static void DinoLunges(int down)
{
	switch (step)
	{
	case 0:
		speed_x = 0;
		next_y = g_view_y - g_hero.y + PX(319);
		step = turn = 1;
		speed_y = down ? -0x30000 : 0x2c000;
		break;
	case 1:
		DinoWaves(0x1000, -0x1000);
		if ((speed_x -= 0x1800) < -0x40000) speed_x = -0x40000;
		if (neck_x > FAR_X) step = 2;
		break;
	case 2:
		DinoWaves(-0x1000, 0x1000);
		if ((speed_x += 0x1800) > 0x40000) speed_x = 0x40000;
		if (neck_x >= EDGE_X) break;
		waited = speed_x = speed_y = 0;
		step = 3;
		break;
	default:
		if (++waited > 40) step = 0;
	}
}

static void DinoMoves(void)
{
	if (!dino) { DinoAppears(); return; }
	neck_x = next_x;
	neck_y = next_y;
	next_x -= speed_x;
	next_y -= speed_y;
	switch (dino)
	{
	case D_FALLS:
		speed_x = 0;
		if ((speed_y -= 0x4000) < -0x70000) speed_y = -0x70000;
		if (neck_y <= AWAY_Y) break;
		neck_x = next_x = AWAY_X;
		neck_y = next_y = AWAY_Y;
		dino = D_AWAY;
		g_camera_lock &= ~(LOCK_LEFT | LOCK_RIGHT | LOCK_UP);
		CameraHere(g_hero.x, g_hero.y);
		break;
	case D_BACK_1:
	case D_BACK_2:
		speed_y = 0;
		if ((speed_x += 0x2000) > 0x40000) speed_x = 0x40000;
		if (neck_x < EDGE_X) DinoState(dino + 1);
		break;
	case D_LUNGES_1:
	case D_LUNGES_2:
		DinoLunges(dino == D_LUNGES_1);
		break;
	default:
		DinoSways();
	}
}

/* his teeth. The hero does not turn around for them */
static void Bites(OBJECT *o)
{
	ObjHurts(o, 1);
}

/* his head. v: 0 = 1 when he is dead, 1 = 1 while his colours fade back to the usual ones */
static void DinoHeadTick(OBJECT *o)
{
	BODY *b = &o->b;

	if (b->flags & F_NEW)
	{
		b->state = A_BITES;
		b->flags &= ~F_HURT;
		ObjStart(o, A_BITES, 0);
		SetLights(0, HEAD, 64, L_USUAL);
		b->health = 6;
		o->v[0] = o->v[1] = 0;
	}
	if (next_x == AWAY_X && next_y == AWAY_Y) { o->v[2] = 0; return; }
	o->v[2] = 1;									/* he is on the screen */
	if (b->state == A_ROARS && !b->a.ended)
	{
		b->x = g_view_x + PX(1234 - (neck_x >> 16));
		b->y = g_view_y + PX(319 - (neck_y >> 16));
	}
	else
	{
		b->x = g_view_x + PX(1234 - (next_x >> 16));
		b->y = g_view_y + PX(319 - (next_y >> 16));
	}
	if (b->a.ended)
	{
		if (b->state == A_ROARS && !o->v[0])
		{
			stopped = 0;
			DinoState(dino <= 3 ? D_BACK_1 : D_BACK_2);
			SetLights(0, HEAD, 64, L_USUAL);
			if (b->health <= 0)
			{
				DinoState(D_FALLS);
				waited = 0;
				o->v[0] = 1;
			}
			else
			{
				b->state = A_BITES;
				AnimStart(&b->a, b->a.spr, A_BITES);
				b->flags &= ~F_HURT;
			}
		}
	}
	else if (b->state == A_ROARS)
	{
		SetLights(0, HEAD, 64, g_clock & 1 ? L_FLASH : L_USUAL);
	}
	else
	{
		if (DinoFights())
		{
			Bites(o);
			if (FadeLights(0, HEAD, 64, o->v[1] ? L_USUAL : L_DARK)) o->v[1] ^= 1;
			if (ObjSlashed(o))
			{
				Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
				b->flags |= F_HURT;
				b->health -= MagicSlash();
				Sound(SND_HIT);
			}
		}
		if (b->flags & F_HURT)
		{
			b->state = A_ROARS;
			AnimStart(&b->a, b->a.spr, A_ROARS);
			stopped = 1;
			Sound(SND_DINO);
		}
	}
	AnimTick(&b->a);
}

/* ---- pistons ------------------------------------------------------------- */
/* way: odd = the end that does not move, else 0, 4, 2, 6 from the lowest to the highest one.
   b.state: 0 waits, 1 goes in, 2 waits, 3 comes out
   v: 0 = its place in the row, 1 = where it is when it is out */
#define PISTON_WAY	76
#define PISTON_SPEED 0x21940

static OBJECT *piston[4];

static void PistonStart(OBJECT *o)
{
	static u_char	row[4] = { 0, 2, 1, 3 }, first[4] = { 0, 1, 2, 3 };
	int				k = o->way >> 1 & 3;

	ObjStart(o, o->way & 1 ? A_PISTON_END : A_PISTON, 0);
	if (o->way & 1) return;
	o->v[0] = row[k];
	o->v[1] = o->b.x >> 16;
	o->b.state = first[k];
	if (k >= 2) o->b.x = PX(o->v[1] - PISTON_WAY);
	piston[row[k]] = o;
}

static void PistonTick(OBJECT *o)
{
	BODY	*b = &o->b;
	int		next = 0;

	if (b->flags & F_NEW) PistonStart(o);
	if (Abs(b->x - g_view_x - PX(160)) >= PX(256)) return;
	if (!(o->way & 1))
	{
		if (ObjHeroOn(o) == 2 && o->v[0] < 3 && g_hero.x > piston[o->v[0] + 1]->b.x - PX(10)) g_hero.touch |= T_LOW;
		switch (b->state)
		{
		case 0:	next = ++o->timer > 25; break;
		case 1:
			b->x -= PISTON_SPEED;
			if (b->x >> 16 > o->v[1] - PISTON_WAY) break;
			b->x = PX(o->v[1] - PISTON_WAY);
			next = 1;
			break;
		case 2:	next = ++o->timer > 50; break;
		case 3:
			b->x += PISTON_SPEED;
			if (b->x >> 16 < o->v[1]) break;
			b->x = PX(o->v[1]);
			next = 1;
			break;
		}
		if (next)
		{
			b->state = b->state + 1 & 3;
			o->timer = 0;
		}
	}
	AnimTick(&b->a);
}

/* ===================================================================== */

void LabObject(OBJECT *o)
{
	switch (o->kind)
	{
	case OB_TUBE:		TubeTick(o); break;
	case OB_DINO:		DinoHeadTick(o); break;
	case OB_PISTON:		PistonTick(o); break;
	case OB_GLASS_BIT:	GlassBitTick(o); break;
	}
}

void LabObjectDraw(OBJECT *o, SPRITES *s)
{
	int		x = (o->b.x >> 16) - g_cam_x, y = (o->b.y >> 16) - g_cam_y;
	ANIM	light;

	if (o->b.a.frame < 0) return;
	switch (o->kind)
	{
	case OB_TUBE:
		if (o->v[1])								/* falls, and blinks at the end */
		{
			if (o->timer < 15 && (g_clock & 1)) return;
			SpriteTurned(&o->b.a, x, y, -o->v[2], s->clut[CL_GLASS], 0);
			return;
		}
		if (o->b.state == A_GLASS)
		{
			AnimStart(&light, s, A_LIGHT);
			AnimTick(&light);
			g_z = Z_INSIDE;
			SpriteDraw(&light, x, y, 0, s->clut[CL_GLASS], 0);
		}
		g_z = Z_TUBES;
		SpriteDraw(&o->b.a, x, y, 0, s->clut[CL_GLASS], o->b.state == A_GLASS);
		return;
	case OB_GLASS_BIT:
		if (o->timer < 12 ? g_clock & 2 : o->timer < 25 && (g_clock & 1)) return;
		SpriteTurned(&o->b.a, x, y, -o->v[2], s->clut[CL_GLASS], 2);
		return;
	case OB_DINO:
		if (!o->v[2]) return;
		g_z = Z_HEAD;
		SpriteDraw(&o->b.a, x, y, 0, s->clut[CL_HEAD], 0);
		return;
	case OB_PISTON:
		g_z = o->way & 1 ? Z_HEAD + 1 : Z_HEAD;
		SpriteDraw(&o->b.a, x, y, 0, s->clut[CL_STEEL], 0);
		return;
	}
}

void LabStart(void)
{
	flicker = flicker_time = pulse = pulse_time = 0;
	winged_clock = -1;
	dino = step = waited = seen = stopped = reached = turn = speed_x = speed_y = 0;
	neck_x = next_x = AWAY_X;
	neck_y = next_y = AWAY_Y;
	if (g_stage->number != STAGE_3_1) return;
	SetLights(0, 0, 256, L_USUAL);
	SetLights(1, 0, 256, L_GLASS);
}

void LabTick(void)
{
	HERO	*h = &g_hero;
	int		to = h->x >= PX(872) && h->x <= PX(1183) ? PX(656) : PX(784);

	if (h->x > PX(4944) && h->y < PX(192)) h->signs |= SIGN_AUTO;
	LightsTick();
	if (!stopped) DinoMoves();
	if (h->y < PX(368) && g_view_x > PX(2240)) g_left_limit = PX(2240);
	/* there is more below, but the camera does not show it here */
	if (Abs(g_bottom - to) < PX(4)) g_bottom = to;
	else g_bottom += g_bottom < to ? PX(4) : -PX(4);
}

/* before the layers are drawn */
void LabDraw(void)
{
	RECT	r;
	int		i;

	for (i = 0; i < 2; i++) if (changed[i])
	{
		setRECT(&r, 0, 241 + i, 256, 1);
		LoadImage(&r, (u_long *)lights[i]);
		changed[i] = 0;
	}
	g_stage->layer[2].x = neck_x >> 16;
	g_stage->layer[2].y = (neck_y >> 16) - (SCREEN_H - 224) / 2;
}
