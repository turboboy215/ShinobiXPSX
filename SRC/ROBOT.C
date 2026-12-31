/*
	ROBOT.C - the boss of stage 8-2, enemy 23. The original's routine is at 0x06076242.

	He is put together from up to seven pictures. Each of them hangs from another one, at a fixed
	distance and with an angle of its own, and moves to a new angle in a number of steps.
	On the right he aims a gun at the hero, or at the roof above him so that rocks fall down, or
	he walks to the left. On the left he walks back, or he lifts an iron ball on a long bar with
	electric current in it, runs after the hero, and swings the ball into the ground.
	In the end he falls to pieces.
*/
#include "GAME.H"

#define PX(n)		((n) << 16)

/* b.state, also the animation. The others are only pictures of parts, or weapons */
enum
{
	R_STANDS = 0, R_TURNS_LEFT = 1, R_TURNS_RIGHT = 2, R_ARM = 3, R_BAR = 4, R_BALL = 5, R_GUN = 6, R_BEAM = 7,
	R_FLASH = 8, R_CROUCHES = 9, R_WALKS = 10, R_GETS_UP = 11, R_CHEST = 12, R_DUST = 13, R_DUST_STOP = 14,
	R_LEANS = 15, R_BAR_GROWS = 16, R_CHASES = 17, R_BAR_SHRINKS = 18, R_STRAIGHTENS = 19, R_CURRENT = 20,
	R_PIECE = 21, R_FALLS = 25, R_SMOKE = 34, R_SPARK = 35, R_SWINGS = 36, R_BALL_BACK = 37, R_BROKEN = 38, R_GONE = 39,
	/* these are not states: Pose() makes something of them */
	R_BEGINS = 0x1000, R_AIMS = 0x1001, R_LOWERS = 0x1002, R_AIMS_UP = 0x1003
};

/* e->mode */
#define G_INTRO		1
#define G_SMOKES		2				/* smoke comes out of him */
#define G_AIMS		4

/* his ten sets of 16 colours: from dark to the usual one, and one with bright eyes */
#define USUAL		8
#define BRIGHT		9

/* his other colours in video memory */
#define CL_BODY		0
#define CL_BEAM		1
#define CL_DUST		2
#define CL_CURRENT	3
#define CL_SMOKE	4
#define CL_SPARK	5
#define CL_DARK		6

/* e->plan = what he does next, e->repeats = how often he still does it, e->timer, e->count = ticks he stands around,
   e->order = how far he is with a shot, e->told = how far he has fallen to pieces */

typedef struct { int x, y; short angle, anim, depth; } SPOT;		/* depth: more is nearer */
#define PARTS_MAX	7
static SPOT		now[PARTS_MAX], was[PARTS_MAX], to[PARTS_MAX];	/* was: one tick ago */
static short	parent[PARTS_MAX];		/* which part it hangs from, -1 = from none */
static short	hang_x[PARTS_MAX], hang_y[PARTS_MAX];	/* and where, in pixels */
static int		num_parts, steps;		/* steps: until they are where they go to */

static BODY		*shot, *current;				/* shot: what he has fired last, or the ball. 0 = nothing yet */
static int		long_bar;				/* fixed: how long the bar between arm and ball is */
static int		swing, swing_speed;
static int		last;					/* what he did before */
static int		shows_step;				/* the step of his last picture */
static int		aims;					/* R_AIMS or R_LOWERS */
static int		alive;					/* his health. His weapons ask for it */

static u_short	body[16], dark[16];		/* the colours he has now */
static int		new_colours;
static int		tone, shown;			/* which set they go to, and which one they have reached */
static int		blink, flash;

static ANIM		dust;
static struct { ANIM a; int on, place; } puff[3];
static int		puff_time, puff_place;

#define NUM_SPARKS	12
static struct { ANIM a; int on, x, y; } spark[NUM_SPARKS];

/* what he leaves behind while he walks */
#define NUM_IMAGES	8
typedef struct { short x, y; signed char anim, depth, step; u_char angle; } SHADOW;
static struct { short count, left; SHADOW part[PARTS_MAX - 2]; } image[NUM_IMAGES];
static int		image_time;

static int		roof_count, roof_place, roof_size;	/* RoofFalls */

static u_char	health[3] = { 35, 40, 45 };

static int Abs(int n) { return n < 0 ? -n : n; }
static int Left(ENEMY *e) { return (e->b.flags & F_LEFT) != 0; }

/* ---- colours ------------------------------------------------------------------------------- */

static u_short *Set(int n) { return (u_short *)((char *)g_stage + g_stage->boss_colours) + n * 16; }

/* the ball has the same colours, but darker */
static void MakeDark(void)
{
	int i, r, g, b;

	for (i = 1; i < 16; i++)
	{
		r = (body[i] & 31) - 7;
		g = (body[i] >> 5 & 31) - 4;
		b = (body[i] >> 10 & 31) - 4;
		dark[i] = (r < 0 ? 0 : r) | (g < 0 ? 0 : g) << 5 | (b < 0 ? 0 : b) << 10 | 0x8000;
	}
	dark[0] = 0;
}

static void ColoursFade(ENEMY *e)
{
	int ends = e->b.state == R_BROKEN || e->b.state == R_FALLS || e->b.state == R_GONE;

	if (shown != tone)
	{
		if (Towards(body, Set(tone), ends || (e->mode & G_INTRO) ? 1 : 4)) shown = tone;
		MakeDark();
		new_colours = 1;
	}
	if (ends || (e->mode & G_INTRO) || ++blink < 4) return;
	blink = 0;
	tone = tone == USUAL ? BRIGHT : USUAL;
}

/* After a hit he flashes. Returns 1 when that is over */
static int Flash(void)
{
	int i;

	if (flash > 11)
	{
		memcpy(body, Set(USUAL), sizeof(body));
		body[0] = 0;
		new_colours = 1;
		flash = 0;
		return 1;
	}
	if (++flash > 1 && (flash & 1)) return 0;
	if (flash == 1 || !(flash - 2 & 2)) for (i = 1; i < 16; i++) body[i] = 0xffff;
	else memcpy(body, Set(USUAL), sizeof(body));
	body[0] = 0;
	new_colours = 1;
	return 0;
}

/* ---- the parts ------------------------------------------------------------------------------- */

/* p is dx, dy (fixed) away from this one, in the direction it has */
static void Hang(ENEMY *e, SPOT *p, SPOT *from, int dx, int dy)
{
	int c = Cos(from->angle), s = Sin(from->angle), x = Mul(dx, c), y = Mul(dx, -s);

	if (Left(e)) { x = -x; y = -y; }
	x += from->x + Mul(dy, s);
	y += from->y + Mul(dy, c);
	p->x = x;
	p->y = y;
}

static void Looks(int i, int from, int angle, int anim, int depth)
{
	parent[i] = from;
	now[i].angle = angle;
	now[i].anim = anim;
	now[i].depth = depth;
}

static void HangsAt(int i, int x, int y)
{
	hang_x[i] = x;
	hang_y[i] = y;
}

static void Stay(int i)
{
	to[i].x = now[i].x;
	to[i].y = now[i].y;
	to[i].angle = now[i].angle;
}

/* the first one is always all of him that is not a part */
static void Whole(ENEMY *e, int anim)
{
	now[0].x = e->b.x;
	now[0].y = e->b.y;
	Looks(0, -1, 0, anim, 0);
	Stay(0);
}

/* all of them one step further */
static void PartsMove(ENEMY *e)
{
	SPOT	*p, next;
	int		i, d, turn;

	for (i = 0; i < num_parts; i++)
	{
		if (parent[i] < 0) continue;
		p = &now[i];
		next = *p;
		if (steps > 0)
		{
			Hang(e, &next, &now[parent[i]], PX(hang_x[i]), PX(hang_y[i]));
			if (p->angle != to[i].angle)			/* the shorter way around */
			{
				d = (to[i].angle & 255) - (p->angle & 255);
				turn = 256;
				if (Abs(d) < turn) turn = d;
				if (Abs(d - 256) < Abs(turn)) turn = d - 256;
				if (Abs(d + 256) < Abs(turn)) turn = d + 256;
				next.angle += turn / steps;
			}
		}
		else
		{
			next.x = to[i].x;
			next.y = to[i].y;
			next.angle = to[i].angle;
		}
		was[i] = *p;
		*p = next;
	}
	if (steps > 0) steps--;
}

static void ShadowsEnd(void)
{
	int i;

	image_time = 0;
	for (i = 0; i < NUM_IMAGES; i++) image[i].count = 0;
}

static int Times(void) { return (Rand() >> 6 & 0x7fff) % 5 + 1; }

/* the ten positions while he falls to pieces: steps, and the angles of the parts */
static void Fall(ENEMY *e, int n)
{
	static signed char	fall[25][8] =
	{
		{ 2, 0, 0, 0, 0, 0, 0, 0 }, { 50, 0, 0, 0, 0, 0, 0, 0 }, { 7, 0, 0, 0, 0, 0, 0, 0 }, { 7, 0, 0, 0, 0, 0, 0, 0 },
		{ 7, 0, 0, 0, 0, 0, 0, 0 }, { 7, 0, 0, 0, 0, 0, 0, 0 }, { 7, 0, 0, 0, 0, 0, 0, 0 }, { 7, 0, 0, 0, 0, 0, 0, 0 },
		{ 7, 0, 0, 0, 0, 0, 0, 0 }, { 7, 0, 0, 0, 0, 0, 0, 0 }, { 7, 0, 0, 0, 0, 0, 0, 0 }, { 7, 0, 0, 0, 0, 0, 0, 0 },
		{ 7, 0, 0, 0, 0, 0, 0, 0 }, { 15, 0, -32, 16, 0, -32, 0, 0 }, { 20, 0, -16, 32, 16, -32, 16, 0 },
		{ 5, 0, 0, 0, 16, -16, 32, -16 }, { 30, 0, -32, 0, 0, 0, -64, -64 }, { 20, 0, -48, 16, 0, 0, -64, -64 },
		{ 20, -16, -64, 0, 16, 0, -64, -64 }, { 30, -16, -64, 0, 16, 0, -64, -64 }, { 15, -32, -64, 16, 0, -16, -48, -48 },
		{ 5, -32, -64, 16, 16, 0, -80, -96 }, { 20, -32, -64, 0, -16, -16, -32, -32 }, { 20, -48, -64, -16, -16, -16, 0, 0 },
		{ 14, -64, -64, -64, -64, -64, 0, 0 }
	};
	int i;

	steps = fall[n][0];
	now[0].angle = Left(e) ? -fall[n][1] : fall[n][1];
	for (i = 1; i < 7; i++) to[i].angle = Left(e) ? -fall[n][i + 1] : fall[n][i + 1];
	Hang(e, &to[1], &now[0], PX(hang_x[1]), PX(hang_y[1]));
	for (i = 2; i < 7; i++) Hang(e, &to[i], &to[parent[i]], PX(hang_x[i]), PX(hang_y[i]));
}

static void Pose(ENEMY *e, int pose);

/* he aims at this height, where the hero is */
static void Aim(ENEMY *e, int pose, int y)
{
	Sound(SND_LIFT);
	Pose(e, R_STANDS);
	aims = R_AIMS;
	e->order = 0;
	if (e->plan != pose)
	{
		e->repeats = Times();
		e->plan = pose;
	}
	steps = 20;
	to[1].angle = AimAt((g_hero.x >> 16) - (now[1].x >> 16), y - (now[1].y >> 16)) - 128;
	HangsAt(1, -6, -111);
	HangsAt(2, -6, -111);
	HangsAt(3, 45, 0);
	e->mode |= G_AIMS;
}

/* what the parts are and where they go, for the next thing he does */
static void Pose(ENEMY *e, int pose)
{
	static signed char	smoke[13][3] =
	{
		{ 0, -1, 0 }, { 18, -8, 0 }, { -22, -16, 0 }, { 12, -28, 0 }, { -14, -34, 0 }, { 0, -46, 1 }, { 0, -57, 1 },
		{ 18, -64, 1 }, { -20, -75, 1 }, { 22, -86, 2 }, { -24, -96, 2 }, { 24, -110, 2 }, { -24, -128, 2 }
	};
	BODY	*b = &e->b;
	int		left = Left(e), i;

	switch (pose)
	{
	case R_STANDS:
		b->state = pose;
		e->count = 0;
		steps = 0;
		num_parts = 4;
		Whole(e, pose);
		if (left)
		{
			Looks(1, 0, 32, R_GUN, 2);
			Looks(2, 0, 32, R_ARM, -1);
			Looks(3, 2, 0, R_BALL, -2);
			now[1].x = now[2].x = b->x + PX(6);
			now[1].y = now[2].y = b->y - PX(111);
			Hang(e, &now[3], &now[2], PX(45), 0);
		}
		else
		{
			Looks(1, 0, 224, R_ARM, 1);
			Looks(2, 1, 0, R_BALL, 2);
			Looks(3, 0, 224, R_GUN, -1);
			now[1].x = now[3].x = b->x - PX(6);
			now[1].y = now[3].y = b->y - PX(111);
			Hang(e, &now[2], &now[1], PX(45), 0);
		}
		for (i = 1; i < 4; i++) Stay(i);
		break;
	case R_TURNS_RIGHT:
		b->flags &= ~F_LEFT;
	case R_TURNS_LEFT:
		Sound(SND_LIFT);
		b->state = pose;
		num_parts = 1;
		steps = 0;
		now[0].anim = pose;
		parent[0] = -1;
		break;
	case R_CROUCHES:
		if (left ? b->x < g_hero.x : b->x > g_hero.x)	/* he has to turn around first */
		{
			Pose(e, left ? R_TURNS_RIGHT : R_TURNS_LEFT);
			e->plan = pose;
			break;
		}
		Sound(SND_STONE);
		b->state = pose;
		num_parts = 5;
		steps = 15;
		now[0].anim = pose;
		parent[0] = -1;
		Looks(1, 0, 0, R_CHEST, -1);
		Looks(2, 1, left ? 32 : 224, R_GUN, left ? 2 : -2);
		Looks(3, 1, left ? 32 : 224, R_ARM, left ? -2 : 2);
		Looks(4, 3, 0, R_BALL, left ? -3 : 3);
		for (i = 1; i < 5; i++) Stay(i);
		to[1].angle = left ? 16 : 240;
		to[2].angle = to[3].angle = 0;
		ShadowsEnd();
		break;
	case R_WALKS:
		b->state = now[0].anim = pose;
		Sound(SND_CHAIN);
		break;
	case R_GETS_UP:
		Sound(SND_RAILS);
		b->state = now[0].anim = pose;
		to[1].angle = 0;
		steps = 20;
		to[2].angle = to[3].angle = left ? 32 : 224;
		break;
	case R_LEANS:
		Sound(SND_RAILS);
		Sound(SND_STONE);
		b->state = pose;
		num_parts = 5;
		e->repeats = Times();
		long_bar = PX(1);
		steps = 25;
		i = now[0].angle;
		Whole(e, pose);
		now[0].angle = to[0].angle = i;
		Looks(1, 0, 224, R_ARM, 1);
		Looks(2, 1, 0, R_BALL, 2);
		Looks(3, 0, 224, R_GUN, -1);
		Looks(4, 1, 224, R_BAR, 0);
		for (i = 1; i < 5; i++) Stay(i);
		to[1].angle = 64;
		break;
	case R_BAR_GROWS:
		b->state = now[0].anim = pose;
		/* Once he has fired a shot, the original takes that for the ball. Then the ball itself can not hurt */
		if (!shot) shot = StarThrow(STAR_IRON, 0, 0, 0, 0);
		if (StarAnim(shot, STAR_IRON) >= 0) { shot->x = now[2].x; shot->y = now[2].y; }
		break;
	case R_CHASES:
		Sound(SND_RAILS);
		b->state = now[0].anim = pose;
		ShadowsEnd();
		break;
	case R_SWINGS:
		Sound(SND_RAILS);
		b->state = now[0].anim = pose;
		steps = 0;
		now[1].angle &= 255;
		Stay(1);
		swing_speed = 0;
		swing = b->x >= g_hero.x;
		break;
	case R_BALL_BACK:
		Sound(SND_RAILS);
	case R_BAR_SHRINKS:
		b->state = now[0].anim = pose;
		break;
	case R_STRAIGHTENS:
		Sound(SND_STONE);
		b->state = now[0].anim = pose;
		steps = 30;
		to[1].angle = 224;
		break;
	case R_BROKEN:
		shows_step = b->a.step;
		for (i = 0; i < num_parts; i++)
		{
			parent[i] = -1;
			now[i].x = was[i].x;
			now[i].y = was[i].y;
			now[i].angle = was[i].angle;
		}
		Whole(e, b->state);
		b->state = pose;
		Effect(FX_DUST, b->x, b->y, 0, 0);
		break;
	case R_FALLS:
		b->state = pose;
		e->mode &= ~G_SMOKES;
		for (i = 0; i < 13; i++) Effect(FX_DUST, b->x + PX(smoke[i][0]), b->y + PX(smoke[i][1]), 0, smoke[i][2]);
		Sound(SND_FLOOR_BURNS);
		if (StarAnim(shot, STAR_IRON) >= 0) StarGone(shot);
		if (StarAnim(current, STAR_CURRENT) >= 0) StarGone(current);
		shot = current = 0;
		num_parts = 7;
		i = now[0].angle;
		Whole(e, pose);
		Looks(1, 0, 0, R_PIECE + 3, 0);
		Looks(2, 1, 0, R_PIECE + 2, -1);
		Looks(3, 2, 0, R_PIECE + 1, -2);
		Looks(4, 3, 0, R_PIECE, 0);
		Looks(5, 4, left ? 32 : 224, R_PIECE + 5, left ? -3 : 0);
		Looks(6, 4, left ? 32 : 224, R_PIECE + 6, left ? 0 : -3);
		HangsAt(1, 4, -12);
		HangsAt(2, 3, -29);
		HangsAt(3, -2, -31);
		HangsAt(4, 1, -27);
		HangsAt(5, -10, -13);
		HangsAt(6, -10, -13);
		e->told = 1;
		Fall(e, 0);
		for (i = 1; i < 7; i++) Hang(e, &now[i], &now[parent[i]], PX(hang_x[i]), PX(hang_y[i]));
		break;
	case R_GONE:
		b->state = pose;
		num_parts = 0;
		break;
	case R_BEGINS:
		Pose(e, R_STANDS);
		e->mode |= G_INTRO;
		break;
	case R_AIMS:
		Aim(e, pose, (g_hero.y >> 16) - 32);
		break;
	case R_AIMS_UP:
		Aim(e, pose, 16);
		break;
	case R_LOWERS:
		Sound(SND_LIFT);
		aims = pose;
		steps = 20;
		num_parts = 4;
		b->state = R_STANDS;
		Whole(e, R_STANDS);
		to[1].x = to[2].x = b->x + PX(6);
		to[1].y = to[2].y = b->y - PX(111);
		to[1].angle = to[2].angle = 32;
		Hang(e, &to[3], &to[2], PX(45), 0);
		to[3].angle = 0;
		parent[1] = parent[2] = 0;
		parent[3] = 2;
		HangsAt(1, -6, -111);
		HangsAt(2, -6, -111);
		HangsAt(3, 45, 0);
		break;
	}
}

/* In some of the pictures of his legs the rest of him has its own place */
static void PartsPlace(ENEMY *e)
{
	static signed char	crouch[7][2] = { { 2, -73 }, { 2, -71 }, { 2, -64 }, { 2, -54 }, { 1, -49 }, { 2, -49 }, { 2, -50 } };
	static signed char	walk[3][2] = { { 4, -49 }, { 4, -48 }, { 3, -50 } };
	static signed char	get_up[8][2] = { { 3, -50 }, { 2, -50 }, { 2, -49 }, { 1, -49 }, { 2, -54 }, { 2, -64 }, { 2, -71 }, { 2, -73 } };
	static signed char	lean[12][2] =
	{
		{ -5, -112 }, { -5, -110 }, { -6, -107 }, { -5, -104 }, { -5, -99 }, { -5, -91 }, { -5, -89 }, { -5, -87 }, { -5, -85 },
		{ -5, -83 }, { -5, -81 }, { -5, -79 }
	};
	BODY		*b = &e->b;
	int			n = b->a.step, i, far;
	signed char	*p;

	switch (b->state)
	{
	case R_CROUCHES:
	case R_WALKS:
	case R_GETS_UP:
		p = b->state == R_CROUCHES ? crouch[n] : b->state == R_WALKS ? walk[n] : get_up[n];
		now[1].x = b->x + PX(Left(e) ? -p[0] : p[0]);
		now[1].y = b->y + PX(p[1]);
		Hang(e, &now[2], &now[1], PX(-9), PX(-40));
		now[3].x = now[2].x;
		now[3].y = now[2].y;
		now[3].angle = now[2].angle;
		Hang(e, &now[4], &now[3], PX(45), 0);
		if (steps <= 0) for (i = 1; i < 5; i++) Stay(i);
		break;
	case R_LEANS:
	case R_STRAIGHTENS:
		p = b->state == R_LEANS ? lean[n] : lean[n < 10 ? 10 - n : 0];
		now[1].x = now[3].x = b->x + PX(p[0]);
		now[1].y = now[3].y = b->y + PX(p[1]);
		Hang(e, &now[2], &now[1], PX(45), 0);
		now[4].x = now[2].x;
		now[4].y = now[2].y;
		now[4].angle = now[1].angle;
		if (steps <= 0) for (i = 1; i < 5; i++) Stay(i);
		break;
	case R_CHASES:
	case R_BAR_SHRINKS:
	case R_SWINGS:
	case R_BALL_BACK:
		now[1].x = now[3].x = b->x - PX(5);
		now[1].y = now[3].y = b->y - PX(79);
		now[4].angle = now[1].angle;
	case R_BAR_GROWS:
		Hang(e, &now[4], &now[1], PX(28), PX(-1));
		far = PX(28) + long_bar * 8;
		Hang(e, &now[2], &now[1], far > PX(45) ? far : PX(45), 0);
		if (StarAnim(shot, STAR_IRON) >= 0) { shot->x = now[2].x; shot->y = now[2].y; }
		if (b->state != R_BAR_GROWS && StarAnim(current, STAR_CURRENT) >= 0)
		{
			current->x = now[1].x;
			current->y = now[1].y;
			((STAR *)current)->angle = now[1].angle;
		}
		break;
	}
}

/* ---- what he does ----------------------------------------------------------------------------- */

static void Choose(ENEMY *e)
{
	static short	left[3] = { R_AIMS, R_AIMS_UP, R_CROUCHES }, right[2] = { R_CROUCHES, R_LEANS };
	int				next;

	do
	{
		next = Left(e) ? left[(Rand() >> 5) % 3] : right[(Rand() >> 5) % 2];
	} while (next == last && next != R_CROUCHES);	/* not the same again, but he can always walk */
	last = next;
	Pose(e, next);
}

static void DustStart(ENEMY *e, int anim) { AnimStart(&dust, e->b.a.spr, anim); }

static void Shoots(ENEMY *e)
{
	Hang(e, &now[4], &now[1], PX(35), PX(-4));
	shot = StarThrow(STAR_BEAM, now[4].x, now[4].y, now[1].angle + 128, 0);
	e->order = shot ? 2 : 3;
}

static void Stands(ENEMY *e)
{
	if (!(e->mode & G_AIMS))
	{
		e->timer++;
		if (e->mode & G_INTRO)						/* he comes out of the dark */
		{
			if (e->timer < (tone ? 20 : 50)) return;
			e->timer = 0;
			if (++tone < USUAL) return;
			g_hero.signs &= ~SIGN_FROZEN;
			e->mode = (e->mode & ~G_INTRO) | G_SMOKES;
			return;
		}
		if (++e->count < 25) return;
		e->count = 0;
		if (e->repeats > 0 && e->plan != -1) Pose(e, e->plan);
		else
		{
			e->plan = -1;
			Choose(e);
		}
		return;
	}
	if (aims == R_LOWERS)
	{
		if (steps > 0) return;
		Pose(e, R_STANDS);
		e->mode &= ~G_AIMS;
		return;
	}
	if (steps > 0) { e->timer = 0; return; }
	switch (e->order)
	{
	case 0:		if (++e->timer >= 4) e->order++; break;
	case 1:		Shoots(e); break;
	case 2:		if (StarAnim(shot, STAR_BEAM) < 0) e->order++; break;
	case 3:		e->repeats--; Pose(e, R_LOWERS); break;
	}
}

static void Walks(ENEMY *e)
{
	BODY *b = &e->b;

	b->vx = Left(e) ? -0x3c000 : 0x3c000;
	if (Left(e) ? b->x > g_view_x + PX(24) : b->x < g_view_x + PX(296)) return;
	b->vx = 0;
	DustStart(e, R_DUST_STOP);
	Pose(e, R_GETS_UP);
}

/* runs after the hero, with the current in the bar */
static void Chases(ENEMY *e)
{
	BODY	*b = &e->b;
	int		sign = b->a.flags & 3;

	if (sign == 1)
	{
		b->a.flags &= ~3;
		if (!current) current = StarThrow(STAR_CURRENT, now[1].x, now[1].y, 64, 0);
	}
	else if (sign == 2)
	{
		if (Abs(b->x - g_hero.x) < PX(80))
		{
			b->vx = 0;
			DustStart(e, R_DUST_STOP);
			Pose(e, R_SWINGS);
		}
		else b->vx = b->x >= g_hero.x ? -0x1cc80 : 0x1cc80;
	}
}

/* the ball swings faster and faster, until it hits the ground */
static void Swings(ENEMY *e)
{
	static signed char	place[9][2] = { { 0, 0 }, { 3, 0 }, { -3, -1 }, { 6, -1 }, { -6, -2 }, { 8, -2 }, { -8, -2 }, { 10, -3 }, { -10, -3 } };
	int					i, hits = 0;

	if ((e->b.a.flags & 3) != 1) return;
	now[1].angle += swing_speed >> 5;
	if (swing ? (now[1].angle & 255) > 157 : now[1].angle < -29)
	{
		for (i = 0; i < 9; i++) RockBit(was[2].x, was[2].y, swing ? place[i][0] : -place[i][0], place[i][1], 0x26600, 0x4cc00);
		now[1].angle = swing ? 157 : -29;
		Sound(SND_BALL);
		hits = 1;
	}
	else swing_speed += (swing_speed >> 2) + (swing ? 1 : -1);
	Stay(1);
	if (!hits) return;
	g_shake = 1;
	Pose(e, R_BALL_BACK);
}

static void SparkStart(ENEMY *e, int anim, int x, int y)
{
	int i;

	for (i = 0; i < NUM_SPARKS; i++) if (!spark[i].on) break;
	if (i == NUM_SPARKS) return;
	spark[i].on = 1;
	spark[i].x = x;
	spark[i].y = y;
	AnimStart(&spark[i].a, e->b.a.spr, anim);
	if (anim == R_SPARK) Sound(SND_SPARK);
}

static void SparksTick(ENEMY *e)
{
	int i;

	for (i = 0; i < NUM_SPARKS; i++)
	{
		if (!spark[i].on) continue;
		if ((spark[i].a.flags & 3) == 1)
		{
			spark[i].a.flags &= ~3;
			SparkStart(e, R_SMOKE, spark[i].x, spark[i].y);
		}
		AnimTick(&spark[i].a);
		if (spark[i].a.ended) spark[i].on = 0;
	}
}

/* he is broken: explosions, and he shakes and flickers */
static void Breaks(ENEMY *e)
{
	int x, y;

	if (!(g_clock % 10))
	{
		Sound(Rand() & 0x8000 ? SND_FLOOR_BURNS : SND_BALL);
		y = e->b.y - (int)(Rand() & 0x7fffff);
		x = e->b.x - PX(16) + (int)(Rand() & 0x1fffff);
		Effect(FX_DUST, x, y, 0, 0);
	}
	if (!(g_clock % 30)) tone = tone == USUAL ? 2 : USUAL;
}

static void Falls(ENEMY *e)
{
	static signed char	place[21][2] =				/* of the sparks. The first four times there are none */
	{
		{ 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 10, -50 }, { -10, -20 }, { 0, -30 }, { 0, -60 }, { 14, -80 }, { -15, -30 },
		{ 0, -90 }, { 0, -10 }, { 0, -100 }, { 0, 0 }, { 0, -20 }, { 0, -40 }, { -10, -20 }, { -12, -30 }, { 12, -40 }, { 16, -50 }, { 8, -50 }
	};
	static signed char	smoke[36][2] =				/* six more every ten ticks */
	{
		{ 0, 0 }, { 16, -4 }, { 30, 2 }, { 50, 8 }, { 66, 0 }, { 80, 10 }, { -16, -20 }, { 10, -22 }, { 30, -18 }, { 50, -20 },
		{ 70, -26 }, { 90, -30 }, { 16, -50 }, { 42, -48 }, { 60, -52 }, { 68, -54 }, { 79, -48 }, { 88, -50 }, { 0, -70 }, { 16, -68 },
		{ 40, -66 }, { 60, -64 }, { 80, -69 }, { 92, -75 }, { -10, -90 }, { 17, -92 }, { 38, -88 }, { 50, -94 }, { 72, -92 }, { 90, -94 },
		{ 10, -112 }, { 24, -118 }, { 40, -110 }, { 60, -110 }, { 80, -116 }, { 90, -114 }
	};
	BODY				*b = &e->b;
	int					n = e->told, i, x;

	if (steps > 0) return;
	if (tone) tone--;
	if (n > 3 && n < 21) SparkStart(e, R_SPARK, b->x + PX(Left(e) ? -place[n][0] : place[n][0]), b->y + PX(place[n][1]));
	if (n < 25) Fall(e, n);
	if (++e->told != 26) return;
	for (i = 0; i < 36; i++)
	{
		x = Left(e) ? -smoke[i][0] : smoke[i][0];
		Effect(FX_DUST, b->x + PX(x), b->y + PX(smoke[i][1]), 0, i / 6 * 10);
	}
	Sound(SND_FLOOR_BURNS);
	Sound(SND_BALL);
	Pose(e, R_GONE);
}

/* an animation has ended */
static void Ended(ENEMY *e)
{
	BODY *b = &e->b;

	switch (b->state)
	{
	case R_TURNS_LEFT:		b->flags |= F_LEFT; Pose(e, e->plan); break;
	case R_TURNS_RIGHT:		Pose(e, e->plan); break;
	case R_CROUCHES:		DustStart(e, R_DUST); Pose(e, R_WALKS); break;
	case R_GETS_UP:			e->plan = R_STANDS; Pose(e, Left(e) ? R_TURNS_RIGHT : R_TURNS_LEFT); break;
	case R_LEANS:			Pose(e, R_BAR_GROWS); break;
	case R_STRAIGHTENS:		Pose(e, R_STANDS); break;
	case R_BALL_BACK:		Pose(e, --e->repeats > 0 ? R_CHASES : R_BAR_SHRINKS); break;
	case R_BROKEN:			Pose(e, R_FALLS); EnemyNewState(e); tone = USUAL; break;
	case R_GONE:			g_clear = 2; e->kind = 0; break;
	}
}

static void Acts(ENEMY *e)
{
	BODY	*b = &e->b;
	int		sign = b->a.flags & 3;

	switch (b->state)
	{
	case R_STANDS:		Stands(e); break;
	case R_WALKS:		Walks(e); break;
	case R_BAR_GROWS:
		long_bar += 0x2660;
		if (long_bar >= PX(10)) { DustStart(e, R_DUST); Pose(e, R_CHASES); }
		break;
	case R_CHASES:		Chases(e); break;
	case R_BAR_SHRINKS:
		if (sign == 1)
		{
			b->a.flags &= ~3;
			if (StarAnim(current, STAR_CURRENT) >= 0) StarGone(current);
			current = 0;
		}
		else if (sign == 2 && (long_bar -= 0x1330) <= PX(1))
		{
			if (StarAnim(shot, STAR_IRON) >= 0) StarGone(shot);
			shot = 0;
			Pose(e, R_STRAIGHTENS);
		}
		break;
	case R_SWINGS:		Swings(e); break;
	case R_BALL_BACK:
		if (sign != 1) break;
		b->a.flags &= ~3;
		g_shake = 0;
		to[1].angle = 64;
		steps = 50;
		break;
	case R_BROKEN:		Breaks(e); break;
	case R_FALLS:		Falls(e); break;
	}
}

static void Start(ENEMY *e)
{
	BODY *b = &e->b;

	b->x = PX(296);
	b->y = PX(304);
	b->flags = (b->flags & ~F_NEW) | F_LEFT | F_NOGRAVITY;
	e->mode = 0;
	bzero((u_char *)now, sizeof(now));
	bzero((u_char *)was, sizeof(was));
	bzero((u_char *)to, sizeof(to));
	bzero((u_char *)puff, sizeof(puff));
	bzero((u_char *)spark, sizeof(spark));
	Pose(e, R_BEGINS);
	AnimStart(&b->a, EnemySet(E_ROBOT), b->state);
	AnimStart(&dust, b->a.spr, R_DUST);
	b->health = health[g_level];
	e->timer = e->count = e->order = e->repeats = e->plan = e->told = 0;
	aims = R_AIMS;
	shot = current = 0;
	last = -1;
	long_bar = PX(1);
	swing = swing_speed = 0;
	puff_time = puff_place = 0;
	roof_count = roof_place = roof_size = 0;
	ShadowsEnd();
	memcpy(body, Set(0), sizeof(body));
	body[0] = 0;
	MakeDark();
	new_colours = 1;
	tone = blink = flash = 0;
	shown = -1;
	g_hero.signs |= SIGN_FROZEN;
}

static void SmokeTick(ENEMY *e)
{
	int i, s = e->b.state;

	if (s != R_BAR_GROWS && s != R_CHASES && s != R_WALKS && s != R_CROUCHES && ++puff_time > 14)
	{
		puff_time = 0;
		for (i = 0; i < 3; i++) if (!puff[i].on)
		{
			AnimStart(&puff[i].a, e->b.a.spr, R_SMOKE);
			puff[i].on = 1;
			puff[i].place = puff_place;
			puff_place = puff_place >= 2 ? 0 : puff_place + 1;
			break;
		}
	}
	for (i = 0; i < 3; i++) if (puff[i].on)
	{
		if (puff[i].a.ended) puff[i].on = 0;
		else AnimTick(&puff[i].a);
	}
}

/* every four ticks another image, and the older ones get weaker */
static void ShadowsTick(ENEMY *e)
{
	SHADOW	*s;
	int		i;

	if (++image_time <= 3) return;
	image_time = 0;
	for (i = NUM_IMAGES - 1; i > 0; i--) image[i] = image[i - 1];
	image[0].count = 0;
	if (e->b.state != R_WALKS) return;
	image[0].count = num_parts;
	image[0].left = Left(e);
	for (i = 0, s = image[0].part; i < num_parts; i++, s++)
	{
		s->x = (i ? now[i].x : e->b.x) >> 16;
		s->y = (i ? now[i].y : e->b.y) >> 16;
		s->angle = now[i].angle;
		s->anim = now[i].anim;
		s->depth = now[i].depth;
		s->step = i ? 0 : e->b.a.step;
	}
}

/* has he run into the hero, or the hero into him? */
static int Bumps(ENEMY *e)
{
	HERO *h = &g_hero;

	if (EnemyTouch(e, 1, 1)) return 1;
	if ((h->flags & F_HURT) || h->safe || (h->signs & (SIGN_AUTO | SIGN_FROZEN)) || !HitTest(&e->b, BOX_BODY, h, BOX_BODY)) return 0;
	HeroHurt(1, g_hit_x, 0);
	return 1;
}

void RobotTick(ENEMY *e)
{
	BODY *b = &e->b;

	if (b->flags & F_NEW) Start(e);
	g_boss_full = health[g_level];
	g_boss = b->health > 0 ? b->health : 0;
	PartsMove(e);
	if (b->state == R_BROKEN) e->way |= 0x4000;		/* the magic does not touch him any more */
	else
	{
		if (Bumps(e))
		{
			g_hero.flags &= ~F_LEFT;
			if (!Left(e)) g_hero.flags |= F_LEFT;
		}
		HeroHitsEnemy(e);
	}
	alive = b->health;
	if ((b->flags & F_HURT) && Flash())
	{
		b->flags &= ~F_HURT;
		if (b->health <= 0)
		{
			g_hero.signs |= SIGN_FROZEN;
			b->vx = 0;
			Pose(e, R_BROKEN);
			EnemyNewState(e);
			g_shake = 0;
		}
	}
	if (b->a.ended) Ended(e);
	else Acts(e);
	if (!e->kind) return;
	ColoursFade(e);
	BodyMove(b);
	EnemyNewState(e);
	e->show = 1;
	AnimTick(&b->a);
	PartsPlace(e);
	if (e->mode & G_SMOKES) SmokeTick(e);
	if (b->state == R_WALKS || b->state == R_GETS_UP)
	{
		if (!dust.ended) AnimTick(&dust);
		ShadowsTick(e);
	}
	SparksTick(e);
}

/* ---- his weapons ------------------------------------------------------------------------------ */

/* 65536 * a / b */
static int Ratio(int a, int b)
{
	u_long	n = Abs(a), d = Abs(b), r;
	int		i;

	r = n / d;
	n %= d;
	for (i = 0; i < 16; i++)
	{
		r <<= 1;
		n <<= 1;
		if (n >= d) { n -= d; r |= 1; }
	}
	return (a < 0) != (b < 0) ? -(int)r : r;
}

/* does this line go through the hero? It hurts, but he does not turn around */
static void LineHurts(STAR *s, int x2, int y2, int pause)
{
	HERO	*h = &g_hero;
	BOX		*k;
	int		x1 = s->b.x, y1 = s->b.y, low = x1 < x2 ? x1 : x2, high = x1 < x2 ? x2 : x1, dx = x2 - x1;
	int		n, left, right, top, bottom, a, b;

	if ((h->flags & F_HURT) || s->fade || h->safe || alive <= 0 || h->a.frame < 0) { if (s->fade) s->fade--; return; }
	k = BOXES(h->a.spr, h->a.frame);
	for (n = FRAMES(h->a.spr)[h->a.frame].boxes; n > 0; n--, k++)
	{
		if (k->kind != BOX_BODY && k->kind != BOX_WEAK) continue;
		left = h->x + PX(h->flags & F_LEFT ? -k->x0 : k->x0);
		right = h->x + PX(h->flags & F_LEFT ? -k->x1 : k->x1);
		if (left > right) { a = left; left = right; right = a; }
		top = h->y + PX(k->y0);
		bottom = h->y + PX(k->y1);
		if (top > bottom) { a = top; top = bottom; bottom = a; }
		if (dx && high >= left && low <= right)
		{
			/* how high it is at both sides of the area */
			a = y1 + Mul(y2 - y1, Ratio((left > low ? left : low) - x1, dx));
			b = y1 + Mul(y2 - y1, Ratio((right < high ? right : high) - x1, dx));
			if ((a >= top || b >= top) && (a <= bottom || b <= bottom)) break;
		}
		if (s->kind == STAR_CURRENT)
		{
			if (!dx && low >= left && low <= right && (y1 > y2 ? y1 : y2) >= top && (y1 < y2 ? y1 : y2) <= bottom) break;
		}
		else if (!(dx & ~0xffff) && y2 > top && y2 < bottom) break;		/* straight up: the original forgets to look at x */
	}
	if (!n) return;
	if (!(h->signs & (SIGN_AUTO | SIGN_FROZEN))) HeroHurt(2, h->flags & F_LEFT ? h->x - 1 : h->x, 0);
	s->fade = pause;
}

/* a bit of rock. In the original two routines do this, with these two speeds */
void RockBit(int x, int y, int dx, int dy, int speed, int up)
{
	OBJECT *o = ObjectAdd(OB_ROCK_BIT, x + PX(dx), y + PX(dy), 0, ITEM_NONE);

	if (!o) return;
	o->b.vx = dx * 0x2000;
	o->b.vy = Mul(speed, Sin(AimAt(dx, dy))) + up;
}

/* rocks come down from the roof. roof_count, roof_place and roof_size go on from the last time */
static void RoofFalls(int x)
{
	static u_char		many[8] = { 5, 6, 7, 6, 5, 7, 6, 6 };
	static signed char	place[15][2] =				/* how far away, and how many ticks later */
	{
		{ 0, 0 }, { 16, 5 }, { -18, 6 }, { 32, 2 }, { -36, 1 }, { 3, 5 }, { 20, 0 }, { -14, 2 }, { 36, 1 }, { -28, 6 }, { -3, 0 },
		{ 14, 5 }, { -20, 4 }, { 32, 1 }, { -40, 6 }
	};
	STAR				*s;
	int					n = many[roof_count];

	roof_count = roof_count + 1 & 7;
	for (; n > 0; n--)
	{
		s = (STAR *)StarThrow(STAR_ROCK, x + PX(place[roof_place][0]), 0, 0, 0);
		if (s)
		{
			s->over = place[roof_place][1];
			s->b.state = roof_size;
			roof_size = (roof_size + 1) % 3;
		}
		roof_place = (roof_place + 1) % 15;
	}
}

/* s->over = its age, vx = how long it is (65536 = 8 pixels), s->fire = only the flash where one ended */
void RayTick(STAR *s)
{
	static signed char	place[7][2] = { { 0, -5 }, { 3, 0 }, { -6, -10 }, { 8, -12 }, { -10, -14 }, { 12, -16 }, { -14, -18 } };
	BODY				*b = &s->b;
	int					x, y, edge, i;

	if (b->flags & F_NEW)
	{
		AnimStart(&b->a, EnemySet(E_ROBOT), s->fire ? R_FLASH : R_BEAM);
		b->flags &= ~F_NEW;
		b->vx = 0x11000;
		s->over = s->fire ? 25 : 0;
	}
	if (s->fire)
	{
		if (--s->over <= 0) s->used = 0;
		else AnimTick(&b->a);
		return;
	}
	if (s->over > 25) b->vx += 0x1cc80;
	else if (++s->over > 25) Sound(SND_BEAM);
	x = b->x + Mul(b->vx, Cos(s->angle)) * 8;
	y = b->y - Mul(b->vx, Sin(s->angle)) * 8;
	if (x < g_view_x - PX(160) || x > g_view_x + PX(480) || y < g_view_y - PX(160) || y > g_view_y + PX(384)) { s->used = 0; return; }
	LineHurts(s, x, y, 20);
	edge = y & ~0x7ffff;							/* 8 pixels */
	if (StageTouch(x, edge) & (T_ROOF | T_FLOOR))
	{
		x = b->x + (y == b->y ? 0 : Mul(x - b->x, Ratio(edge - b->y, y - b->y)));
		if (edge < PX(128))
		{
			RoofFalls(x);
			edge += PX(8);
		}
		else
		{
			for (i = 0; i < 7; i++) RockBit(x, edge, place[i][0], place[i][1], 0x26600, 0x4cc00);
			edge -= PX(8);
		}
		Sound(SND_CRATE);
		b = StarThrow(STAR_BEAM, x, edge, 0, 0);
		if (b) ((STAR *)b)->fire = 1;
		s->used = 0;
		return;
	}
	AnimTick(&b->a);
}

/* in the bar between his arm and the ball */
void CurrentTick(STAR *s)
{
	BODY *b = &s->b;

	if (b->flags & F_NEW)
	{
		AnimStart(&b->a, EnemySet(E_ROBOT), R_CURRENT);
		b->flags &= ~F_NEW;
	}
	if (!(g_clock % 7)) Sound(SND_SPARK);
	LineHurts(s, b->x + Mul(PX(94), Cos(s->angle)), b->y - Mul(PX(94), Sin(s->angle)), 17);
	AnimTick(&b->a);
}

/* What these two do to the hero. Returns 0 = nothing, 2 = his sword met it, 3 = his guard, 4 = it hurt him */
static int Meets(STAR *s, int can_guard)
{
	HERO *h = &g_hero;

	if (HitTest(h, BOX_WEAPON, &s->b, BOX_WEAPON))
	{
		Sound(SND_CLANK);
		return 2;
	}
	if (can_guard && HitTest(h, BOX_GUARD, &s->b, BOX_WEAPON))
	{
		Effect(FX_CLANK, g_hit_x, g_hit_y, (h->flags & F_LEFT) != 0, 0);
		Sound(SND_CLANK);
		h->signs |= SIGN_GUARDED;
		return 3;
	}
	if ((h->flags & F_HURT) || h->safe || (h->signs & (SIGN_AUTO | SIGN_FROZEN))) return 0;
	if (!HitTest(h, BOX_WEAK, &s->b, BOX_WEAPON) && !HitTest(h, BOX_BODY, &s->b, BOX_WEAPON)) return 0;
	Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
	WeaponHurts(1, g_hit_x, 0);
	return 4;
}

/* the ball, which is a part of him. This is only what it hurts */
void IronTick(STAR *s)
{
	if (s->b.flags & F_NEW)
	{
		AnimStart(&s->b.a, EnemySet(E_ROBOT), R_BALL);
		s->b.flags &= ~F_NEW;
	}
	if (alive > 0 && Meets(s, 1) == 3) s->used = 0;
	AnimTick(&s->b.a);
}

/* a rock from the roof. s->over = ticks until it falls */
void RoofRockTick(STAR *s)
{
	static signed char	big[11][2] = { { 0, 0 }, { 5, 0 }, { -8, 0 }, { 16, 0 }, { -14, 0 }, { 2, -12 }, { 9, -10 }, { -10, -14 }, { -2, 16 }, { 10, 14 }, { -16, 16 } };
	static signed char	middle[6][2] = { { 0, -4 }, { 5, -6 }, { -8, -8 }, { 2, 6 }, { -8, 8 }, { 10, 10 } };
	static signed char	small[3][2] = { { 0, 0 }, { 5, 2 }, { -8, -2 } };
	BODY				*b = &s->b;
	signed char			(*p)[2] = b->state == 0 ? big : b->state == 1 ? middle : small;
	int					n = b->state == 0 ? 11 : b->state == 1 ? 6 : 3;

	if (b->flags & F_NEW)
	{
		AnimStart(&b->a, StageSet(SET_OBJECTS), b->state);
		b->flags &= ~F_NEW;
		b->vy = 0;
	}
	if (s->over) { s->over--; return; }
	g_shake = 1;
	b->y -= b->vy;
	b->vy -= 0x6f00;
	if (b->vy < -PX(12)) b->vy = -PX(12);
	if ((b->y > PX(256) && (StageTouch(b->x, b->y) & 15) == 15) || Meets(s, 0))
	{
		if (!SoundPlays(SND_BALL)) Sound(SND_BALL);
		for (; n > 0; n--, p++) RockBit(b->x, b->y, (*p)[0], (*p)[1], 0x20000, 0x20000);
		s->used = 0;
	}
	else if (b->y > g_bottom) s->used = 0;
	if (!s->used) { if (!StarsOf(STAR_ROCK)) g_shake = 0; }
	else AnimTick(&b->a);
}

/* o->timer = its angle */
void RockBitTick(OBJECT *o)
{
	BODY *b = &o->b;

	if (b->flags & F_NEW) ObjStart(o, 3 + (Rand() >> 4) % 3, 0);
	if (b->a.ended) { o->kind = 0; return; }
	b->x += b->vx;
	b->y -= b->vy;
	b->vy -= 0x6f00;
	o->timer += b->vx > 0 ? -4 : 4;
	AnimTick(&b->a);
}

/* ---- drawing --------------------------------------------------------------------------------- */
/* What the original shows on every second tick is half see-through here. What is added last is
   behind the others, so the nearest parts come first */

void RockBitDraw(OBJECT *o, int x, int y)
{
	if (o->b.a.spr) SpriteTurned(&o->b.a, x, y, -o->timer & 255, o->b.a.spr->clut[0], o->b.a.flags & 3);
}

void RobotStarDraw(STAR *s, int x, int y)
{
	SPRITES *set = s->b.a.spr;

	if (!set) return;
	if (s->kind == STAR_ROCK)
	{
		g_z = Z_BEHIND;
		if (!s->over) SpriteDraw(&s->b.a, x, y, 0, set->clut[0], 0);
	}
	else if (s->kind == STAR_CURRENT)
	{
		g_z = Z_NEAR + 1;
		SpriteFree(&s->b.a, x, y, 0, ONE * 3 / 4, ONE, -s->angle & 255, set->clut[CL_CURRENT], 0);
	}
	else if (s->kind == STAR_BEAM)
	{
		g_z = s->fire ? Z_SPRITES : Z_NEAR;
		SpriteFree(&s->b.a, x, y, 0, s->fire ? ONE : s->b.vx >> 4, ONE, s->fire ? 0 : -s->angle & 255, set->clut[CL_BEAM], 0);
	}
	g_z = Z_SPRITES;
}

static void Part(SPRITES *s, int anim, int step, int x, int y, int left, int angle, int clut, int fade)
{
	ANIM a;

	AnimStart(&a, s, anim);
	a.step = step;
	AnimTick(&a);
	SpriteFree(&a, x - g_cam_x, y - g_cam_y, left, anim == R_BAR ? long_bar >> 4 : ONE, ONE, -angle & 255, s->clut[clut], fade);
}

static void ShadowsDraw(SPRITES *s)
{
	SHADOW	*p;
	int		i, k, depth;

	g_z = Z_BEHIND;
	for (i = 0; i < NUM_IMAGES; i++)
		for (depth = 2; depth >= -2; depth--)
			for (k = 0, p = image[i].part; k < image[i].count; k++, p++)
				if (p->depth == depth && p->anim != R_BALL && p->anim != R_BAR)
					Part(s, p->anim, p->step, p->x, p->y, image[i].left, p->angle, CL_BODY, i >> 1);
}

void RobotDraw(ENEMY *e)
{
	static short	place[3][2] = { { 17, 127 }, { -12, 102 }, { -9, 12 } };		/* of the smoke */
	BODY			*b = &e->b;
	SPRITES			*s = b->a.spr;
	SPOT			*p;
	int				x = (b->x >> 16) - g_cam_x, y = (b->y >> 16) - g_cam_y, left = Left(e), i, depth, broken = b->state == R_BROKEN;

	if (new_colours)
	{
		ColoursPut(s->clut[CL_BODY], body);
		ColoursPut(s->clut[CL_DARK], dark);
		new_colours = 0;
	}
	g_z = Z_NEAR + 2;
	for (i = 0; i < NUM_SPARKS; i++) if (spark[i].on)
		SpriteDraw(&spark[i].a, (spark[i].x >> 16) - g_cam_x, (spark[i].y >> 16) - g_cam_y, 0,
			s->clut[spark[i].a.anim == R_SMOKE ? CL_SMOKE : CL_SPARK], spark[i].a.anim == R_SMOKE);
	g_z = Z_NEAR + 1;
	if (e->mode & G_SMOKES) for (i = 0; i < 3; i++) if (puff[i].on)
		SpriteDraw(&puff[i].a, x + (left ? place[puff[i].place][0] : -place[puff[i].place][0]), y - place[puff[i].place][1], left, s->clut[CL_SMOKE], 1);
	if ((b->state == R_WALKS || b->state == R_GETS_UP) && !dust.ended) SpriteDraw(&dust, x, y, b->vx < 0, s->clut[CL_DUST], 1);
	x = broken ? g_clock & 2 : 0;					/* he shakes */
	for (depth = 3; depth >= -3; depth--)
	{
		g_z = depth > 0 ? Z_NEAR : depth < 0 ? Z_BEHIND : Z_SPRITES;
		for (i = num_parts - 1; i >= 0; i--)
		{
			p = &now[i];
			if (p->depth != depth || (p->anim == b->state && b->state != R_FALLS)) continue;
			Part(s, p->anim, broken && !i ? shows_step : 0, (p->x >> 16) + x, p->y >> 16, p->anim != R_BALL && left, p->angle,
				p->anim == R_BALL && left && !(b->flags & F_HURT) ? CL_DARK : CL_BODY, 0);
		}
		if (!depth && b->state != R_FALLS && !broken && b->state != R_GONE)
			SpriteDraw(&b->a, (b->x >> 16) - g_cam_x, y, left, s->clut[CL_BODY], 0);
	}
	if (b->state == R_WALKS || b->state == R_GETS_UP) ShadowsDraw(s);
	g_z = Z_SPRITES;
}
