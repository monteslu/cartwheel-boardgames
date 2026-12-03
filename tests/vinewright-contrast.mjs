// Vinewright: every text colour and every symbol the game draws against what it is drawn on, as WCAG 2 contrast ratios (numbers, not
// by eye). Body text needs 4.5:1, large text (24 px at 1080 lines and up) 3:1. A see-through backdrop is blended over
// the lightest and the darkest thing under it (the oak table, the turf, the soil, the board) and the worse ratio
// counts. The colours are the ones in games/vinewright/src/view.c. CONTROL that must fail: a seat's blue as text on the
// oak table, the case the rule was made for.
//
//   node tests/vinewright-contrast.mjs
const hex = (h) => [(h >> 16) & 255, (h >> 8) & 255, h & 255].map((v) => v / 255);
const rgb = (r, g, b) => [r, g, b];
const lin = (c) => (c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4);
const lum = (c) => 0.2126 * lin(c[0]) + 0.7152 * lin(c[1]) + 0.0722 * lin(c[2]);
const ratio = (a, b) => { const x = lum(a), y = lum(b); return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05); };
const over = (top, alpha, under) => top.map((v, i) => v * alpha + under[i] * (1 - alpha));

// what lies under the HUD: the oak table (dark and light grain), the turf, the soil, the board's parchment
const UNDER = { oakDark: rgb(70 / 255, 44 / 255, 24 / 255), oakLight: rgb(146 / 255, 102 / 255, 62 / 255), turf: rgb(84 / 255, 122 / 255, 52 / 255),
  turfDry: rgb(128 / 255, 130 / 255, 70 / 255), soil: rgb(104 / 255, 72 / 255, 46 / 255), board: hex(0xe9d9b4) };
const ALL_UNDER = Object.values(UNDER);

const cream = rgb(1, 0.95, 0.86), ink = rgb(0.16, 0.1, 0.07), plate = rgb(0.07, 0.05, 0.06);
// [what, text colour, backdrop colour, backdrop alpha (1 opaque), large text]
const PAIRS = [
  ['plate: names and numbers', cream, plate, 0.84, false],
  ['plate: points', rgb(1, 0.86, 0.5), plate, 0.84, true],
  ['top line: year and season', rgb(1, 0.9, 0.74), rgb(0.07, 0.05, 0.06), 0.75, false],
  ['prompt line', rgb(1, 0.96, 0.88), rgb(0.07, 0.05, 0.06), 0.8, false],
  ['field badge', cream, rgb(0.12, 0.08, 0.05), 0.78, false],
  ['structure cost chip', cream, rgb(0.12, 0.08, 0.05), 0.82, false],
  ['red grape badge', cream, rgb(0.35, 0.1, 0.25), 0.95, false],
  ['white grape badge', rgb(0.1, 0.1, 0.05), rgb(0.85, 0.88, 0.55), 0.95, false],
  ['red wine badge', cream, hex(0x7a1630), 1, false],
  ['white wine badge', rgb(0.12, 0.06, 0.05), hex(0xe8d98a), 1, false],
  ['blush wine badge', rgb(0.12, 0.06, 0.05), hex(0xe58a9a), 1, false],
  ['sparkling wine badge', rgb(0.12, 0.06, 0.05), hex(0xf3e6b0), 1, false],
  ['score popup', hex(0xffd27a), rgb(0.06, 0.05, 0.07), 0.8, true],
  ['coin popup (a loss)', hex(0xffa080), rgb(0.06, 0.05, 0.07), 0.8, true],
  ['pass sign word', cream, hex(0x6b4a2a), 1, false],
  ['how-to-play and results panel', ink, rgb(0.98, 0.94, 0.86), 0.97, false],
  ['results: soft column heads', rgb(0.42, 0.33, 0.25), rgb(0.98, 0.94, 0.86), 0.97, false],
  ['vine card number', ink, hex(0xf4ecd6), 1, true],
  ['order card numbers', ink, hex(0xfbf3e2), 1, true],
  ['order card points', hex(0xfff3d6), hex(0x3a1a22), 1, true],
  ['order card income', hex(0x8ad07a), hex(0x3a1a22), 1, true],
  ['summer visitor numbers', ink, hex(0xfbefd2), 1, true],
  ['winter visitor numbers', ink, hex(0xe6eef8), 1, true],
  ['option card words', ink, hex(0xfdf6e6), 1, false],
  ['recipe card number', ink, hex(0xf6efe0), 1, true],
  ['summer plaque names', ink, hex(0xfff6e0), 1, false],
  ['winter plaque names', ink, hex(0xf4f8fc), 1, false],
  ['board heading: Summer', hex(0x8a4a1a), hex(0xf6dfa6), 1, true],
  ['board heading: Winter', hex(0x2a4a7a), hex(0xd5e2ec), 1, true],
  ['dawn row numbers', hex(0x8a5a2a), hex(0xf5e4c2), 1, true],
];

let failed = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) failed++; };
const worst = (text, back, alpha) => Math.min(...(alpha >= 1 ? [back] : ALL_UNDER.map((u) => over(back, alpha, u))).map((b) => ratio(text, b)));
for (const [what, text, back, alpha, large] of PAIRS) {
  const r = worst(text, back, alpha), need = large ? 3 : 4.5;
  check(r >= need, `${what}: ${r.toFixed(2)}:1 (needs ${need}:1)`);
}
// Symbols: every glyph painted on a card, the board or the dawn strip has a dark rim (the halo in view.c, HALO_INK) around
// its whole silhouette; on the HUD the plates are dark and the glyphs light. A symbol reads when its outline stands off
// what it sits on: the rim against the face, or the glyph body against its rim, whichever is stronger, at 4.5:1. The
// glyph body is the colours that make its outer shape (not a stem or a label inside it). CONTROL that must fail: the
// same symbols with no rim and the colours before the rim (a white grape, a coin, the board's bonus star and the sun
// straight on their light faces).
const HALO = rgb(0.11, 0.07, 0.05);
const FACES = { vine: hex(0xf4ecd6), order: hex(0xfbf3e2), summerVisitor: hex(0xfbefd2), winterVisitor: hex(0xe6eef8),
  summerHead: hex(0xe8b04a), winterHead: hex(0x6a92c8), option: hex(0xfdf6e6), recipe: hex(0xf6efe0), dawnA: hex(0xf9eed6),
  dawnB: hex(0xf5e4c2), summerPlaque: hex(0xfff6e0), winterPlaque: hex(0xf4f8fc), summerColumn: hex(0xf6dfa6),
  winterColumn: hex(0xd5e2ec), ring: hex(0xcbb48a), board: hex(0xe9d9b4) };
const CARDS = [FACES.vine, FACES.order, FACES.summerVisitor, FACES.winterVisitor, FACES.option, FACES.recipe, FACES.dawnA, FACES.dawnB,
  FACES.summerPlaque, FACES.winterPlaque];
const red = hex(0x4a1838), white = hex(0xb9c95a);
const WINES = [hex(0x7a1630), hex(0xe8d98a), hex(0xe58a9a), hex(0xf3e6b0)];
// [what, glyph body colours, rim (null: none), what it sits on, body colours before the rim]
const SYMBOLS = [
  ['coin', [hex(0x8a5a12)], HALO, CARDS, [hex(0x9a6a1a)]],
  ['star', [hex(0xf0b030)], HALO, CARDS, [hex(0xd99a1a)]],
  ['red grapes', [red], HALO, [...CARDS, FACES.vine], [red]],
  ['white grapes', [white], HALO, [...CARDS, FACES.vine], [white]],
  ['wine bottles and glasses', WINES, HALO, CARDS, WINES],
  ['a worker', [hex(0x5a4a3a)], HALO, CARDS, [hex(0x5a4a3a)]],
  ['a structure (house)', [hex(0xd8b080), hex(0x8a3a2a)], HALO, CARDS, [hex(0xd8b080), hex(0x8a3a2a)]],
  ['planting (sprout)', [hex(0x6a4426), hex(0x6fc04a)], HALO, CARDS, [hex(0x6a4426), hex(0x6fc04a)]],
  ['harvest (basket)', [hex(0xa8783a), red, white], HALO, CARDS, [hex(0xa8783a), red, white]],
  ['tours (flag)', [hex(0xc0503a), hex(0x5a3a1a)], HALO, CARDS, [hex(0xc0503a), hex(0x5a3a1a)]],
  ['uproot (spade)', [hex(0x8a8f96), hex(0x7a5230)], HALO, CARDS, [hex(0x8a8f96), hex(0x7a5230)]],
  ['income arrow', [hex(0x3a8a3a)], HALO, CARDS, [hex(0x3a8a3a)]],
  ['water channel mark', [hex(0x2a6ab8)], HALO, [FACES.vine], [hex(0x3a7ac8)]],
  ['sun', [hex(0xf6c24a), hex(0xe89a2a)], HALO, [FACES.summerHead, FACES.summerColumn, FACES.dawnA, FACES.dawnB], [hex(0xf6c24a), hex(0xe89a2a)]],
  ['snowflake', [hex(0x4a7ab8)], HALO, [FACES.winterHead, FACES.winterColumn, FACES.dawnA, FACES.dawnB], [hex(0x4a7ab8)]],
  ['bonus star on a place', [hex(0xf0b030)], HALO, [FACES.ring, FACES.summerColumn, FACES.winterColumn, FACES.board], [hex(0xd99a1a)]],
  ['deck backs: grapes, glass, sun, snow', [hex(0xf3e2b8), hex(0xf6c24a)], HALO, [hex(0x4f7a32), hex(0x6a1a2a), hex(0xc8842a), hex(0x2f5a8a)], [hex(0xf3e2b8), hex(0xf6c24a)]],
  ['order card: star on its band', [hex(0xf6c040)], null, [hex(0x3a1a22)], [hex(0xf0b83a)]],
  ['order card: income on its band', [hex(0x9ae08a)], null, [hex(0x3a1a22)], [hex(0x8ad07a)]],
];
const HUD_SYMBOLS = [ // [what, body, backdrop, backdrop alpha]
  ['HUD plate: coin', rgb(0.85, 0.6, 0.2), plate, 0.84],
  ['HUD plate: points star', rgb(0.96, 0.74, 0.25), plate, 0.84],
  ['HUD plate: income arrow', rgb(0.55, 0.85, 0.45), plate, 0.84],
  ['HUD cost chip: coin', rgb(0.85, 0.6, 0.2), rgb(0.12, 0.08, 0.05), 0.82],
];
const symbolRatio = (body, halo, back) => Math.min(...back.map((b) => {
  const plain = Math.min(...body.map((c) => ratio(c, b)));
  return halo ? Math.max(ratio(halo, b), Math.min(...body.map((c) => ratio(c, halo))), plain) : plain;
}));
let controlCaught = 0;
for (const [what, body, halo, back, before] of SYMBOLS) {
  const r = symbolRatio(body, halo, back), was = symbolRatio(before, null, back);
  check(r >= 4.5, `symbol ${what}: ${r.toFixed(2)}:1 (was ${was.toFixed(2)}:1 with no rim; needs 4.5:1)`);
  if (was < 4.5) controlCaught++;
}
for (const [what, body, back, alpha] of HUD_SYMBOLS) {
  const r = worst(body, back, alpha);
  check(r >= 4.5, `${what}: ${r.toFixed(2)}:1 (needs 4.5:1)`);
}
const oldHudCoin = worst(hex(0x9a6a1a), plate, 0.84);
check(oldHudCoin < 4.5, `CONTROL: the HUD coin's old dark rim on its plate is ${oldHudCoin.toFixed(2)}:1, under 4.5: caught`);
check(controlCaught >= 4, `CONTROL: ${controlCaught} symbols under 4.5:1 with no rim and their old colours (the white grape among them): caught`);
check(symbolRatio([white], null, [FACES.vine]) < 4.5, `CONTROL: a white grape straight on the vine card is ${symbolRatio([white], null, [FACES.vine]).toFixed(2)}:1: caught`);
// CONTROL: a seat colour as text straight on the table fails
const blueOnOak = Math.min(ratio(hex(0x2b6fe8), UNDER.oakDark), ratio(hex(0x2b6fe8), UNDER.oakLight));
check(blueOnOak < 4.5, `CONTROL: a seat's blue as text on the oak table is ${blueOnOak.toFixed(2)}:1, under 4.5: caught`);
console.log(failed ? `${failed} failed` : 'vinewright contrast: all passed');
process.exit(failed ? 1 : 0);
