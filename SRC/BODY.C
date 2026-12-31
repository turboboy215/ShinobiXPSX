/*
	BODY.C - what the hero and the enemies share: moving, falling, and staying
	out of the ground. Same rules as the original's routine at 0x06045348.
*/
#include "GAME.H"

#define GRAVITY		0x06f00
#define MAX_FALL	0x80000			/* 8 pixels a tick */

/* An object pushes the body. From two objects on the same side only the
   stronger push counts. From two opposite sides, he is stuck between them */
static int OnePush(BODY *h, int now, int more)
{
	if (!more || !now) return now + more;
	if ((now ^ more) < 0) h->touch |= T_STUCK;
	else if ((more < 0 ? -more : more) <= (now < 0 ? -now : now)) return now;
	return now + more;
}

void BodyCarry(BODY *h, int x, int y)
{
	h->carry_x = OnePush(h, h->carry_x, x);
	h->carry_y = OnePush(h, h->carry_y, y);
}

/* one tick of speed and gravity */
void BodyMove(BODY *h)
{
	h->old_x = h->x;
	h->old_y = h->y;
	h->x += h->vx + h->slide + h->carry_x;
	h->slide = 0;
	if (!(h->flags & F_NOGRAVITY))
	{
		if (h->flags & F_HANG)						/* pulled up against the bars */
		{
			h->vy += GRAVITY;
			if (!(h->touch & T_ROOF) && h->carry_y >= 0) h->vy = 0;
		}
		else h->vy -= GRAVITY;
	}
	if (h->vy < -MAX_FALL) h->vy = -MAX_FALL;
	h->y -= h->vy + h->lift + h->carry_y;
	h->lift = h->carry_x = h->carry_y = 0;
}

/* What is around a box: its bottom centre is x, y, it is w (made even)
   columns of 8 pixels wide and h rows high. "skip" has the sides that should not be looked at. */
static int TouchBox(int x, int y, int w, int h, int skip)
{
	int		i, xx, yy, t;
	int		up = 0, down = 0, left = 0, right = 0;
	int		top = y - (h << 19), half, points;

	points = ((w + 1) & ~1) + 1;
	half = (points - 1) << 18;

	for (i = 0, xx = x - half; i < points; i++, xx += 0x7ffff)
	{
		if (!(skip & T_FLOOR)) down |= StageTouch(xx, y);
		if (!(skip & T_ROOF))
		{
			t = StageTouch(xx, top);
			if (i == 0 || i == points - 1) t &= ~T_BARS;		/* bars must be over his head */
			up |= t;
		}
	}
	for (i = 0, yy = top; i <= h; i++, yy += 0x7ffff)
	{
		if (!(skip & T_RIGHT)) right |= StageTouch(x + half, yy);
		if (!(skip & T_LEFT)) left |= StageTouch(x - half, yy);
	}
	return (up & ~0x0e) | (down & ~0x1d) | (right & ~0x17) | (left & ~0x1b);
}

/* how many of the 8-pixel columns below have a floor, and what kinds there are */
int TouchBelow(int x, int y, int columns, int *kinds)
{
	int i, t, n = 0;

	*kinds = 0;
	x -= (columns >> 1) << 19;
	y = (y & ~0x7ffff) + 0x80000;
	for (i = 0; i < columns; i++, x += 0x80000)
	{
		t = StageTouch(x, y);
		*kinds |= t;
		if (t & T_FLOOR) n++;
	}
	return n;
}

/* moves a body out of the 8-pixel cell it is in, away from the given sides */
static void PushOut(BODY *h, int sides)
{
	if (sides & T_FLOOR) h->y = (h->y & ~0x7ffff) - 1;
	if (sides & T_ROOF)  h->y = (h->y & ~0x7ffff) + 0x80000;
	if (sides & T_RIGHT) h->x = (h->x & ~0x7ffff) - 1;
	if (sides & T_LEFT)  h->x = (h->x & ~0x7ffff) + 0x80000;
}

/* keeps a body out of the ground, and finds out if it is standing or in the air */
void BodyGround(BODY *h, int width, int height)
{
	/* which sides to try pushing it away from, one after another */
	static u_char	on_ground[8] = { 2, 1, 8, 4, 6, 10, 9, 5 };
	static u_char	in_air[8]    = { 8, 4, 2, 1, 6, 10, 9, 5 };
	u_char	*order = h->flags & F_AIR ? in_air : on_ground;
	int		first, look = 15, side = 0, x, y, i, kinds;

	h->touch &= 0x3d00;
	first = TouchBox(h->x, h->y, width, height, 0);
	if (h->flags & F_AIR)
	{
		if ((TouchBox(h->x, h->y - 0x80000, width, height, 0) & 15) == T_FLOOR) look &= ~T_FLOOR;
		if ((h->y & ~0x7ffff) <= (h->old_y & ~0x7ffff)) look &= ~T_FLOOR;	/* floors only stop it on the way down */
	}
	else if ((h->flags & F_DROP) && (first & 15) == T_FLOOR) look &= ~T_FLOOR;

	if (first & look)
	{
		x = h->x;
		y = h->y;
		for (i = 0; i < 8; i++)
		{
			side = order[i] & look;
			PushOut(h, side);
			if (!(TouchBox(h->x, h->y, width, height, ~look) & 15)) break;
			h->x = x;
			h->y = y;
		}
		if (i == 8)					/* nothing helps: back to where it was */
		{
			h->touch |= T_STUCK;
			h->x = h->old_x;
			h->y = h->old_y;
			side = 15;
		}
	}
	h->touch |= (first & 0xfff0) | side;

	if (h->flags & F_CROUCH)
	{
		if (TouchBox(h->x, h->y, width, 9, ~T_ROOF) & T_ROOF) h->touch |= T_LOW;
	}
	else if ((h->touch & T_STUCK) && !(h->flags & (F_AIR | F_HANG | F_HURT))) h->touch |= T_LOW;

	TouchBelow(h->x, h->y, width, &kinds);
	if ((kinds & 3) == T_FLOOR) h->touch |= T_THIN;

	if ((h->flags & F_AIR) && h->vy > 0 && (h->touch & T_ROOF)) h->vy = -1;
	h->flags &= ~F_LANDED;
	if ((h->touch & (T_FLOOR | T_ONTOP)) && h->vy < 0)
	{
		h->vy = 0;
		if (h->air > 100) h->flags &= ~F_RUN;
		h->air = 0;
		if (h->flags & F_AIR) h->flags |= F_LANDED;
		h->flags &= ~(F_AIR | F_JUMP | F_SPIN);
	}
	else
	{
		h->flags |= F_AIR;
		h->air++;
	}
}

void BodyFloats(BODY *h, int width, int height)
{
	g_no_ground = 1;
	BodyGround(h, width, height);
	g_no_ground = 0;
}
