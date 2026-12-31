/*
	HERO.C - the player: movement, and drawing him.

	The movement follows the original program's rules and numbers exactly. Each
	tick goes like this, in the same order as the original:
	  1. Think   : the buttons may change what the hero is doing (his "state")
	  2. DoState : what the state itself does, and what comes after it
	  3. Steer   : left and right
	  4. Move    : speed, gravity and the ground
	  5. AnimTick: the state's number is also its animation's number

	Positions and speeds are 16.16 fixed point, in pixels per tick. The European
	game does 50 ticks a second, so its numbers are used as they are.
	vy is positive going UP, as in the original.

	The pictures: 491 of them, 1.8 MB, so they stay packed in main memory. Only
	the one being shown is unpacked and sent to video memory. There are two
	places for it: one is being drawn while the other is being filled.

	His magic is in MAGIC.C. While he uses it he only thinks and is animated.
*/
#include "GAME.H"

#define HERO_BYTES	(664*1024)
#define SPR_BYTES	(28*1024)

/* ---- the original's numbers (65536 = 1 pixel per tick) --------------- */
#define SPEED_WALK		0x2b200		/* 2.7  = 135 pixels a second */
#define SPEED_RUN		0x43280		/* 4.2  = 210 */
#define SPEED_RUN_AIR	0x34c40		/* 3.3  = 165 */
#define SPEED_GUARD		0x21940		/* 2.1  = 105 */
#define SPEED_CROUCH	0x0e640		/* 0.9  = 45 */
#define JUMP_RUN		0x73200		/* 7.2 up */
#define JUMP_STAND		(JUMP_RUN - 0x9980)
#define JUMP_SOMERSAULT	0x94000
#define JUMP_WALL		0x5ff00
#define SPEED_WALL		0x39900
#define GRAVITY			0x06f00
#define JUMP_TICKS		10			/* holding the button keeps him rising this long */
#define DOUBLE_TAP		13			/* ticks */
#define SPEED_STAR		0x77ec0		/* his shuriken: 7.5 */
#define SAFE_TICKS		80			/* after being hit */
#define EARLY_JUMP		8			/* a jump pressed this soon before landing counts */

/* ---- states ---------------------------------------------------------- */
enum
{
	S_STAND = 0, S_WALK = 1, S_RUN = 2,
	S_SLASH1 = 4, S_SLASH2 = 5, S_SLASH3 = 28, S_SLASH_SIDE = 35, S_SLASH_UP = 36,
	S_SOMERSAULT = 6, S_SOMERSAULT_SLASH = 23,
	S_THROW = 7, S_CROUCH_THROW = 11, S_AIR_THROW = 14, S_HANG_THROW = 25,
	S_CRAWL = 8, S_CROUCH_SLASH = 9, S_CROUCH_SLASH2 = 50, S_CROUCH_SLASH_SIDE = 49,
	S_AIR_SLASH = 12, S_AIR_SLASH_UP = 13, S_AIR_KICK = 60, S_AIR_AFTER = 61,
	S_GUARD_WALK = 15, S_CROUCH_GUARD_WALK = 16,
	S_HANG_MOVE = 17, S_DIVE = 22, S_BOUNCE = 77,
	S_HANG_SLASH = 24, S_HANG_SLASH_DOWN = 73, S_HANG_SLASH_SIDE = 72,
	S_WALL_JUMP = 26, S_RUN_SLASH = 27,
	S_BREATHE = 29, S_FIDGET = 30,
	S_READY = 31, S_GUARD_UP = 32, S_GUARD = 33, S_GUARD_DOWN = 34,
	S_DASH = 37, S_DASH_SLASH = 78,
	S_CHANGE = 39,									/* stand <-> crouch */
	S_CROUCH = 40,
	S_CROUCH_GUARD_UP = 45, S_CROUCH_GUARD = 46, S_CROUCH_GUARD_DOWN = 47, S_CROUCH_READY = 48,
	S_JUMP_START = 52, S_RUN_JUMP_START = 54,
	S_TOP = 53, S_RISE = 55, S_RUN_TOP = 56, S_RUN_RISE = 57, S_FALL = 58, S_LAND = 59,
	S_HANG = 64, S_HANG_BREATHE = 65, S_HANG_FIDGET = 66,
	S_HANG_GUARD_UP = 67, S_HANG_GUARD = 68, S_HANG_GUARD_DOWN = 69, S_HANG_READY = 71,
	S_EDGE = 79,
	S_CAST = 21, S_CROUCH_CAST = 44, S_AIR_CAST = 62, S_HANG_CAST = 74,	/* the pose for his magic */
	S_FIRE_LEAP = 80,								/* only with the burning sword: jump + slash while running */
	S_HURT = 18, S_CROUCH_HURT = 41, S_HANG_HURT = 75,
	S_DEAD = 19, S_CROUCH_DEAD = 42, S_AIR_DEAD = 63,
	S_GUARD_HIT = 38, S_CROUCH_GUARD_HIT = 51, S_HANG_GUARD_HIT = 70
};

/* ---- anim.flags that the pictures set --------------------------------- */
#define A_ANY		0x000f

/* ---- buttons --------------------------------------------------------- */
#define B_SIDE		(PAD_LEFT | PAD_RIGHT)
#define B_SLASH		g_slash
#define B_JUMP		g_jump
#define B_THROW		g_throw
#define B_GUARD		(PAD_R1 | PAD_L1)
#define B_MAGIC		PAD_TRI

HERO	g_hero;
int		g_unpacks;

static u_long	hero_dat[HERO_BYTES/4];
static u_long	hero_spr[SPR_BYTES/4];
static u_short	picture[4096 + 7680 + 32];		/* the packer may look back 4096 words, into zeros */
static int		slot, slot_tex = -1;
static TEX		*guest;						/* which picture of the magic is in the free one of the two places */

static int	held, hit, hit_before;		/* buttons now, pressed just now, pressed the tick before */
static int	combo;						/* bit 0: go on with the 2nd slash, bit 1: the 3rd */
static int	no_steer;					/* the dash can not be steered */
static int	idle;						/* ticks he has done nothing */
static int	fidget_every;				/* ticks between moves while waiting */
static int	still;						/* ticks since the D-pad was let go while walking */
static int	tap, tap_left;				/* ticks since he began to walk, and which way */
static int	command, command_ticks;		/* how far into up, up+side, side (the dash) */
int			g_vine;
static int	early_air, early_jump;		/* time in the air: at the end, and at the last jump press */
static int	jump_over;					/* the button was let go: no more rising */
static int	crushed;					/* ticks he is stuck between two things */

/* where he was on the last 64 ticks, for the images of the shield */
#define TRAIL		64
static short	trail[TRAIL][2];
static int		trail_at;

/* ===================================================================== */

static void Move(void)
{
	HERO	*h = &g_hero;
	int		height, sx, sy;

	/* he can not leave the screen at the sides or the top */
	sx = h->x - g_view_x;
	sy = h->y - g_view_y;
	if (sx < 16 << 16) BodyCarry(h, (16 << 16) - sx, 0);
	if (sx > 304 << 16) BodyCarry(h, (304 << 16) - sx, 0);
	if (sy < 24 << 16 && !g_open_top) { BodyCarry(h, 0, sy - (24 << 16)); h->vy = -1; }

	BodyMove(h);

	height = 9;										/* 72 pixels */
	if (h->flags & F_CROUCH) height = 6;
	if (h->flags & F_SPIN) height = 8;
	if (h->state == S_DASH && h->a.step < 13) height = 6;
	if (h->state == S_DEAD) height = 6;
	h->height = height;
	BodyGround(h, 4, height);
	if (h->flags & F_LANDED) { h->flags &= ~F_BOUNCE; Sound(SND_LAND); }
}

/* ===================================================================== */
/* fighting                                                               */

/* which kind of slash he is doing, 6 = none. The enemies die differently */
int HeroSlash(void)
{
	switch (g_hero.state)
	{
	case S_SLASH2: case S_AIR_SLASH_UP: case S_RUN_SLASH: case 10:
		return 0;
	case S_SLASH1: case S_CROUCH_SLASH: case S_AIR_SLASH: case S_HANG_SLASH: case S_SLASH3:
		return 1;
	case S_SLASH_UP: case S_CROUCH_SLASH2: case S_AIR_KICK: case S_HANG_SLASH_DOWN:
		return 2;
	case S_SOMERSAULT_SLASH: case S_FIRE_LEAP:
		return 3;
	case S_SLASH_SIDE: case S_CROUCH_SLASH_SIDE: case S_HANG_SLASH_SIDE: case S_DASH_SLASH:
		return 4;
	case S_DIVE: case S_BOUNCE:
		return 5;
	}
	return 6;
}

/* the sword stops at a wall: is there one anywhere along its lower edge? */
int HeroSwordAt(int layer, int *at_x, int *at_y)
{
	HERO	*h = &g_hero;
	BOX		*k;
	int		n, x, y, x0 = 127, x1 = -128, y1 = -128;

	if (h->a.frame < 0) return 0;
	k = BOXES(h->a.spr, h->a.frame);
	for (n = FRAMES(h->a.spr)[h->a.frame].boxes; n > 0; n--, k++)
	{
		if (k->kind != BOX_WEAPON) continue;
		if (k->x0 < x0) x0 = k->x0;
		if (k->x1 > x1) x1 = k->x1;
		if (k->y1 > y1) y1 = k->y1;
	}
	y = h->y + (y1 << 16);
	x = h->x + (h->flags & F_LEFT ? -(x1 << 16) : x0 << 16);
	for (n = (x1 - x0 + 4) / 8; n > 0; n--, x += 8 << 16)
	{
		if (!(LayerTouch(layer, x, y) & (T_LEFT | T_RIGHT))) continue;
		*at_x = x;
		*at_y = y;
		return 1;
	}
	return 0;
}

static int SwordMeetsWall(void)
{
	int x, y;

	if (!HeroSwordAt(g_stage->ground, &x, &y)) return 0;
	Effect(FX_WALL, x + (4 << 16), y + (4 << 16), (g_hero.flags & F_LEFT) != 0, 0);
	Sound(SND_CLANK);
	return 1;
}

/* something got through at from_x */
void HeroHurt(int damage, int from_x, int small)
{
	HERO *h = &g_hero;

	if (MagicShield()) MagicStops(damage);
	else
	{
		h->flags &= ~F_LEFT;						/* he turns to it */
		if (h->x > from_x) h->flags |= F_LEFT;
		if (MagicSword()) MagicWeaker(damage);
		if (!CHEAT_HEALTH) h->health -= damage;
		h->flags |= F_HURT;
	}
	if (small) h->signs |= SIGN_SMALL;				/* no hop */
}

/* eight shurikens in a fan: from the somersault, or during the dash */
static void ThrowAround(void)
{
	static u_char	fan[8] = { 0, 9, 18, 27, 36, 45, 54, 64 };
	HERO			*h = &g_hero;
	int				i, angle, left = (h->flags & F_LEFT) != 0;

	if (h->state == S_DASH) angle = held & PAD_UP ? 32 : left ? 64 : 0;
	else angle = held & PAD_DOWN ? 160 : left ? 128 : 192;
	BonusThrown();
	for (i = 0; i < 8; i++) StarThrow(STAR_HERO, h->x, h->y - 0x180000, angle + fan[i], SPEED_STAR);
	Sound(SND_THROW_ALL);
	if (!CHEAT_KNIVES) h->stars -= 8;
	if (h->stars < 0) h->stars = 0;
}

/* ===================================================================== */
/* what the buttons do                                                    */

/* standing half over an edge without moving, he slips off it */
static int SlipOff(void)
{
	HERO	*h = &g_hero;
	int		kinds, n;

	if (g_frozen) return 0;
	n = TouchBelow(h->x, h->y, 5, &kinds);
	if ((n == 1 || n == 2) && (!(held & B_SIDE) || (h->flags & F_CROUCH)))
		h->slide += h->flags & F_LEFT ? -0x20000 : 0x20000;
	return n;
}

/* some moves would carry him off the cart in stage 5-1 */
static int OnCart(void)
{
	return g_stage->number == STAGE_5_1 && (g_hero.touch & T_ONTOP);
}

/* a jump from the ground. Down + jump goes through a thin floor instead */
static int TryJump(void)
{
	HERO	*h = &g_hero;
	int		ago = early_air - early_jump;

	if (!(hit & B_JUMP) && !(early_jump && ago > 0 && ago < EARLY_JUMP)) return 0;
	if (h->state == S_JUMP_START || h->state == S_RUN_JUMP_START || (h->touch & T_LOW)) return 0;
	h->flags &= ~(F_HANG | F_CROUCH);
	if ((held & PAD_DOWN) && (h->touch & (T_THIN | T_ONEWAY)))
	{
		h->flags |= F_DROP;
		h->touch &= ~T_ONTOP;
		h->old_touch &= ~T_ONTOP;
		h->touch &= ~T_ONTOP;
		h->vy -= 0x8000;
		return 1;
	}
	h->state = h->old_state == S_RUN ? S_RUN_JUMP_START : S_JUMP_START;
	h->air = 0;
	early_jump = 0;
	return 1;
}

/* the dive with the sword bounces back up */
static int TryBounce(void)
{
	HERO *h = &g_hero;

	if (h->state != S_DIVE || !((h->flags & F_LANDED) || (h->signs & SIGN_HIT))) return 0;
	h->flags |= F_BOUNCE | F_JUMP | F_NOGRAVITY;
	h->state = S_BOUNCE;
	Sound(SND_BOUNCE);
	h->air = 0;
	early_jump = 0;
	h->vy = JUMP_RUN;
	return 1;
}

/* is it time for one of the waiting moves? */
static int TimeToFidget(void)
{
	if (idle % fidget_every) return 0;
	fidget_every = fidget_every > 64 ? 32 + ((Rand() >> 8) % 5) * 96 : 180;
	return 1;
}

static void WatchForDash(void)
{
	int s = g_hero.state, d = held & (B_SIDE | PAD_UP | PAD_DOWN);

	if (!(s == S_STAND || s == S_BREATHE || s == S_FIDGET || s == S_WALK || s == S_EDGE || s == S_READY) ||
		command_ticks >= 16)
	{
		command = command_ticks = 0;
		return;
	}
	if (command == 0)
	{
		if (d == PAD_UP) command = 1;
		return;
	}
	command_ticks++;
	if (command == 1 && (d & B_SIDE) && (d & PAD_UP)) { command = 2; command_ticks = 0; }
	else if (command == 2 && (d == PAD_LEFT || d == PAD_RIGHT)) { command = 3; command_ticks = 0; }
}

static void ThinkStanding(void)
{
	HERO	*h = &g_hero;
	int		s, calm, both;

	SlipOff();
	s = h->state;
	calm = s == S_STAND || s == S_BREATHE || s == S_FIDGET || s == S_EDGE;
	if (calm || (s == S_WALK && still)) { if (idle < 0x7fff) idle++; }
	else idle = 0;

	if (h->flags & F_HURT)
	{
		if (s != S_HURT && s != S_DEAD)
		{
			h->state = S_HURT;
			h->flags &= ~F_JUMP;
			if (!(h->signs & SIGN_SMALL)) h->vy = 0x30000;
		}
		if (h->health <= 0 && h->state != S_DEAD) { h->state = S_DEAD; h->vy = 0; h->flags &= ~F_JUMP; }
		h->flags &= ~F_HANG;
		return;
	}
	if (s == S_CAST || MagicBegins(S_CAST, hit & B_MAGIC)) return;
	if (TryBounce()) return;
	if (s == S_FIRE_LEAP) return;
	both = B_SLASH | B_JUMP;
	if ((s == S_RUN || h->old_state == S_RUN_SLASH || (h->flags & F_RUN)) && ((hit | hit_before) & both) == both && MagicSword())
	{
		h->state = S_FIRE_LEAP;
		h->vy = 0x34000;
		MagicWeaker(2);								/* this costs some of the fire */
		return;
	}
	if (s == S_LAND)
	{
		TryJump();
		early_jump = 0;
		return;
	}
	if ((h->flags & F_LANDED) && s != S_RUN_SLASH)
	{
		h->state = S_LAND;
		if (h->flags & F_RUN) { h->state = S_RUN; tap = 0; }
		return;
	}
	if ((s == S_GUARD || s == S_GUARD_WALK) && (h->signs & SIGN_GUARDED)) { h->state = S_GUARD_HIT; return; }
	if (s == S_DASH && (h->a.flags & 1) && (held & B_THROW) && h->stars > 0)
	{
		ThrowAround();
		h->a.flags &= ~3;
		return;
	}
	if (s == S_DASH && (h->a.flags & 2) && (hit & B_SLASH)) { h->state = S_DASH_SLASH; return; }
	if (s == S_CHANGE && ((hit | hit_before) & B_SLASH))
	{
		h->state = S_CROUCH_SLASH_SIDE;
		h->flags |= F_CROUCH;
		return;
	}
	if (s == S_GUARD_HIT || s == S_RUN_SLASH || s == S_DASH || s == S_CHANGE || s == S_DASH_SLASH ||
		s == S_JUMP_START || s == S_RUN_JUMP_START || (h->flags & F_JUMP)) return;
	if (TryJump()) return;
	if (command == 3) { h->state = S_DASH; return; }
	if ((hit & B_THROW) && h->stars > 0) { h->state = S_THROW; return; }
	if ((hit & B_SLASH) && (h->flags & F_RUN) && !OnCart())
	{
		h->vy = 0x30000;							/* a leap with the sword */
		h->state = S_RUN_SLASH;
		h->flags &= ~F_RUN;
		return;
	}
	if ((hit & B_GUARD) || ((held & B_GUARD) && (calm || s == S_READY || s == S_WALK || s == S_RUN)))
	{
		h->state = S_GUARD_UP;
		return;
	}
	if (s == S_SLASH1 || s == S_SLASH2 || s == S_SLASH3 || s == S_SLASH_SIDE || s == S_SLASH_UP) return;
	both = hit | hit_before;
	if ((both & B_SIDE) && (both & B_SLASH)) { h->state = S_SLASH_SIDE; return; }
	if (hit & B_SLASH)
	{
		h->state = held & PAD_UP ? S_SLASH2 : S_SLASH1;
		if ((held & B_SIDE) && (held & PAD_UP)) h->state = S_SLASH_UP;
		return;
	}
	/* the slash button is also a guard when it is held */
	if ((held & B_SLASH) && (calm || s == S_READY || s == S_WALK || s == S_RUN)) { h->state = S_GUARD_UP; return; }
	/* running: the same way twice, quickly. A quick turn also counts */
	if (tap && (hit & B_SIDE))
	{
		int left = (h->flags & F_LEFT) != 0;
		if ((tap < DOUBLE_TAP && idle < DOUBLE_TAP && idle) ||
			(tap_left != left && tap < 16 && idle < 16))
		{
			h->state = S_RUN;
			h->flags |= F_RUN;
			tap = 0;
			return;
		}
	}
	if (held & PAD_DOWN) { h->state = S_CHANGE; return; }
	if ((held & B_SIDE) && s == S_GUARD && (held & (B_SLASH | B_GUARD))) { h->state = S_GUARD_WALK; return; }
	if ((held & B_SIDE) && (calm || s == S_READY)) { h->state = S_WALK; still = 0; return; }
	if (!calm || s == S_EDGE) return;
	if (s == S_STAND && idle > 24) h->state = S_BREATHE;
	if ((g_stage->number != STAGE_9_2 || g_boss) && TimeToFidget()) h->state = S_FIDGET;	/* not while Kazuma dies */
}

static void ThinkCrouching(void)
{
	HERO	*h = &g_hero;
	int		s, calm, both;

	SlipOff();
	s = h->state;
	calm = s == S_CROUCH;
	if (calm) { if (idle < 0x7fff) idle++; }
	else idle = 0;

	if (h->flags & F_HURT)
	{
		if (s != S_CROUCH_HURT && s != S_CROUCH_DEAD) h->state = S_CROUCH_HURT;
		if (h->health <= 0) h->state = S_CROUCH_DEAD;
		h->flags &= ~F_HANG;
		return;
	}
	if (s == S_CROUCH_CAST || MagicBegins(S_CROUCH_CAST, hit & B_MAGIC)) return;
	if ((s == S_CROUCH_GUARD || s == S_CROUCH_GUARD_WALK) && (h->signs & SIGN_GUARDED)) { h->state = S_CROUCH_GUARD_HIT; return; }
	if (s == S_CROUCH_GUARD_HIT || s == S_CHANGE) return;
	if (TryJump()) return;
	if ((held & B_SIDE) && s == S_CROUCH_GUARD && (held & (B_SLASH | B_GUARD))) { h->state = S_CROUCH_GUARD_WALK; return; }
	if ((hit & B_THROW) && h->stars > 0) { h->state = S_CROUCH_THROW; return; }
	if ((hit & B_GUARD) || ((held & B_GUARD) && (calm || s == S_CROUCH_READY || s == S_CRAWL)))
	{
		h->state = S_CROUCH_GUARD_UP;
		return;
	}
	if (s == S_CROUCH_SLASH || s == S_CROUCH_SLASH2 || s == S_CROUCH_SLASH_SIDE) return;
	both = hit | hit_before;
	if ((both & B_SIDE) && (both & B_SLASH)) { h->state = S_CROUCH_SLASH_SIDE; return; }
	if (hit & B_SLASH)
	{
		h->state = (held & B_SIDE) && (held & PAD_UP) ? S_CROUCH_SLASH_SIDE : S_CROUCH_SLASH;
		return;
	}
	if ((held & B_SLASH) && (calm || s == S_CROUCH_READY || s == S_CRAWL)) { h->state = S_CROUCH_GUARD_UP; return; }
	if (!(held & PAD_DOWN) && !(h->touch & T_LOW)) { h->state = S_CHANGE; return; }
	if ((held & B_SIDE) && (calm || s == S_CROUCH_READY)) h->state = S_CRAWL;
}

/* the five plain pictures of a jump */
static int PlainJump(int s)
{
	return s == S_RISE || s == S_RUN_RISE || s == S_TOP || s == S_RUN_TOP || s == S_FALL;
}

static void PickJumpPicture(void)
{
	HERO	*h = &g_hero;
	int		run = h->flags & F_RUN;

	if (PlainJump(h->state) && h->vy >= 0) return;
	if (h->vy < 0) h->state = S_FALL;
	else h->state = run ? S_RUN_RISE : S_RISE;
	if (h->vy > -0x18000 && h->vy < 0x18000) h->state = run ? S_RUN_TOP : S_TOP;
}

static void ThinkInAir(void)
{
	HERO	*h = &g_hero;
	int		s, plain;

	early_air = h->air;
	if (h->vy < 0 && (hit & B_JUMP)) early_jump = h->air;
	s = h->state;
	plain = PlainJump(s) || s == S_AIR_AFTER;
	if (!plain && s != S_BOUNCE) h->flags &= ~F_JUMP;
	if (h->flags & F_HURT)
	{
		if (s != S_HURT && s != S_AIR_DEAD && s != S_DEAD)
		{
			if (!(h->signs & SIGN_SMALL)) h->vy = 0x30000;
			h->state = S_HURT;
			h->flags &= ~F_JUMP;
		}
		if (h->health <= 0 && h->state != S_AIR_DEAD && h->state != S_DEAD) { h->state = S_AIR_DEAD; h->vy = 0; h->flags &= ~F_JUMP; }
		h->flags &= ~F_HANG;
		return;
	}
	if (s == S_AIR_CAST || MagicBegins(S_AIR_CAST, hit & B_MAGIC)) return;
	if (s == S_SOMERSAULT || s == S_SOMERSAULT_SLASH) h->flags |= F_SPIN;
	if (TryBounce()) return;
	if (s == S_FIRE_LEAP) return;

	/* up takes hold of bars */
	if ((h->touch & T_BARS) && (held & PAD_UP) && !(h->flags & F_HANG) && !(h->touch & T_LETGO) &&
		(plain || (h->vy < -2 && (s == S_SOMERSAULT || s == S_SOMERSAULT_SLASH || s == S_AIR_SLASH ||
		s == S_AIR_SLASH_UP || s == S_AIR_THROW || s == S_AIR_KICK))))
	{
		h->flags &= ~(F_AIR | F_JUMP | F_NOGRAVITY | F_SPIN);
		h->flags |= F_HANG;
		h->state = S_HANG;
		h->spin = 0;
		return;
	}
	if (s == S_DIVE || s == S_SOMERSAULT_SLASH || s == S_WALL_JUMP || s == S_BOUNCE) return;
	if (hit & B_GUARD) { h->state = S_AIR_KICK; h->spin = 0; return; }
	if (hit & B_SLASH)
	{
		if (!(h->flags & F_SPIN))
		{
			h->state = held & PAD_UP ? S_AIR_SLASH_UP : S_AIR_SLASH;
			if ((held & B_SIDE) && (held & PAD_UP)) h->state = S_AIR_KICK;
			if (!(h->flags & F_HANG) && (held & PAD_DOWN) && h->vy < 0) h->state = S_DIVE;
			return;
		}
		if (!(h->a.flags & 8)) { h->state = S_SOMERSAULT_SLASH; return; }
	}
	if ((hit & B_THROW) && h->stars > 0)
	{
		if (h->flags & F_SPIN)						/* eight shurikens at once, only one time */
		{
			if (h->a.flags & 8) return;
			ThrowAround();
			h->a.flags |= 8;
		}
		else h->state = S_AIR_THROW;
		return;
	}
	if ((hit & B_JUMP) && (h->flags & F_AIR) && plain)
	{
		/* against a wall, or something solid that has just pushed him away, and pushing towards it */
		if (((held & PAD_LEFT) && ((h->touch & T_LEFT) || h->carry_x > 0)) ||
			((held & PAD_RIGHT) && ((h->touch & T_RIGHT) || h->carry_x < 0)))
		{
			h->state = S_WALL_JUMP;
			h->vy = GRAVITY;
			return;
		}
		/* a second jump, only near the top of the first */
		if (h->vy > -0x20000 && h->vy < 0x20000 && (h->flags & F_JUMP) && !(h->flags & F_SPIN))
		{
			h->state = S_SOMERSAULT;
			h->flags |= F_SPIN;
			h->vy = JUMP_SOMERSAULT;
			Sound(SND_SOMERSAULT);
	Sound(SND_SOMERSAULT);
			return;
		}
	}
	if (s == S_AIR_THROW || (h->flags & F_SPIN) || s == S_AIR_SLASH || s == S_AIR_KICK ||
		s == S_AIR_SLASH_UP || s == S_AIR_AFTER) return;
	PickJumpPicture();
}

static void ThinkHanging(void)
{
	HERO	*h = &g_hero;
	int		s = h->state, calm, both;

	calm = s == S_HANG || s == S_HANG_BREATHE || s == S_HANG_FIDGET;
	if (calm) { if (idle < 0x7fff) idle++; }
	else idle = 0;

	if (h->flags & F_HURT)
	{
		if (s != S_HANG_HURT) h->state = S_HANG_HURT;
		if (h->health <= 0) { h->state = S_AIR_DEAD; h->flags &= ~F_HANG; h->signs &= ~SIGN_VINE; }
		return;
	}
	if (s == S_HANG_CAST || MagicBegins(S_HANG_CAST, hit & B_MAGIC)) return;
	if (s == S_HANG_GUARD && (h->signs & SIGN_GUARDED)) { h->state = S_HANG_GUARD_HIT; return; }
	if (s == S_HANG_GUARD_HIT) return;
	if (h->signs & SIGN_VINE) goto leave;			/* he needs both hands */
	if ((hit & B_THROW) && h->stars > 0) { h->state = S_HANG_THROW; return; }
	if ((hit & B_GUARD) || ((held & B_GUARD) && (calm || s == S_HANG_READY || s == S_HANG_MOVE)))
	{
		h->state = S_HANG_GUARD_UP;
		return;
	}
	both = hit | hit_before;
	if ((both & B_SIDE) && (both & B_SLASH)) { h->state = S_HANG_SLASH_SIDE; return; }
	if (hit & B_SLASH)
	{
		h->state = S_HANG_SLASH;
		if (((held & B_SIDE) && (held & PAD_UP)) || (held & PAD_DOWN)) h->state = S_HANG_SLASH_DOWN;
		return;
	}
	if ((held & B_SLASH) && (calm || s == S_HANG_READY || s == S_HANG_MOVE)) { h->state = S_HANG_GUARD_UP; return; }
leave:
	if ((held & PAD_DOWN) && (hit & B_JUMP))		/* let go */
	{
		h->signs &= ~SIGN_VINE;
		Sound(SND_JUMP);
		h->flags &= ~F_HANG;
		h->state = S_FALL;
		return;
	}
	if (((held & PAD_UP) || (h->signs & SIGN_VINE)) && (hit & B_JUMP) && !(h->touch & T_ROOF) && h->carry_y >= 0)	/* jump up through the bars */
	{
		Sound(SND_JUMP);
		h->flags &= ~F_HANG;
		h->flags |= F_JUMP;
		h->state = S_RISE;
		h->air = 0;
		early_jump = 0;
		h->touch |= T_LETGO;
		h->vy = JUMP_RUN;
		return;
	}
	if ((held & B_SIDE) && (calm || s == S_HANG_READY) && !(h->signs & SIGN_VINE)) { h->state = S_HANG_MOVE; return; }
	if (!calm) return;
	if (s == S_HANG && idle > 24) h->state = S_HANG_BREATHE;
	if (TimeToFidget()) h->state = S_HANG_FIDGET;
}

/* in the shafts with the eight poles in stage 4-1, and anywhere in 9-1, there is no second tick to get out */
static int AtOnce(void)
{
	if (g_stage->number == STAGE_9_1) return 1;
	return g_stage->number == STAGE_4_1 && g_hero.x > 2656 << 16 && g_hero.x < 3456 << 16 && g_hero.y > 416 << 16 && g_hero.y < 752 << 16;
}

static void Think(void)
{
	HERO *h = &g_hero;

	if (tap && h->state == S_WALK && !still) tap++;
	h->flags &= ~(F_GUARD | F_SPIN | F_NOGRAVITY);
	no_steer = 0;
	/* spikes and such. The dive goes over them */
	if ((h->touch & T_HURTS) && !(h->state == S_DIVE && h->a.step > 6) && !(h->flags & F_HURT) && !h->safe)
	{
		h->health--;
		h->flags |= F_HURT;
	}
	if (SwordMeetsWall()) h->signs |= SIGN_WALL;
	if (!(h->touch & T_STUCK)) crushed = 0;
	else if (++crushed > (AtOnce() ? 0 : 1)) { h->health = 0; h->flags |= F_HURT; }
	h->touch &= ~T_STUCK;
	if (!(h->touch & T_BARS))
	{
		h->flags &= ~F_HANG;
		h->touch &= ~T_LETGO;
	}
	if (!(h->flags & F_CROUCH) && (h->touch & T_LOW)) { h->flags |= F_CROUCH; h->state = S_CROUCH; }
	WatchForDash();
	if (h->flags & F_HANG) { h->flags &= ~F_CROUCH; ThinkHanging(); }
	else if ((h->flags & F_AIR) && h->state != S_RUN_SLASH && h->state != S_DEAD) { h->flags &= ~F_CROUCH; ThinkInAir(); }
	else if (h->flags & F_CROUCH) ThinkCrouching();
	else ThinkStanding();
	h->signs &= ~(SIGN_GUARDED | SIGN_HIT);
}

/* ===================================================================== */
/* what each state does                                                   */

static void Forward(int speed)
{
	g_hero.vx = g_hero.flags & F_LEFT ? -speed : speed;
}

/* the longer the button is held, the higher he goes */
static void KeepRising(void)
{
	HERO *h = &g_hero;

	if (!(h->flags & F_AIR)) return;
	if (h->air == 1) jump_over = 0;
	if ((!(held & B_JUMP) && !(h->flags & F_BOUNCE)) || !(h->flags & F_JUMP)) jump_over = 1;
	h->flags &= ~F_NOGRAVITY;
	if (h->vy < 0) return;
	if (h->air >= 2 && (jump_over || h->air >= JUMP_TICKS)) return;
	h->vy = h->flags & F_RUN ? JUMP_RUN : JUMP_STAND;
	h->flags |= F_NOGRAVITY;
}

static void DoState(void)
{
	HERO	*h = &g_hero;
	int		over = h->a.ended, swung = over || (h->signs & SIGN_WALL), guard = B_SLASH | B_GUARD, kinds;

	if (HeroSlash() < 6 && h->state != S_BOUNCE || h->state == S_SOMERSAULT) GhostRises();
	switch (h->state)
	{
	case S_STAND:
		break;
	case S_CAST:
	case S_CROUCH_CAST:
	case S_AIR_CAST:
	case S_HANG_CAST:
		MagicPose();
		break;
	case S_FIRE_LEAP:
		if (h->a.flags & 1)
		{
			h->vy += 0x3e5c;
			h->vx += h->flags & F_LEFT ? -0x80000 : 0x80000;
			h->spin -= 18;
		}
		else h->spin = 0;
		if (over) { h->state = S_STAND; h->flags &= ~F_SPIN; h->spin = 0; }
		break;
	case S_WALK:
	case S_CRAWL:
		if (held & B_SIDE)
		{
			still = 0;
			if (h->state == S_WALK && (hit & B_SIDE)) { tap = 1; tap_left = (h->flags & F_LEFT) != 0; }
		}
		else if (++still > 53 || h->state == S_CRAWL) { h->state = S_STAND; still = 0; }
		break;
	case S_RUN:
		if (!(h->a.flags & 3) && (!(held & B_SIDE) || (h->x == h->old_x && h->a.step > 4)))
		{
			h->a.flags |= AF_SKIP;						/* go to the pictures of stopping */
			h->flags &= ~F_RUN;
		}
		if (over) h->state = S_STAND;
		break;
	case S_JUMP_START:
	case S_RUN_JUMP_START:
		if (!over) break;
		h->flags |= F_JUMP | F_NOGRAVITY;
		h->air = 0;
		early_jump = 0;
		h->vy = JUMP_RUN;
		Sound(SND_JUMP);
		h->state = h->state == S_RUN_JUMP_START ? S_RUN_RISE : S_RISE;
		break;
	case S_TOP:
	case S_RISE:
	case S_RUN_TOP:
	case S_RUN_RISE:
	case S_FALL:
		KeepRising();
		break;
	case S_BOUNCE:
		KeepRising();
		if (over) h->state = S_AIR_AFTER;
		break;
	case S_SOMERSAULT:
	case S_SOMERSAULT_SLASH:
		if (h->a.flags & 1) h->spin -= h->state == S_SOMERSAULT ? 12 : 24;
		else h->spin = 0;
		if (over) { h->state = S_STAND; h->flags &= ~F_SPIN; h->spin = 0; }
		break;
	case S_WALL_JUMP:
		h->vy = GRAVITY;
		early_jump = 0;
		if (h->a.flags & 3)
		{
			h->vy = JUMP_WALL;
			Forward(-SPEED_WALL);
			h->a.flags |= 2;
		}
		if (over || ((h->touch & 15) && (h->a.flags & 3)))
		{
			h->state = S_RISE;
			h->flags |= F_JUMP;
			h->flags ^= F_LEFT;
			h->air = 10;
		}
		break;
	case S_RUN_SLASH:
		if (h->a.flags & 1) h->a.flags &= ~3;			/* a spark leaves the sword here */
		if (!(h->a.flags & 4)) Forward(SPEED_RUN);
		if (swung) h->state = S_STAND;
		break;
	case S_DASH:
		no_steer = 1;
		if (!(h->flags & F_STEP)) Forward(SPEED_RUN);
		if (over) h->state = S_STAND;
		break;
	case S_DASH_SLASH:
		if (!(h->a.flags & 1)) Forward(SPEED_RUN);
		h->a.flags &= ~4;
		if (swung) h->state = S_READY;
		break;
	case S_SLASH1:
	case S_SLASH2:
		/* pressing again during a slash goes on to the next one */
		if (!(h->a.flags & 1) && (hit & B_SLASH) && h->a.count + h->a.step && !OnCart())
		{
			if (h->state == S_SLASH1) combo |= 1;
			else if (combo & 1) combo |= 2;
		}
		if (h->state == S_SLASH2 && !(h->a.flags & 1) && (combo & 1)) Forward(0x36600);
		if (!swung) break;
		if (h->state == S_SLASH1 && (combo & 1)) h->state = S_SLASH2;
		else if (h->state == S_SLASH2 && (combo & 2)) h->state = S_SLASH3;
		else { h->state = S_READY; combo = 0; }
		break;
	case S_SLASH3:
		if (!(h->a.flags & 1)) Forward(0x39900);
		if (swung) h->state = S_READY;
		break;
	case S_CROUCH_SLASH:
		if (!(h->a.flags & 1) && (hit & B_SLASH) && h->a.count + h->a.step) combo |= 1;
		if (!swung) break;
		h->state = combo & 1 ? S_CROUCH_SLASH2 : S_CROUCH_READY;
		if (h->state == S_CROUCH_READY) combo = 0;
		break;
	case S_SLASH_SIDE:
	case S_SLASH_UP:
		if (swung) h->state = S_READY;
		break;
	case S_CROUCH_SLASH2:
	case S_CROUCH_SLASH_SIDE:
		if (swung) h->state = S_CROUCH_READY;
		break;
	case S_AIR_SLASH:
	case S_AIR_SLASH_UP:
	case S_AIR_KICK:
		if (swung) h->state = S_AIR_AFTER;
		break;
	case S_HANG_SLASH:
	case S_HANG_SLASH_DOWN:
	case S_HANG_SLASH_SIDE:
		if (swung) h->state = S_HANG_READY;
		break;
	case S_THROW:
	case S_CROUCH_THROW:
	case S_AIR_THROW:
	case S_HANG_THROW:
		if (h->a.flags & 1)								/* the shuriken leaves his hand here */
		{
			int		left = (h->flags & F_LEFT) != 0;
			BODY	*star;

			BonusThrown();
			star = StarThrow(STAR_HERO, h->x + (left ? -0x180000 : 0x180000),
				h->y - (h->state == S_CROUCH_THROW ? 0x200000 : h->state == S_HANG_THROW ? 0x2a0000 : 0x300000),
				left ? 128 : 0, SPEED_STAR);
			if (star && OnCart()) star->vx += h->slide;	/* it goes along with the cart */
			Sound(SND_THROW);
			if (!CHEAT_KNIVES) h->stars--;
			h->a.flags &= ~1;
		}
		if (over) h->state = S_STAND;
		break;
	case S_DIVE:
		break;
	case S_HANG_MOVE:
		if (!(held & B_SIDE) && h->a.step) { h->state = S_STAND; break; }
		Forward(((h->a.flags & A_ANY) << 16) + 16);
		h->a.flags &= ~A_ANY;
		break;

	case S_GUARD_WALK:
	case S_CROUCH_GUARD_WALK:
		h->flags |= F_GUARD;
		if (!((held & B_SIDE) && (held & guard)))
			h->state = h->state == S_GUARD_WALK ? S_GUARD : S_CROUCH_GUARD;
		break;
	case S_GUARD:
		if (held & guard) h->flags |= F_GUARD; else h->state = S_READY;
		break;
	case S_CROUCH_GUARD:
		h->flags |= F_GUARD;
		if (!(held & guard)) h->state = S_CROUCH_GUARD_DOWN;
		break;
	case S_HANG_GUARD:
		h->flags |= F_GUARD;
		if (!(held & guard)) h->state = S_HANG_GUARD_DOWN;
		break;
	case S_GUARD_UP:			if (over) h->state = S_GUARD; break;
	case S_GUARD_DOWN:			if (over) h->state = S_READY; break;
	case S_CROUCH_GUARD_UP:		if (over) h->state = S_CROUCH_GUARD; break;
	case S_CROUCH_GUARD_DOWN:	if (over) h->state = S_CROUCH_READY; break;
	case S_HANG_GUARD_UP:		if (over) h->state = S_HANG_GUARD; break;
	case S_HANG_GUARD_DOWN:		if (over) h->state = S_HANG_READY; break;

	case S_HURT:
	case S_CROUCH_HURT:
	case S_HANG_HURT:
		if (!(h->signs & SIGN_SMALL) && !(h->a.flags & 1)) Forward(-0x26600);	/* knocked back */
		if (!over) break;
		h->state = S_STAND;
		h->safe = SAFE_TICKS;
		h->flags &= ~(F_HURT | F_JUMP);
		h->signs &= ~SIGN_SMALL;
		break;
	case S_DEAD:
	case S_CROUCH_DEAD:
	case S_AIR_DEAD:
		if (!(h->flags & F_STEP)) Forward(-0x13300);
		h->a.flags &= ~3;
		if (over) { h->dead = 1; MagicEnds(); }
		break;
	case S_GUARD_HIT:
	case S_CROUCH_GUARD_HIT:
	case S_HANG_GUARD_HIT:
		if (over) h->state = h->state == S_GUARD_HIT ? S_GUARD : h->state == S_CROUCH_GUARD_HIT ? S_CROUCH_GUARD : S_HANG_GUARD;
		if (!(h->flags & F_STEP)) Forward(-0x13300);	/* pushed back */
		break;

	case S_CHANGE:
		if (!over) break;
		h->flags ^= F_CROUCH;
		h->state = h->flags & F_CROUCH ? S_CROUCH : S_STAND;
		break;
	default:
		if (over) h->state = S_STAND;
	}

	/* "stand" means whatever is the resting state for where he is */
	if (h->state == S_STAND)
	{
		if (h->flags & F_CROUCH) h->state = S_CROUCH;
		if (h->flags & F_AIR) PickJumpPicture();
		if (h->flags & F_HANG) h->state = S_HANG;
	}
	if (h->state == S_STAND && TouchBelow(h->x, h->y, 10, &kinds) < 10) h->state = S_EDGE;
}

static void Steer(void)
{
	HERO	*h = &g_hero;
	int		steer = 0;

	if (!(h->flags & F_STEP) && !(h->signs & SIGN_VINE))		/* on a vine he can only turn around */
	{
		if ((held & B_SIDE) && !(h->flags & F_HURT) && !no_steer &&
			h->state != S_GUARD_HIT && h->state != S_CROUCH_GUARD_HIT && (h->flags & (F_HANG | F_GUARD)) != (F_HANG | F_GUARD))
		{
			h->vx = SPEED_WALK;
			if (h->flags & F_GUARD) h->vx = SPEED_GUARD;
			if (h->flags & F_CROUCH) h->vx = SPEED_CROUCH;
			if (h->flags & F_RUN) h->vx = h->flags & F_AIR ? SPEED_RUN_AIR : SPEED_RUN;
			steer = 1;
		}
		else h->flags &= ~F_RUN;
	}
	if ((held & B_SIDE) && !(h->flags & F_HURT) && (steer || !(h->flags & F_STEP) || (h->a.flags & AF_TURN)))
	{
		if (h->vx < 0) h->vx = -h->vx;
		h->flags &= ~F_LEFT;
		if (held & PAD_LEFT) { h->vx = -h->vx; h->flags |= F_LEFT; }
	}
}

/* starts the animation when the state has changed */
static void NewState(void)
{
	HERO	*h = &g_hero;
	int		s = h->state;

	if (s == h->old_state) return;
	h->old_state = s;
	AnimStart(&h->a, (SPRITES *)hero_spr, s);
	if (s == S_HURT || s == S_CROUCH_HURT || s == S_HANG_HURT) Sound(h->health > 0 ? SND_HURT : SND_DYING);
	if (s == S_DEAD || s == S_CROUCH_DEAD || s == S_AIR_DEAD) { MusicStop(); Sound(SND_DEAD_TUNE); }
	if (s == S_WALK && (hit & B_SIDE)) { tap = 1; tap_left = (h->flags & F_LEFT) != 0; }
	else if (s != S_STAND) tap = 0;
	if (s != S_RUN && s != S_RUN_JUMP_START && s != S_FALL && s != S_RUN_TOP && !(h->flags & F_JUMP))
		h->flags &= ~F_RUN;
	if (s != S_SLASH1 && s != S_SLASH2 && s != S_SLASH3) combo = 0;
	h->flags &= ~F_ATTACK;
	if (HeroSlash() < 6 && s != S_DIVE && s != S_SLASH_SIDE && s != S_CROUCH_SLASH_SIDE && s != S_HANG_SLASH_SIDE &&
		s != S_BOUNCE && s != S_DASH_SLASH && s != S_FIRE_LEAP) h->flags |= F_ATTACK;
}

/* at the end of the stage he runs on, whatever the player does, and at the beginning
   of the first one he comes flying in */
static void RunByHimself(void)
{
	HERO *h = &g_hero;

	held = hit = hit_before = 0;
	if (g_stage->number == STAGE_5_2 && !TowerRuns()) return;
	if (MineLeap())
	{
		held = PAD_RIGHT;
		if (h->flags & F_JUMP) hit = B_JUMP;
		return;
	}
	if (g_intro)
	{
		if (h->flags & F_JUMP) hit = B_JUMP;
		return;
	}
	if ((h->flags & (F_AIR | F_RUN)) == F_RUN) held = PAD_RIGHT;
	else if (!(h->flags & (F_AIR | F_RUN)))
	{
		held = PAD_RIGHT;
		if (h->state == S_WALK) { hit = PAD_RIGHT; tap = idle = still = 1; }	/* as if pressed twice */
	}
}

void HeroTick(void)
{
	HERO	*h = &g_hero;
	int		s, stays;
	static int	unseen = -1;				/* what was pressed on the last tick he was frozen */

	h->old_touch = h->touch;
	CameraTick(h->x, h->y, h->flags & F_HURT ? held & ~B_SIDE : held, idle);
	hit_before = unseen >= 0 ? unseen : hit;
	unseen = -1;
	held = g_pad;
	hit = g_pad_hit;
	if ((held & B_SIDE) == B_SIDE) { held &= ~B_SIDE; hit &= ~B_SIDE; }
	if (h->signs & SIGN_FROZEN) { unseen = hit; held = hit = hit_before = 0; }
	if (h->signs & SIGN_AUTO) RunByHimself();
	else if (g_demo) DemoKeys(&held, &hit, &hit_before);

	h->vx = 0;
	h->flags &= ~F_DROP;
	Think();
	NewState();
	DoState();
	NewState();
	Steer();
	if (!g_frozen)
	{
		Move();
		trail[trail_at][0] = h->x >> 16;
		trail[trail_at][1] = h->y >> 16;
		trail_at = (trail_at + 1) % TRAIL;
	}

	/* some pictures wait while he is not getting anywhere */
	s = h->state;
	stays = h->x == h->old_x;
	h->a.wait = (s == S_WALK && (still || stays)) || (s == S_CRAWL && stays) ||
		(s == S_HANG_MOVE && stays && h->vx && h->a.step);
	AnimTick(&h->a);
	if ((h->signs & SIGN_VINE) && (!g_frozen || h->state == S_HANG_CAST))		/* he swings as the vine does */
	{
		if ((g_vine + 128 & 255) > (h->spin + 128 & 255)) h->spin++;
		if ((g_vine + 128 & 255) < (h->spin + 128 & 255)) h->spin--;
	}
	if (!g_frozen) h->signs &= ~SIGN_VINE;			/* the vine sets it again */
	h->signs &= ~SIGN_WALL;
	h->flags &= ~F_STEP;
	if (h->a.flags & AF_STEP) h->flags |= F_STEP;
	if (!g_frozen) h->touch &= ~0x3880;
	if (h->safe) h->safe--;
	GhostsTick();
}

void HeroStart(int x, int y)
{
	HERO	*h = &g_hero;
	int		i;

	bzero((u_char *)h, sizeof(*h));
	h->x = x << 16;
	h->y = y << 16;
	h->old_x = h->x;
	h->old_y = h->y;
	h->height = 10;
	h->health = HERO_HEALTH;
	h->stars = g_knives;
	h->flags = F_AIR;
	h->state = S_FALL;
	h->old_state = -1;
	NewState();
	crushed = combo = idle = still = tap = command = command_ticks = 0;
	early_air = early_jump = 0;
	fidget_every = 320;
	jump_over = 1;
	held = hit = hit_before = 0;
	CameraStart(h->x, h->y);
	for (i = 0; i < TRAIL; i++) { trail[i][0] = x; trail[i][1] = y; }
}

/* at the beginning of most stages, and when he comes back after dying */
void HeroStands(int x, int y)
{
	HeroStart(x, y);
	g_hero.flags = 0;
	g_hero.state = S_STAND;
	NewState();
	g_hero.a.count = 1;						/* the original has done one tick by now */
}

void HeroLeapsIn(int x, int y)
{
	HeroStart(x, y);
	g_hero.flags |= F_JUMP;
	g_hero.state = S_RUN_RISE;
	g_hero.vy = 0x7000;
	g_hero.signs = SIGN_AUTO;
	NewState();
	g_intro = 1;
}

/* in stage 5-1 he comes out of the water: see MineTick */
void HeroRises(int x, int y)
{
	HeroStart(x, y);
	g_hero.flags |= F_JUMP;
	g_hero.state = S_RUN_RISE;
	g_hero.vy = 0x10000;
	g_hero.signs = SIGN_AUTO;
	NewState();
}

/* ===================================================================== */
/* the pictures                                                           */

/* once, behind the first logo, or before the intro if there is none */
void HeroLoad(void)
{
	static int	there;

	if (there) return;
	there = 1;
	CdLoad("\\HERO\\HERO.SPR;1", hero_spr, SPR_BYTES);
	CdLoad("\\HERO\\HERO.DAT;1", hero_dat, HERO_BYTES);
	MagicLoad();
}

/* LZSS on 16-bit words, the original game's own format: 16 flags, then for each
   one a plain word, or how far back to copy from (12 bits) and how much (4 bits) */
static void Unpack(u_short *src, u_short *out)
{
	int		n = *(u_long *)src, flags, bit, w, c;
	u_short	*from;

	src += 2;
	while (n > 0)
	{
		flags = *src++;
		for (bit = 0x8000; bit && n > 0; bit >>= 1)
		{
			if (flags & bit) { *out++ = *src++; n--; }
			else
			{
				w = *src++;
				from = out - (w >> 4);
				c = (w & 15) + 3;
				n -= c;
				do { *out++ = *from++; } while (--c);
			}
		}
	}
}

u_char *HeroUnpack(void *packed)
{
	DrawSync(0);									/* the last one may still be on its way */
	Unpack((u_short *)packed, picture + 4096);
	return (u_char *)(picture + 4096);
}

void HeroForget(void) { slot_tex = -1; guest = 0; }

TEX *HeroPlace(TEX *t, void *packed)
{
	RECT rect;

	t->u = 8;
	t->v = (slot ^ 1) * 128;
	if (guest == t) return t;
	guest = t;
	setRECT(&rect, 964, t->v, t->bytes / 2, t->h);
	LoadImage(&rect, (u_long *)HeroUnpack(packed));
	return t;
}

/* his picture, which is in video memory already */
static void Draw(int sx, int sy, int clut, int fade)
{
	SPRITES	*s = (SPRITES *)hero_spr;
	PART	*p = PARTS(s) + FRAMES(s)[g_hero.a.frame].first;
	TEX		*t = &TEXS(s)[p->tex];
	int		left = (g_hero.flags & F_LEFT) != 0, f = p->flip ^ left, x = left ? -p->x - t->w : p->x;
	int		tpage = getTPage(1, fade == 3 ? 3 : 0, 960, 0);

	PictureBlend(fade != 0);
	if ((g_hero.flags & F_SPIN) || g_hero.state == S_FIRE_LEAP)		/* turns around his middle, 32 pixels up */
		PictureTurned(g_z, tpage, clut, 8, slot * 128, t->w, t->h, sx, sy - 32, x, p->y, f, left ? g_hero.spin : -g_hero.spin);
	else if (g_hero.signs & SIGN_VINE)						/* around his hands */
		PictureTurned(g_z, tpage, clut, 8, slot * 128, t->w, t->h, sx, sy - g_hero.height * 8, x, p->y + g_hero.height * 8, f, g_hero.spin);
	else
		PictureDraw(g_z, tpage, clut, 8, slot * 128, t->w, t->h, sx + x, sy + p->y, f);
	PictureBlend(0);
}

void HeroImage(int x, int y, int fade)
{
	if (slot_tex < 0 || g_hero.a.frame < 0) return;
	g_z = Z_SPRITES;
	Draw(x, y, ((SPRITES *)hero_spr)->clut[0], fade);
}

/* the shield: six images follow him. The original shows them on every second tick */
static void DrawTrail(void)
{
	static u_char	fade[6] = { 3, 3, 2, 2, 1, 1 };
	int				i, k;

	g_z = Z_BEHIND;
	for (i = 5; i >= 0; i--)
	{
		k = (trail_at - 36 + i * 6) & (TRAIL - 1);
		if (trail[k][0] == g_hero.x >> 16 && trail[k][1] == g_hero.y >> 16) continue;	/* right behind him */
		Draw(trail[k][0] - g_cam_x, trail[k][1] - g_cam_y, ((SPRITES *)hero_spr)->clut[0], fade[i]);
	}
	g_z = Z_SPRITES;
}

void HeroDraw(void)
{
	SPRITES	*s = (SPRITES *)hero_spr;
	FRAME	*r;
	PART	*p;
	TEX		*t;
	RECT	rect;

	if (g_hero.dead || g_hero.a.frame < 0) return;
	r = &FRAMES(s)[g_hero.a.frame];
	if (!r->count) return;
	p = PARTS(s) + r->first;
	t = &TEXS(s)[p->tex];
	if (!t->w) return;
	if (p->tex != slot_tex)
	{
		slot ^= 1;
		slot_tex = p->tex;
		guest = 0;
		setRECT(&rect, 964, slot * 128, t->w / 2, t->h);
		Unpack((u_short *)((char *)hero_dat + hero_dat[p->tex]), picture + 4096);
		LoadImage(&rect, (u_long *)(picture + 4096));
		g_unpacks++;
	}
	if (MagicShield() || g_hero.state == S_FIRE_LEAP) DrawTrail();
	if (g_hero.safe & 1) return;					/* he blinks after being hit */
	g_z = Z_SPRITES;
	Draw((g_hero.x >> 16) - g_cam_x, (g_hero.y >> 16) - g_cam_y, MagicClut(s->clut[0]), 0);
}
