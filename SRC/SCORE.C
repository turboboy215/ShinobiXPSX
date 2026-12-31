/*
	SCORE.C - points, the high score, and the bonuses at the end of a stage.
	The original's routine is at 0x06062AFC.
*/
#include "GAME.H"

#define MOST_POINTS	99999990

int g_score, g_high;
int g_life_bonus, g_knife_bonus, g_damage_bonus;
static int unhurt;						/* has not died in this stage */

/* a life for every 30000, 60000 or 90000 points: easy, normal, hard */
void Score(int points)
{
	int each = 30000 * (g_level + 1), before = g_score / each;

	g_score += points;
	if (g_score > MOST_POINTS) g_score = MOST_POINTS;
	if (g_score > g_high) g_high = g_score;
	if (g_score / each <= before) return;
	if (g_lives < 99) g_lives++;
	Sound(SND_LIFE);
}

/* the first section of a stage begins, also after a continue */
void BonusStart(void)
{
	g_knife_bonus = 5000;
	unhurt = 1;
}

/* he has thrown a shuriken */
void BonusThrown(void) { g_knife_bonus = 0; }

void BonusDied(void) { g_knife_bonus = unhurt = 0; }

/* the end of the second section */
void BonusCount(void)
{
	g_life_bonus = g_hero.health * 1000;
	g_damage_bonus = unhurt && g_hero.health >= HERO_HEALTH ? 10000 : 0;
	Score(5000);
}
