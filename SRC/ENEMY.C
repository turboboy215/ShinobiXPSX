/*
	ENEMY.C - the list of enemies, and what they all have in common.
	What each kind does is in NINJA.C, FIGHTER.C, STAFF.C, SWORD.C, HANNYA.C,
	KUNAI.C, HEADS.C, SAKYOU.C, UKYOU.C, WINGED.C, SOLDIER.C, MUTANT.C,
	SICKLE.C, DANCER.C, BOMBER.C, SNAKE.C, MASTER.C, KORYU.C, HAWK.C, BALL.C,
	ROBOT.C, TUNNEL.C and KAZUMA.C.
*/
#include "GAME.H"

#define GRAVITY		0x6f00

ENEMY g_enemy[NUM_ENEMIES];
int g_boss, g_boss_full;

ENEMY *EnemyAdd(int kind, int x, int y, int way, int item)
{
	ENEMY	*e;
	int		i;

	for (i = 0, e = g_enemy; i < NUM_ENEMIES; i++, e++) if (!e->kind) break;
	if (i == NUM_ENEMIES) return 0;
	bzero((u_char *)e, sizeof(*e));
	e->kind = kind;
	e->way = way;
	e->item = item;
	e->b.x = e->b.old_x = x;
	e->b.y = e->b.old_y = y;
	e->b.flags = F_NEW;
	e->b.a.frame = -1;
	return e;
}

void EnemiesStart(void)
{
	PLACE	*p = (PLACE *)((char *)g_stage + g_stage->places);
	int		i;

	bzero((u_char *)g_enemy, sizeof(g_enemy));
	g_boss = g_boss_full = 0;
	for (i = g_stage->num_places; i > 0; i--, p++)
		if (p->kind < 0x1000) EnemyAdd(p->kind, p->x << 16, p->y << 16, p->way, p->item);
}

/* the end of an enemy: he goes up in smoke and may leave something */
void EnemyDrops(ENEMY *e)
{
	Burst(e->b.x, e->b.y);
	ItemDrop(e->item, e->b.x, e->b.y);
	e->item = ITEM_NONE;
	Score(e->kind == E_NINJA && e->way != 6 ? 100 : e->kind == E_HEAD || e->kind == E_SOLDIER || e->kind == E_HAWK ? 300 :
		e->kind == E_SICKLE || e->kind == E_BALL ? 800 : 200);
}

/* everyone comes back, except those right where the hero starts again */
void EnemiesBack(void)
{
	ENEMY	*e;
	int		i, dx, dy;

	EnemiesStart();
	for (i = 0, e = g_enemy; i < NUM_ENEMIES; i++, e++)
	{
		dx = e->b.x - g_hero.x;
		dy = e->b.y - g_hero.y;
		if (dx > -(160 << 16) && dx < 160 << 16 && dy > -(160 << 16) && dy < 160 << 16) e->kind = 0;
	}
}

int EnemyFar(ENEMY *e, int limit)
{
	int dx = e->b.x - g_view_x - (160 << 16), dy = e->b.y - g_view_y - (160 << 16);

	if (dx < 0) dx = -dx;
	if (dy < 0) dy = -dy;
	return dx >= limit || dy >= 256 << 16;
}

void EnemyFace(ENEMY *e)
{
	e->b.flags &= ~F_LEFT;
	if (g_hero.x < e->b.x) e->b.flags |= F_LEFT;
}

/* starts the animation when the state has changed */
void EnemyNewState(ENEMY *e)
{
	if (e->b.state == e->b.old_state) return;
	e->b.old_state = e->b.state;
	AnimStart(&e->b.a, e->b.a.spr, e->b.state);
}

/* works out a leap: how fast up (e->hop), and how fast sideways (e->plan), to come down
   at the hero. Both in 1/16 pixels per tick. low and high are the slowest and the fastest
   start, and top is how many pixels above the hero he wants to be on the way */
void EnemyLeap(ENEMY *e, int low, int high, int top)
{
	int up = 0, way = 0, n = 0, d = e->b.y - g_hero.y, t;

	top <<= 16;
	if (d > 0) do { up += GRAVITY; way += up; n++; } while (way < d);
	e->hop = up >> 12;
	if (n < low / GRAVITY) n = low / GRAVITY;
	else if (n > high / GRAVITY) n = high / GRAVITY;
	if (d < top) for (t = top, up = 0; t > d; n++) { t += up; up -= GRAVITY; }
	e->plan = ((e->b.flags & F_LEFT ? 24 << 16 : -(24 << 16)) + g_hero.x - e->b.x) / n >> 12;
}

void EnemyInside(ENEMY *e)
{
	int right = (g_stage->width - 24) << 16;

	if (e->b.x < g_left_limit + (24 << 16)) e->b.x = g_left_limit + (24 << 16);
	if (e->b.x > right) e->b.x = right;
}

int EnemyTouch(ENEMY *e, int damage, int can_guard)
{
	HERO *h = &g_hero;

	if (can_guard && HitTest(&e->b, BOX_WEAPON, h, BOX_GUARD) && (h->flags & F_LEFT) != (e->b.flags & F_LEFT))
	{
		Effect(FX_CLANK, g_hit_x, g_hit_y, (h->flags & F_LEFT) != 0, 0);
		h->signs |= SIGN_GUARDED;
		Sound(SND_CLANK);
		return 2;
	}
	if (h->safe || (h->flags & F_HURT) || (h->signs & (SIGN_AUTO | SIGN_FROZEN))) return 0;
	if (!HitTest(&e->b, BOX_WEAPON, h, BOX_BODY)) return 0;
	Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
	HeroHurt(damage, g_hit_x, 0);
	return 1;
}

int EnemyHitsHero(ENEMY *e, int damage)
{
	int hit = EnemyTouch(e, damage, 1);

	if (hit == 1) Sound(SND_HERO_HIT);
	return hit;
}

int HeroHitsEnemy(ENEMY *e)
{
	HERO	*h = &g_hero;
	int		weak;

	if (e->b.flags & F_HURT) return 0;
	weak = HitTest(&e->b, BOX_WEAK, h, BOX_WEAPON);
	if (!weak && HitTest(&e->b, BOX_GUARD, h, BOX_WEAPON) &&
		(e->kind == E_HANNYA || e->kind == E_DANCER || e->kind == E_ROBOT || (h->flags & F_LEFT) != (e->b.flags & F_LEFT)))
	{
		Effect(FX_CLANK, g_hit_x, g_hit_y, (e->b.flags & F_LEFT) != 0, 0);
		h->signs |= SIGN_HIT;
		Sound(SND_CLANK);
		return 1;
	}
	if (!weak && !HitTest(&e->b, BOX_BODY, h, BOX_WEAPON))
	{
		if (e->kind == E_DANCER || !GhostHits(&e->b)) return 0;
		Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
		e->b.flags |= F_HURT;
		e->b.health--;
		h->signs |= SIGN_HIT;
		Sound(SND_HIT);
		return 2;
	}
	Effect(FX_HIT, g_hit_x, g_hit_y, 0, 0);
	e->b.flags |= F_HURT;
	e->b.health -= MagicSlash();
	h->signs |= SIGN_HIT;
	Sound(SND_HIT);
	return 2;
}

static void EnemyTick(ENEMY *e)
{
	e->show = 0;
	if (e->kind == E_NINJA) NinjaTick(e);
	else if (e->kind == E_FIGHTER) FighterTick(e);
	else if (e->kind == E_STAFF) StaffTick(e);
	else if (e->kind == E_SWORD || e->kind == E_SWORD_B) SwordTick(e);
	else if (e->kind == E_HANNYA) HannyaTick(e);
	else if (e->kind == E_KUNAI) KunaiTick(e);
	else if (e->kind == E_HEAD) HeadTick(e);
	else if (e->kind == E_SAKYOU) SakyouTick(e);
	else if (e->kind == E_UKYOU) UkyouTick(e);
	else if (e->kind == E_SICKLE) SickleTick(e);
	else if (e->kind == E_MUTANT) MutantTick(e);
	else if (e->kind == E_DANCER) DancerTick(e);
	else if (e->kind == E_BOMBER) BomberTick(e);
	else if (e->kind == E_WINGED) WingedTick(e);
	else if (e->kind == E_SOLDIER) SoldierTick(e);
	else if (e->kind == E_SNAKE) SnakeTick(e);
	else if (e->kind == E_MASTER) MasterTick(e);
	else if (e->kind == E_KORYU) KoryuTick(e);
	else if (e->kind == E_HAWK) HawkTick(e);
	else if (e->kind == E_BALL) BallTick(e);
	else if (e->kind == E_ROBOT) RobotTick(e);
	else if (e->kind == E_CAPSULE) TankTick(e);
	else if (e->kind == E_KAZUMA) KazumaTick(e);
	e->b.touch &= ~T_ONTOP;
}

void EnemiesTick(void)
{
	int i;

	for (i = 0; i < NUM_ENEMIES; i++) EnemyTick(&g_enemy[i]);
}

/* Time stands still for them, but if one of them has just begun something new, its first
   picture still comes */
void EnemiesWait(void)
{
	ENEMY	*e;
	int		i, was;

	for (i = 0, e = g_enemy; i < NUM_ENEMIES; i++, e++)
	{
		if (!e->kind || (e->b.flags & F_NEW) || !e->b.a.spr) continue;
		if (!e->show && (e->kind != E_NINJA || EnemyFar(e, (e->way == 5 ? 280 : 256) << 16))) continue;		/* some hide until he is near */
		if (e->kind == E_SAKYOU) SakyouWait();
		was = e->b.a.wait;
		e->b.a.wait = 1;
		AnimTick(&e->b.a);
		e->b.a.wait = was;
	}
}

/* one half of a fighter that was cut in two: it falls and fades */
static void HalfDraw(ENEMY *e, int anim, int x, int y)
{
	ANIM a;

	AnimStart(&a, e->b.a.spr, anim);
	AnimTick(&a);
	SpriteDraw(&a, x, y, (e->b.flags & F_LEFT) != 0, e->b.a.spr->clut[1], e->fade);
}

void EnemiesDraw(void)
{
	ENEMY	*e;
	SPRITES	*s;
	int		i, x, y, left, d, clut;

	for (i = 0, e = g_enemy; i < NUM_ENEMIES; i++, e++)
	{
		if (!e->kind || !e->show) continue;
		if (e->kind == E_HANNYA) { HannyaDraw(e); continue; }
		if (e->kind == E_HEAD) { HeadDraw(e); continue; }
		if (e->kind == E_SAKYOU) { SakyouDraw(e); continue; }
		if (e->kind == E_UKYOU) { UkyouDraw(e); continue; }
		if (e->kind == E_MUTANT) { MutantDraw(e); continue; }
		if (e->kind == E_DANCER) { DancerDraw(e); continue; }
		if (e->kind == E_SNAKE) { SnakeDraw(e); continue; }
		if (e->kind == E_MASTER) { MasterDraw(e); continue; }
		if (e->kind == E_KORYU) { KoryuDraw(e); continue; }
		if (e->kind == E_HAWK) { HawkDraw(e); continue; }
		if (e->kind == E_BALL) { BallDraw(e); continue; }
		if (e->kind == E_ROBOT) { RobotDraw(e); continue; }
		if (e->kind == E_CAPSULE) { TankDraw(e); continue; }
		if (e->kind == E_KAZUMA) { KazumaDraw(e); continue; }
		s = e->b.a.spr;
		x = (e->b.x >> 16) - g_cam_x;
		y = (e->b.y >> 16) - g_cam_y;
		left = (e->b.flags & F_LEFT) != 0;
		if (e->kind == E_FIGHTER && e->b.state == 10)
		{
			d = e->count * 0x1800;					/* how far the halves are apart */
			HalfDraw(e, 8, ((e->b.x + (left ? d : -d)) >> 16) - g_cam_x, ((e->b.y + d) >> 16) - g_cam_y);
			HalfDraw(e, 9, x, y);
			continue;
		}
		clut = e->kind == E_NINJA && e->way == 6 ? 2 : e->kind == E_SWORD || e->kind == E_SWORD_B ? SwordClut(e) : 0;
		if ((e->kind == E_NINJA && e->b.state == 15 && (e->b.a.flags & 3)) ||
			(e->kind == E_STAFF && e->b.state == 13 && (e->b.a.flags & 3) == 1) ||
			(e->kind == E_BOMBER && e->b.state == 15 && (e->b.a.flags & 3) == 1) ||
			(e->kind == E_KUNAI && e->b.state == 14 && (e->b.a.flags & 3) == 1))
			SpriteDraw(&e->half, x, y, left, s->clut[clut + 1], e->half.flags & 3);
		if ((e->kind == E_SWORD || e->kind == E_SWORD_B) && e->b.state == 10 && e->b.a.ended)
			SpriteDraw(&e->half, x, y, left, s->clut[1], e->half.flags & 3);
		if (e->kind == E_WINGED) WingedDraw(e, x, y);
		if (e->kind == E_SOLDIER) SoldierDraw(e, x, y);
		/* these two step out from behind something */
		if ((e->kind == E_SWORD && e->b.state == 17) || (e->kind == E_STAFF && e->b.state == 19)) g_z = Z_FAR;
		SpriteDraw(&e->b.a, x, y, left, e->kind == E_SICKLE ? SickleDraw(e, x, y) : s->clut[clut], e->fade);
		g_z = Z_SPRITES;
	}
}
