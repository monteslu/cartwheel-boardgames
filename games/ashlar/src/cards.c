/* Ashlar's cards and city-states (cards.h). */
#include "cards.h"

#include <string.h>

#include "cartwheel/core.h"

const char *const AS_RES_NAMES[AS_RES] = { "Timber", "Stone", "Clay", "Ore", "Glass", "Linen", "Parchment" };
const char *const AS_KIND_NAMES[AS_KINDS] = { "Raw goods", "Crafted goods", "Civic", "Trade", "Army", "Learning", "Society" };
const char *const AS_SYM_NAMES[AS_SYMS] = { "Healing", "Gears", "Writing" };

#define RAW(nm, c, p) { .name = nm, .kind = AS_K_RAW, .cost = c, .prod = p }
#define CRAFT(nm, p) { .name = nm, .kind = AS_K_CRAFT, .cost = "", .prod = p }
#define CIVIC(nm, c, v, f0, f1) { .name = nm, .kind = AS_K_CIVIC, .cost = c, .vp = v, .from = { f0, f1 } }
#define MIL(nm, c, sh, f0, f1) { .name = nm, .kind = AS_K_MIL, .cost = c, .shields = sh, .from = { f0, f1 } }
#define SCI(nm, c, sy, f0, f1) { .name = nm, .kind = AS_K_SCI, .cost = c, .sym = sy, .from = { f0, f1 } }
#define PER(w, sc, co, v) .per_what = (w), .per_scope = (sc), .per_coin = (co), .per_vp = (v)
#define NEIGH AS_SCOPE_NEIGH
#define SELF AS_SCOPE_SELF

const as_card AS_CARDS[AS_CARD_TYPES] = {
  [AS_NONE] = { .name = "", .cost = "" },
  /* ── age I ── */
  [C_WOODCUTTERS] = RAW("Woodcutters", "", "T"),
  [C_ROCKCUT] = RAW("Rock Cut", "", "S"),
  [C_RIVERCLAY] = RAW("River Clay", "", "C"),
  [C_COPPERSEAM] = RAW("Copper Seam", "", "O"),
  [C_KILNFIELD] = RAW("Kiln Field", "$", "C/O"),
  [C_HILLCAMP] = RAW("Hill Camp", "$", "S/T"),
  [C_MARLPIT] = RAW("Marl Pit", "$", "S/C"),
  [C_GLASSBLOWERS] = CRAFT("Glassblowers", "G"),
  [C_WEAVERS] = CRAFT("Flax Weavers", "L"),
  [C_REEDPRESS] = CRAFT("Reed Press", "P"),
  [C_BATHHOUSE] = CIVIC("Bathhouse", "S", 3, 0, 0),
  [C_SHRINE] = CIVIC("Shrine", "", 2, 0, 0),
  [C_PLAYHOUSE] = CIVIC("Playhouse", "", 2, 0, 0),
  [C_ALMSHOUSE] = CIVIC("Almshouse", "", 3, 0, 0),
  [C_UPRIVER] = { .name = "Upriver Post", .kind = AS_K_TRADE, .cost = "", .trade = AS_TR_RAW_L },
  [C_DOWNRIVER] = { .name = "Downriver Post", .kind = AS_K_TRADE, .cost = "", .trade = AS_TR_RAW_R },
  [C_BAZAAR] = { .name = "Bazaar", .kind = AS_K_TRADE, .cost = "", .trade = AS_TR_CRAFT },
  [C_INN] = { .name = "Inn", .kind = AS_K_TRADE, .cost = "", .coins = 5 },
  [C_PALISADE] = MIL("Palisade", "T", 1, 0, 0),
  [C_MUSTERHALL] = MIL("Muster Hall", "O", 1, 0, 0),
  [C_WATCHTOWER] = MIL("Watchtower", "C", 1, 0, 0),
  [C_HERBALIST] = SCI("Herbalist", "L", 1, 0, 0),
  [C_TOOLSHOP] = SCI("Toolshop", "G", 2, 0, 0),
  [C_SCRIBES] = SCI("Scribes", "P", 3, 0, 0),
  /* ── age II ── */
  [C_SAWPIT] = RAW("Sawpit", "$", "TT"),
  [C_STONEWORKS] = RAW("Stoneworks", "$", "SS"),
  [C_BRICKFIELD] = RAW("Brickfield", "$", "CC"),
  [C_SMELTER] = RAW("Smelter", "$", "OO"),
  [C_CISTERN] = CIVIC("Cistern", "SSS", 5, C_BATHHOUSE, 0),
  [C_SUNTEMPLE] = CIVIC("Sun Temple", "TCG", 3, C_SHRINE, 0),
  [C_STATUE] = CIVIC("Hero's Statue", "OOT", 4, C_PLAYHOUSE, 0),
  [C_LAWCOURT] = CIVIC("Law Court", "CCL", 4, C_SCRIBES, 0),
  [C_AGORA] = { .name = "Agora", .kind = AS_K_TRADE, .cost = "CC", .prod = "G/L/P", .from = { C_UPRIVER, C_DOWNRIVER } },
  [C_CARAVANYARD] = { .name = "Caravan Yard", .kind = AS_K_TRADE, .cost = "TT", .prod = "T/S/C/O", .from = { C_BAZAAR, 0 } },
  [C_ORCHARD] = { .name = "Orchard Terraces", .kind = AS_K_TRADE, .cost = "", PER(AS_W_KIND(AS_K_RAW), SELF | NEIGH, 1, 0) },
  [C_SPICEMARKET] = { .name = "Spice Market", .kind = AS_K_TRADE, .cost = "", PER(AS_W_KIND(AS_K_CRAFT), SELF | NEIGH, 2, 0) },
  [C_WALLS] = MIL("City Walls", "SSS", 2, 0, 0),
  [C_HORSELINES] = MIL("Horse Lines", "CTO", 2, C_HERBALIST, 0),
  [C_BOWRANGE] = MIL("Bow Range", "TTO", 2, C_TOOLSHOP, 0),
  [C_DRILLYARD] = MIL("Drill Yard", "OOT", 2, 0, 0),
  [C_INFIRMARY] = SCI("Infirmary", "OOG", 1, C_HERBALIST, 0),
  [C_FOUNDRYSCHOOL] = SCI("Foundry School", "CCP", 2, C_TOOLSHOP, 0),
  [C_ARCHIVE] = SCI("Archive", "SSL", 3, C_SCRIBES, 0),
  [C_SCHOOLHOUSE] = SCI("Schoolhouse", "TP", 3, 0, 0),
  /* ── age III ── */
  [C_ALLGODS] = CIVIC("Hall of All Gods", "CCOGLP", 7, C_SUNTEMPLE, 0),
  [C_GARDENS] = CIVIC("Pleasure Gardens", "CCT", 5, C_STATUE, 0),
  [C_COUNCIL] = CIVIC("Council House", "SSOG", 6, 0, 0),
  [C_PALACE] = CIVIC("Royal Palace", "TSCOGLP", 8, 0, 0),
  [C_ASSEMBLY] = CIVIC("Assembly", "TTSO", 6, C_ARCHIVE, 0),
  [C_HARBOUR] = { .name = "River Harbour", .kind = AS_K_TRADE, .cost = "TOL", PER(AS_W_KIND(AS_K_RAW), SELF, 1, 1), .from = { C_AGORA, 0 } },
  [C_BEACONHALL] = { .name = "Beacon Hall", .kind = AS_K_TRADE, .cost = "SG", PER(AS_W_KIND(AS_K_TRADE), SELF, 1, 1), .from = { C_CARAVANYARD, 0 } },
  [C_GAMESFIELD] = { .name = "Games Field", .kind = AS_K_TRADE, .cost = "SSO", PER(AS_W_STAGES, SELF, 3, 1), .from = { C_INFIRMARY, 0 } },
  [C_COUNTINGHOUSE] = { .name = "Counting House", .kind = AS_K_TRADE, .cost = "CCP", PER(AS_W_KIND(AS_K_CRAFT), SELF, 2, 2) },
  [C_BASTIONS] = MIL("Bastions", "OOOS", 3, C_WALLS, 0),
  [C_ARMOURY] = MIL("Armoury", "TTOL", 3, 0, 0),
  [C_SIEGEYARD] = MIL("Siege Yard", "CCCT", 3, C_FOUNDRYSCHOOL, 0),
  [C_CHAMPIONS] = MIL("Champions' Ring", "SSSO", 3, C_DRILLYARD, 0),
  [C_HEALERS] = SCI("Healers' Lodge", "CCLP", 1, C_INFIRMARY, 0),
  [C_STARTOWER] = SCI("Star Tower", "OOGL", 2, C_FOUNDRYSCHOOL, 0),
  [C_SCROLLS] = SCI("Library of Scrolls", "TTGP", 3, C_ARCHIVE, 0),
  [C_LYCEUM] = SCI("Lyceum", "SSSG", 1, C_SCHOOLHOUSE, 0),
  [C_STUDYHALL] = SCI("Study Hall", "TPL", 2, C_SCHOOLHOUSE, 0),
  /* ── societies (age III) ── */
  [C_G_MASONS] = { .name = "Masons' Society", .kind = AS_K_GUILD, .cost = "OOCST", PER(AS_W_KIND(AS_K_RAW), NEIGH, 0, 1) },
  [C_G_ARTISANS] = { .name = "Artisans' Society", .kind = AS_K_GUILD, .cost = "OOSS", PER(AS_W_KIND(AS_K_CRAFT), NEIGH, 0, 2) },
  [C_G_TRADERS] = { .name = "Traders' Society", .kind = AS_K_GUILD, .cost = "GLP", PER(AS_W_KIND(AS_K_TRADE), NEIGH, 0, 1) },
  [C_G_SAGES] = { .name = "Sages' Society", .kind = AS_K_GUILD, .cost = "CCCLP", PER(AS_W_KIND(AS_K_SCI), NEIGH, 0, 1) },
  [C_G_WATCHERS] = { .name = "Watchers' Society", .kind = AS_K_GUILD, .cost = "CCCG", PER(AS_W_KIND(AS_K_MIL), NEIGH, 0, 1) },
  [C_G_TACTICIANS] = { .name = "Tacticians' Society", .kind = AS_K_GUILD, .cost = "OOSL", PER(AS_W_DEFEATS, NEIGH, 0, 1) },
  [C_G_SHIPWRIGHTS] = { .name = "Shipwrights' Society", .kind = AS_K_GUILD, .cost = "TTTGP",
                        PER(AS_W_KIND(AS_K_RAW) | AS_W_KIND(AS_K_CRAFT) | AS_W_KIND(AS_K_GUILD), SELF, 0, 1) },
  [C_G_SCHOLARS] = { .name = "Scholars' Society", .kind = AS_K_GUILD, .cost = "TTOOP", .sym_wild = 1 },
  [C_G_MAGISTRATES] = { .name = "Magistrates' Society", .kind = AS_K_GUILD, .cost = "TTTSL", PER(AS_W_KIND(AS_K_CIVIC), NEIGH, 0, 1) },
  [C_G_ARCHITECTS] = { .name = "Architects' Society", .kind = AS_K_GUILD, .cost = "SSCCG", PER(AS_W_STAGES, SELF | NEIGH, 0, 1) },
};

const as_instance AS_DECK[] = {
  /* age I: 21 cards at three players, 7 more at four */
  { C_WOODCUTTERS, 1, 3 }, { C_ROCKCUT, 1, 3 }, { C_RIVERCLAY, 1, 3 }, { C_COPPERSEAM, 1, 3 }, { C_KILNFIELD, 1, 3 }, { C_HILLCAMP, 1, 3 },
  { C_GLASSBLOWERS, 1, 3 }, { C_WEAVERS, 1, 3 }, { C_REEDPRESS, 1, 3 }, { C_BATHHOUSE, 1, 3 }, { C_SHRINE, 1, 3 }, { C_PLAYHOUSE, 1, 3 },
  { C_UPRIVER, 1, 3 }, { C_DOWNRIVER, 1, 3 }, { C_BAZAAR, 1, 3 }, { C_PALISADE, 1, 3 }, { C_MUSTERHALL, 1, 3 }, { C_WATCHTOWER, 1, 3 },
  { C_HERBALIST, 1, 3 }, { C_TOOLSHOP, 1, 3 }, { C_SCRIBES, 1, 3 },
  { C_WOODCUTTERS, 1, 4 }, { C_COPPERSEAM, 1, 4 }, { C_MARLPIT, 1, 4 }, { C_ALMSHOUSE, 1, 4 }, { C_INN, 1, 4 }, { C_WATCHTOWER, 1, 4 },
  { C_SCRIBES, 1, 4 },
  /* age II */
  { C_SAWPIT, 2, 3 }, { C_STONEWORKS, 2, 3 }, { C_BRICKFIELD, 2, 3 }, { C_SMELTER, 2, 3 }, { C_GLASSBLOWERS, 2, 3 }, { C_WEAVERS, 2, 3 },
  { C_REEDPRESS, 2, 3 }, { C_CISTERN, 2, 3 }, { C_SUNTEMPLE, 2, 3 }, { C_STATUE, 2, 3 }, { C_LAWCOURT, 2, 3 }, { C_AGORA, 2, 3 },
  { C_CARAVANYARD, 2, 3 }, { C_ORCHARD, 2, 3 }, { C_WALLS, 2, 3 }, { C_HORSELINES, 2, 3 }, { C_BOWRANGE, 2, 3 }, { C_INFIRMARY, 2, 3 },
  { C_FOUNDRYSCHOOL, 2, 3 }, { C_ARCHIVE, 2, 3 }, { C_SCHOOLHOUSE, 2, 3 },
  { C_SAWPIT, 2, 4 }, { C_STONEWORKS, 2, 4 }, { C_BRICKFIELD, 2, 4 }, { C_SMELTER, 2, 4 }, { C_SPICEMARKET, 2, 4 }, { C_DRILLYARD, 2, 4 },
  { C_INFIRMARY, 2, 4 },
  /* age III (plus the societies) */
  { C_ALLGODS, 3, 3 }, { C_GARDENS, 3, 3 }, { C_COUNCIL, 3, 3 }, { C_PALACE, 3, 3 }, { C_ASSEMBLY, 3, 3 }, { C_HARBOUR, 3, 3 },
  { C_BEACONHALL, 3, 3 }, { C_GAMESFIELD, 3, 3 }, { C_BASTIONS, 3, 3 }, { C_ARMOURY, 3, 3 }, { C_SIEGEYARD, 3, 3 }, { C_HEALERS, 3, 3 },
  { C_STARTOWER, 3, 3 }, { C_SCROLLS, 3, 3 }, { C_LYCEUM, 3, 3 }, { C_STUDYHALL, 3, 3 },
  { C_GARDENS, 3, 4 }, { C_HARBOUR, 3, 4 }, { C_COUNTINGHOUSE, 3, 4 }, { C_CHAMPIONS, 3, 4 }, { C_ARMOURY, 3, 4 }, { C_SCROLLS, 3, 4 },
};
const int AS_DECK_N = (int)(sizeof AS_DECK / sizeof AS_DECK[0]);

const as_civ AS_CIV[AS_CIVS] = {
  { "Corvessa", "the Bronze Sentinel", AS_ORE, { { "CC", 3, 0, 0, 0 }, { "OOO", 0, 2, 0, 0 }, { "OOOO", 7, 0, 0, 0 } } },
  { "Phaleris", "the Harbour Beacon", AS_GLASS, { { "SS", 3, 0, 0, 0 }, { "OO", 0, 0, 0, AS_P_ANY_RAW }, { "GG", 7, 0, 0, 0 } } },
  { "Ithenne", "the Moon Temple", AS_PARCHMENT, { { "SS", 3, 0, 0, 0 }, { "TT", 0, 0, 9, 0 }, { "PP", 7, 0, 0, 0 } } },
  { "Ushkar", "the Hanging Terraces", AS_CLAY, { { "CC", 3, 0, 0, 0 }, { "TTT", 0, 0, 0, AS_P_SYM_WILD }, { "CCCC", 7, 0, 0, 0 } } },
  { "Tavros", "the Grove of Oaths", AS_TIMBER, { { "TT", 3, 0, 0, 0 }, { "SS", 0, 0, 0, AS_P_TRADE_RAW }, { "OO", 7, 0, 0, 0 } } },
  { "Mellos", "the Tomb of Kings", AS_LINEN, { { "CC", 3, 0, 0, 0 }, { "OO", 0, 0, 0, AS_P_TRADE_CRAFT }, { "LL", 7, 0, 0, 0 } } },
  { "Khemra", "the Great Stair", AS_STONE, { { "SS", 3, 0, 0, 0 }, { "TTT", 5, 0, 0, 0 }, { "SSSS", 7, 0, 0, 0 } } },
};

static int res_of(char c) {
  switch (c) {
  case 'T': return AS_TIMBER;
  case 'S': return AS_STONE;
  case 'C': return AS_CLAY;
  case 'O': return AS_ORE;
  case 'G': return AS_GLASS;
  case 'L': return AS_LINEN;
  case 'P': return AS_PARCHMENT;
  default: return -1;
  }
}

void as_parse_cost(const char *s, uint8_t cost[AS_RES], uint8_t *coins) {
  memset(cost, 0, AS_RES);
  *coins = 0;
  for (; s && *s; s++) {
    if (*s == '$') { (*coins)++; continue; }
    int r = res_of(*s);
    if (r < 0) CW_FATAL("ashlar: bad cost letter '%c'", *s);
    cost[r]++;
  }
}

static as_parsed PARSED[AS_CARD_TYPES];
static int parsed_ready;

const as_parsed *as_card_parsed(int card) {
  if (!parsed_ready) {
    for (int c = 1; c < AS_CARD_TYPES; c++) {
      as_parsed *p = &PARSED[c];
      as_parse_cost(AS_CARDS[c].cost, p->cost, &p->coin_cost);
      const char *pr = AS_CARDS[c].prod;
      p->prod_mask = 0, p->prod_n = 0;
      if (pr && *pr) {
        if (strchr(pr, '/')) {
          for (const char *q = pr; *q; q++)
            if (*q != '/') p->prod_mask |= (uint8_t)(1u << res_of(*q));
          p->prod_n = 1;
        } else {
          p->prod_mask = (uint8_t)(1u << res_of(pr[0]));
          p->prod_n = (uint8_t)strlen(pr);
        }
      }
    }
    parsed_ready = 1;
  }
  if (card <= 0 || card >= AS_CARD_TYPES) CW_FATAL("ashlar: card %d out of range", card);
  return &PARSED[card];
}

int as_type(int inst) {
  if (inst >= 0 && inst < AS_DECK_N) return AS_DECK[inst].card;
  if (inst >= AS_DECK_N && inst < AS_DECK_N + AS_GUILDS) return AS_FIRST_GUILD + (inst - AS_DECK_N);
  CW_FATAL("ashlar: card instance %d out of range", inst);
  return 0;
}

int as_inst_of(int card) {
  if (card >= AS_FIRST_GUILD) return AS_DECK_N + (card - AS_FIRST_GUILD);
  for (int i = 0; i < AS_DECK_N; i++)
    if (AS_DECK[i].card == card) return i;
  CW_FATAL("ashlar: card %d has no instance", card);
  return -1;
}
