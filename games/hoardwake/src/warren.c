/* Hoardwake: the warren (rooms and tunnels), the cards and the cache tokens. Our own map, names and numbers. */
#include "rules.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* the grid runs 0..12 across and 0..8 down the board; the deep line lies between rows 3.2 and 4.8 */
const hw_room HW_ROOM[HW_ROOMS] = {
  /* the upper halls */
  [0] = { "Gate Hall", 1.0f, 0.2f, RM_PLAIN, 0, 0 },
  [1] = { "Guard Post", 3.5f, 0.0f, RM_MINOR, 0, 0 },
  [2] = { "Old Larder", 6.0f, 0.2f, RM_PLAIN, 0, 0 },
  [3] = { "Bell Loft", 8.6f, 0.0f, RM_TREASURE, 0, 5 },
  [4] = { "Lantern Shop", 11.2f, 0.3f, RM_SHOP, 0, 0 },
  [5] = { "Mossy Steps", 0.2f, 1.9f, RM_MINOR, 0, 0 },
  [6] = { "Echo Hall", 2.5f, 1.6f, RM_PLAIN, 0, 0 },
  [7] = { "Still Spring", 4.8f, 1.7f, RM_MINOR, 0, 0 },
  [8] = { "Sunken Chapel", 7.2f, 1.6f, RM_CRYSTAL, 0, 0 },
  [9] = { "Watch Gallery", 9.6f, 1.8f, RM_TREASURE, 0, 7 },
  [10] = { "Rat Warren", 12.0f, 1.7f, RM_MINOR, 0, 0 },
  [11] = { "Stair Down", 1.4f, 3.3f, RM_PLAIN, 0, 0 },
  [12] = { "Bone Pit", 3.7f, 3.2f, RM_PLAIN, 0, 0 },
  [13] = { "Glass Grotto", 6.0f, 3.3f, RM_CRYSTAL, 0, 0 },
  [14] = { "Cold Forge", 8.4f, 3.2f, RM_MINOR, 0, 0 },
  [15] = { "Long Stair", 11.0f, 3.3f, RM_PLAIN, 0, 0 },
  /* the depths */
  [16] = { "Sunk Vault", 0.6f, 4.9f, RM_TREASURE, 1, 10 },
  [17] = { "Fungus Grove", 3.0f, 4.8f, RM_MAJOR, 1, 0 },
  [18] = { "Deep Market", 5.6f, 4.9f, RM_SHOP, 1, 0 },
  [19] = { "Glimmer Cave", 8.0f, 4.8f, RM_CRYSTAL, 1, 0 },
  [20] = { "Drowned Hall", 10.6f, 4.9f, RM_TREASURE, 1, 15 },
  [21] = { "Ember Pit", 1.6f, 6.5f, RM_CRYSTAL, 1, 0 },
  [22] = { "Bone Throne", 4.2f, 6.4f, RM_TREASURE, 1, 20 },
  [23] = { "Chasm Bridge", 6.8f, 6.3f, RM_MAJOR, 1, 0 },
  [24] = { "Egg Hollow", 9.3f, 6.5f, RM_TREASURE, 1, 25 },
  [25] = { "Black Pool", 12.0f, 6.4f, RM_MAJOR, 1, 0 },
  [26] = { "Hoard Chamber", 6.4f, 8.0f, RM_TREASURE, 1, 30 },
  [27] = { "Sulfur Vent", 3.0f, 8.0f, RM_MINOR, 1, 0 },
  [28] = { "Deep Shrine", 10.0f, 8.0f, RM_MINOR, 1, 0 },
};

/* a, b, boots, fangs, locked, one way (a to b only) */
const hw_edge HW_EDGE[] = {
  { 0, HW_OUTSIDE, 1, 0, 0, 0 },
  { 0, 1, 1, 0, 0, 0 },
  { 0, 5, 1, 0, 0, 0 },
  { 0, 6, 1, 0, 0, 0 },
  { 1, 2, 1, 1, 0, 0 },
  { 1, 6, 1, 0, 0, 0 },
  { 2, 3, 2, 0, 0, 0 },
  { 2, 7, 1, 0, 0, 0 },
  { 3, 4, 1, 0, 0, 0 },
  { 3, 9, 1, 1, 0, 0 },
  { 4, 10, 1, 0, 0, 0 },
  { 6, 7, 2, 0, 0, 0 },
  { 5, 11, 1, 0, 0, 0 },
  { 6, 11, 1, 1, 0, 0 },
  { 7, 12, 1, 0, 0, 0 },
  { 7, 8, 1, 0, 0, 0 },
  { 8, 13, 1, 0, 0, 1 },
  { 8, 9, 2, 0, 0, 0 },
  { 9, 14, 1, 0, 0, 0 },
  { 9, 10, 1, 0, 1, 0 },
  { 10, 15, 2, 0, 0, 0 },
  { 11, 12, 1, 0, 0, 0 },
  { 12, 13, 2, 1, 0, 0 },
  { 13, 14, 1, 0, 0, 0 },
  { 14, 15, 1, 0, 0, 0 },
  { 11, 16, 1, 0, 0, 0 },
  { 12, 17, 2, 1, 0, 0 },
  { 13, 18, 1, 0, 0, 0 },
  { 14, 19, 1, 2, 0, 0 },
  { 15, 20, 1, 0, 0, 0 },
  { 16, 17, 1, 0, 0, 0 },
  { 17, 18, 1, 0, 0, 0 },
  { 18, 19, 2, 0, 0, 0 },
  { 19, 20, 1, 0, 1, 0 },
  { 16, 21, 1, 1, 0, 0 },
  { 17, 22, 2, 0, 0, 0 },
  { 18, 23, 1, 0, 0, 0 },
  { 19, 24, 1, 1, 0, 0 },
  { 20, 25, 2, 0, 0, 0 },
  { 21, 22, 1, 0, 0, 0 },
  { 22, 23, 1, 1, 0, 0 },
  { 23, 24, 2, 0, 0, 0 },
  { 24, 25, 1, 0, 0, 0 },
  { 21, 27, 1, 0, 0, 0 },
  { 22, 27, 1, 0, 0, 0 },
  { 22, 26, 2, 2, 0, 0 },
  { 23, 26, 1, 0, 1, 0 },
  { 24, 28, 1, 0, 0, 0 },
  { 25, 28, 1, 1, 0, 0 },
  { 26, 28, 2, 0, 0, 0 },
  { 25, 15, 2, 0, 0, 1 },
};
const int HW_NEDGES = (int)(sizeof HW_EDGE / sizeof HW_EDGE[0]);

/* name, kind, cost, skill, sword, boot, noise, gold, draw, heal, rune, trash, pts, acquire noise, danger, mark, copies,
 * fx, text */
const hw_card HW_CARD[HW_NCARDS] = {
  [C_PILFER] = { "Pilfer", K_START, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, FX_NONE, "1 skill" },
  [C_CLATTER] = { "Clatter", K_START, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, FX_NONE, "Makes 1 noise" },
  [C_TIPTOE] = { "Tiptoe", K_START, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, FX_NONE, "1 boot" },
  [C_SCURRY] = { "Scurry", K_START, 0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, FX_NONE, "1 skill and 1 boot" },
  [C_SELLSWORD] = { "Sellsword", K_RESERVE, 2, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 12, FX_NONE, "2 swords" },
  [C_PATHFINDER] = { "Pathfinder", K_RESERVE, 3, 2, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 12, FX_NONE, "2 skill and 1 boot" },
  [C_LEDGER] = { "Old Ledger", K_RESERVE, 7, 0, 0, 0, 0, 0, 0, 0, 0, 0, 7, 0, 0, 0, 10, FX_NONE, "Worth 7 points at the end" },
  [C_RAT] = { "Cave Rat", K_MONSTER, 2, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, FX_NONE, "Defeat for 1 gold. Always there" },
  [C_TORCH] = { "Torchbearer", K_HERO, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, FX_NONE, "1 skill and 1 sword" },
  [C_RUNNER] = { "Tunnel Runner", K_HERO, 3, 0, 0, 2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, FX_NONE, "2 boots, makes 1 noise" },
  [C_HUSHFOOT] = { "Hushfoot", K_HERO, 3, 1, 0, 0, -2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, FX_NONE, "1 skill, hushes 2 noise" },
  [C_SCROUNGER] = { "Scrounger", K_HERO, 3, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 2, FX_NONE, "1 skill and 1 gold" },
  [C_BRAWLER] = { "Brawler", K_HERO, 4, 0, 3, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, FX_NONE, "3 swords, makes 1 noise" },
  [C_LOCKPICK] = { "Lockpick Kit", K_ITEM, 3, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, FX_NONE, "2 skill" },
  [C_LADDER] = { "Rope Ladder", K_ITEM, 3, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 2, FX_NONE, "1 boot, draw 1 card" },
  [C_SMOKE] = { "Smoke Pouch", K_ITEM, 4, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 2, FX_NONE, "1 rune step: into a next room, past footprints and fangs" },
  [C_AXE] = { "Battle Axe", K_ITEM, 5, 0, 2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, FX_NONE, "2 swords and 1 boot" },
  [C_SAGE] = { "Sage", K_HERO, 5, 2, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 2, FX_NONE, "2 skill, draw 1 card" },
  [C_MAP] = { "Treasure Map", K_ITEM, 4, 1, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 2, FX_NONE, "1 skill. Worth 2 points at the end" },
  [C_IDOL] = { "Gilded Idol", K_ITEM, 6, 0, 0, 0, 0, 1, 0, 0, 0, 0, 4, 2, 0, 1, 1, FX_NONE, "1 gold. Worth 4 points. Buying it makes 2 noise" },
  [C_HERBALIST] = { "Herbalist", K_HERO, 4, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 2, FX_NONE, "1 skill, heal 1 wound" },
  [C_DIVER] = { "Deep Diver", K_HERO, 5, 0, 1, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, FX_NONE, "1 sword and 2 boots" },
  [C_ROBBER] = { "Grave Robber", K_HERO, 5, 0, 0, 0, 2, 3, 0, 0, 0, 0, 0, 0, 0, 1, 2, FX_NONE, "3 gold, makes 2 noise" },
  [C_CLOAK] = { "Shadow Cloak", K_ITEM, 5, 0, 0, 1, -1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 2, FX_NONE, "1 boot, hushes 1 noise. Worth 1 point" },
  [C_CHRONICLER] = { "Chronicler", K_HERO, 6, 3, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 1, FX_NONE, "3 skill. Worth 2 points" },
  [C_SLAYER] = { "Wyrmslayer", K_HERO, 7, 0, 4, 0, 0, 0, 0, 0, 0, 0, 2, 0, 1, 0, 1, FX_NONE, "4 swords. Worth 2 points" },
  [C_QUEEN] = { "Thief Queen", K_HERO, 7, 2, 0, 0, 0, 2, 1, 0, 0, 0, 3, 0, 0, 1, 1, FX_NONE, "2 skill, 2 gold, draw 1 card. Worth 3 points" },
  [C_CLEANSER] = { "Cleanser", K_HERO, 3, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 2, FX_NONE, "1 skill. You may remove 1 card from your deck for good" },
  [C_BARD] = { "Loud Bard", K_HERO, 2, 0, 0, 0, 2, 0, 2, 0, 0, 0, 0, 0, 0, 0, 2, FX_NONE, "Draw 2 cards, makes 2 noise" },
  [C_RINGLEADER] = { "Ringleader", K_HERO, 4, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, FX_RINGLEADER, "1 skill, and 1 more for each other hero you play this turn" },
  [C_GONG] = { "Alarm Gong", K_DEVICE, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, FX_GONG, "Device: every rival still inside makes 2 noise" },
  [C_RUNEDOOR] = { "Rune Door", K_DEVICE, 3, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 2, FX_NONE, "Device: 1 rune step this turn" },
  [C_POOL] = { "Scrying Pool", K_DEVICE, 3, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 2, FX_NONE, "Device: draw 2 cards now" },
  [C_FONT] = { "Healing Font", K_DEVICE, 3, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 1, FX_NONE, "Device: heal 2 wounds" },
  [C_BAT] = { "Cave Bat", K_MONSTER, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 2, FX_NONE, "Defeat for 1 gold" },
  [C_GHOUL] = { "Ghoul", K_MONSTER, 2, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 2, FX_NONE, "Defeat for 1 gold and heal 1 wound" },
  [C_TROLL] = { "Mire Troll", K_MONSTER, 3, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 1, 2, FX_NONE, "Defeat for 3 gold" },
  [C_GOLEM] = { "Stone Golem", K_MONSTER, 4, 0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 1, FX_NONE, "Defeat for 4 gold" },
  [C_IMP] = { "Fire Imp", K_MONSTER, 2, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 1, 1, 2, FX_NONE, "Defeat for 2 gold. Danger while in the row" },
  [C_WRAITH] = { "Shadow Wraith", K_MONSTER, 5, 0, 0, 0, 0, 3, 2, 0, 0, 0, 0, 0, 1, 0, 1, FX_NONE, "Defeat for 3 gold and draw 2 cards. Danger while in the row" },
};

const hw_secret HW_SECRET[HW_NSECRETS] = {
  [S_PURSE] = { "Purse", 2, 0, 0, 0, 0, 4, "2 gold" },
  [S_SALVE] = { "Salve", 0, 1, 0, 0, 0, 3, "Heal 1 wound" },
  [S_SPARK] = { "Spark", 0, 0, 2, 0, 0, 2, "2 skill this turn" },
  [S_QUICK] = { "Quickstep", 0, 0, 0, 1, 0, 2, "1 boot this turn" },
  [S_COFFER] = { "Coffer", 5, 0, 0, 0, 0, 2, "5 gold" },
  [S_CHALICE] = { "Chalice", 0, 0, 0, 0, 7, 2, "Worth 7 points" },
  [S_BALM] = { "Great Balm", 0, 3, 0, 0, 0, 1, "Heal 3 wounds" },
};

const char *const HW_GOOD_NAME[HW_NGOODS] = { "Key", "Satchel", "Crown" };

/* ── a card's rule in words (the tooltips and the focus panel), every number from HW_CARD ── */
static void add(char *out, size_t cap, bool *first, const char *fmt, ...) {
  size_t l = strlen(out);
  if (l + 2 >= cap) return;
  if (!*first) snprintf(out + l, cap - l, ", "), l += 2;
  *first = false;
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(out + l, cap - l, fmt, ap);
  va_end(ap);
}
static const char *s_(int n) { return n == 1 ? "" : "s"; }
void hw_card_words(int card, char *out, size_t cap) {
  const hw_card *c = &HW_CARD[card];
  out[0] = 0;
  bool first = true;
  char gives[200] = "";
  if (c->skill) add(gives, sizeof gives, &first, "%d skill", c->skill);
  if (c->fx == FX_RINGLEADER) add(gives, sizeof gives, &first, "1 more skill for each other hero played this turn");
  if (c->sword) add(gives, sizeof gives, &first, "%d sword%s", c->sword, s_(c->sword));
  if (c->boot) add(gives, sizeof gives, &first, "%d boot%s", c->boot, s_(c->boot));
  if (c->gold) add(gives, sizeof gives, &first, "%d gold", c->gold);
  if (c->rune) add(gives, sizeof gives, &first, "%d rune step%s", c->rune, s_(c->rune));
  if (c->draw) add(gives, sizeof gives, &first, "draw %d card%s", c->draw, s_(c->draw));
  if (c->heal) add(gives, sizeof gives, &first, "heal %d wound%s", c->heal, s_(c->heal));
  if (c->trash) add(gives, sizeof gives, &first, "remove %d card%s from your deck for good", c->trash, s_(c->trash));
  if (c->noise > 0) add(gives, sizeof gives, &first, "makes %d noise", c->noise);
  if (c->noise < 0) add(gives, sizeof gives, &first, "hushes %d noise", -c->noise);
  if (c->fx == FX_GONG) add(gives, sizeof gives, &first, "every rival still inside makes %d noise", HW_GONG_NOISE);
  const char *lead = c->kind == K_MONSTER ? "Defeat it: " : c->kind == K_DEVICE ? "Used at once, then gone: " : "Played: ";
  if (gives[0]) snprintf(out, cap, "%s%s.", lead, gives);
  size_t l = strlen(out);
  if (c->pts) snprintf(out + l, cap - l, "%sWorth %d point%s at the end.", l ? " " : "", c->pts, s_(c->pts)), l = strlen(out);
  if (c->acq_noise) snprintf(out + l, cap - l, "%sBuying it makes %d noise.", l ? " " : "", c->acq_noise), l = strlen(out);
  if (c->danger) snprintf(out + l, cap - l, "%sDanger: %d more cube each time the dragon wakes while it is in the row.", l ? " " : "", c->danger), l = strlen(out);
  if (c->mark) snprintf(out + l, cap - l, "%sComing into the row it wakes the dragon.", l ? " " : "");
}
