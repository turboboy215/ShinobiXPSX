/*
	ITEM.C - what lies on the ground to be picked up. It vanishes after 11 seconds.
	The bomb looks like an item, but it goes off when the hero comes near.
*/
#include "GAME.H"

#define NUM_ITEMS	64
#define NUM_KINDS	9
#define TAKEN		0x8000			/* flies up and fades */
#define PX(n)		((n) << 16)

typedef struct { int used, kind, x, y, timer, show; ANIM a; } ITEM;
static ITEM	item[NUM_ITEMS];

#define A_BOMB		8				/* animations of the bomb */
#define A_FUSE		9

void ItemsStart(void)
{
	bzero((u_char *)item, sizeof(item));
}

void ItemDrop(int kind, int x, int y)
{
	static u_char	anim[NUM_KINDS] = { 0, 1, 2, 3, 4, 5, 6, 7, A_BOMB };
	ITEM			*t;
	int				i;

	static u_char	instead[4] = { ITEM_STAR, ITEM_STAR, ITEM_STARS, ITEM_SCROLL };

	if (kind == ITEM_MAGIC && g_magic_ready) kind = instead[Rand() & 3];	/* he can only have one */
	if (kind >= NUM_KINDS) return;
	for (i = 0, t = item; i < NUM_ITEMS; i++, t++) if (!t->used) break;
	if (i == NUM_ITEMS) return;
	t->used = 1;
	t->kind = kind;
	t->x = x;
	t->y = y;
	t->timer = 0;
	t->show = 0;
	AnimStart(&t->a, StageSet(SET_COMMON), anim[kind]);
}

static void Give(int kind)
{
	HERO *h = &g_hero;

	switch (kind)
	{
	case ITEM_STAR:		h->stars++; Score(100); break;
	case ITEM_STARS:	h->stars += 5; Score(200); break;
	case ITEM_HEALTH:								/* easy 4, hard 2 */
		h->health += 4 - g_level;
		if (h->health > HERO_HEALTH) h->health = HERO_HEALTH;
		Score(100);
		break;
	case ITEM_FULL:		h->health = HERO_HEALTH; Score(200); break;
	case ITEM_SCROLL:
		Score(200);
		if (++h->scrolls < 10) break;
		h->scrolls -= 10;							/* ten are worth a life */
		if (g_lives < 99) g_lives++;
		Sound(SND_LIFE);
		break;
	case ITEM_MAGIC:	g_magic_ready = 1; Score(500); break;
	case ITEM_SWORD:	MagicItem(1); Score(500); break;
	case ITEM_SHIELD:	MagicItem(0); Score(500); break;
	}
	if (h->stars > 999) h->stars = 999;
}

/* is the hero at it? */
static int Near(ITEM *t, int edge)
{
	int dx = t->x - g_hero.x, dy = t->y - g_hero.y;

	return dx <= PX(24) - edge && dx >= -PX(24) + edge && dy <= PX(24) - edge && dy >= -PX(64) + edge;
}

static void BombTick(ITEM *t)
{
	if (t->a.anim == A_BOMB)
	{
		if (Near(t, 1) || t->a.ended) AnimStart(&t->a, t->a.spr, A_FUSE);
	}
	else if (t->a.ended)
	{
		StarThrow(STAR_BOMB, t->x, t->y - PX(24), 0, 0);
		t->used = 0;
		return;
	}
	t->show = 1;
	AnimTick(&t->a);
}

void ItemsTick(void)
{
	ITEM	*t;
	int		i, second, dx;

	for (i = 0, t = item; i < NUM_ITEMS; i++, t++)
	{
		if (!t->used || (g_frozen && !(t->timer & TAKEN))) continue;
		if (t->kind == ITEM_BOMB) { BombTick(t); continue; }
		t->show = 1;
		if (g_stage->number == STAGE_5_1 && !(t->timer & TAKEN))		/* here they stay for ever */
		{
			dx = t->x - g_view_x - PX(160);
			if (dx > PX(256) || dx < -PX(256)) { t->show = 0; continue; }
			t->timer = (t->timer + 1 & 63) - 1;
		}
		t->timer++;
		if (t->timer & TAKEN)
		{
			t->y -= PX(1);
			if ((t->timer & 0x7fff) > 32) { t->used = 0; continue; }
			if ((t->timer & 0x7fff) > 24 && (t->timer & 2)) t->show = 0;
		}
		else
		{
			second = t->timer / 60;
			if (second >= 10) { t->used = 0; continue; }
			if (second >= 7 && !(t->timer & (1 << (second - 6)))) t->show = 0;	/* blinks at the end */
			if (!(g_hero.flags & F_HURT) && !MagicBusy() && Near(t, 0))
			{
				t->timer = TAKEN;
				Sound(t->kind == ITEM_HEALTH || t->kind == ITEM_FULL ? SND_HEALTH : SND_ITEM);
				Give(t->kind);
			}
		}
		AnimTick(&t->a);
	}
}

/* in stage 4-2 they sink about as fast as the platforms */
void ItemsSink(void)
{
	ITEM	*t;
	int		i, x;

	for (i = 0, t = item; i < NUM_ITEMS; i++, t++)
	{
		if (!t->used) continue;
		x = t->x;
		t->y += x >= PX(32) && x <= PX(96) ? 0x2000 : x >= PX(128) && x <= PX(192) ? 0x6000 : 0x4000;
	}
}

void ItemsRise(int speed)
{
	ITEM	*t;
	int		i;

	for (i = 0, t = item; i < NUM_ITEMS; i++, t++) if (t->used && t->x > PX(334) && t->x < PX(624)) t->y -= speed;
}

void ItemsDraw(void)
{
	ITEM	*t;
	int		i;

	g_z = Z_ITEMS;
	for (i = 0, t = item; i < NUM_ITEMS; i++, t++)
		if (t->used && t->show)
			SpriteDraw(&t->a, (t->x >> 16) - g_cam_x, (t->y >> 16) - g_cam_y, 0, t->a.spr->clut[t->kind], 0);
	g_z = Z_SPRITES;
}
