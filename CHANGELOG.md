# Changelog

## 0.13.0

- All 30 games now give visual feedback on a move or a gain. Watch for rubber tracks and embers in Cinder Run,
  glints on newly delivered stones in Facet, ripples at the docks in Lantern Harbor and sparks when a part
  snaps onto a Bolt Haulers freighter. Rules, controls and turn timing are unchanged.
- Cinder Run and Facet have new launcher screenshots. In Bottleworks and Kitamae, quick changes to the same
  player’s total now share one label so the numbers stay readable.
- Boardkit now supports short effects at a point on the table, along a flight or beside a rising score.
  The new romdev check compares seeded matches with the effects enabled and disabled.

## 0.12.0

- **Every game**: the tabletop components are lit and modelled. One material pass on GL and WebGPU, milled and turned
  pieces and textured surfaces; Lampline's city plates stay aligned to output pixels and Fever Line's cube faces read
  in shadow. The README links a gallery that compares each game on both backends.
- **Built with cartwheel-engine 0.129.3** (from 0.129.2), which lets a debug build of a game close without stopping
  over the models and materials the game still holds, and compiles text drawn with a style written in the call in a
  debug build. Release builds and carts draw and play as before.

## 0.11.0

- **Every game** has a Display resolution setting in the Graphics page: Auto (the size the player's host asks for, as
  before), 720p, 1080p, 1440p or 2160p. On play.wasmcart.org, which asks every game for 720p, a player can pick 1080p
  or 1440p in the game itself. The page asks before it keeps a larger size and goes back after ten seconds without an
  answer; menus, HUD and text keep their layout and get sharper, and the choice is saved with the other graphics
  settings.
- **Built with cartwheel-engine 0.129.2** (from 0.128.0), which also fixes a stop some frames after the picture was
  made larger on Low or Very Low in a scene with many lights.

## 0.10.0

- **Every game** says in its cart how many can play at once, each on a pad of their own (the manifest's `players`), so
  a launcher or play.wasmcart.org can offer it to several people: two for Mandible and Tramontane, four for the rest.
- **Built with cartwheel-engine 0.128.0** (from 0.93.1), which writes that count into the cart.

## 0.9.12

- **Screenshots** show the whole table again for the last nine games, so every game's README and launcher pictures
  are whole frames.

## 0.9.11

- **Screenshots** show the whole table again for 21 games, in the README and the launcher; the rest follow.

## 0.9.10

- **Larchmere and Tideholm:** tooltips keep off the other players' panels and Tideholm's island card; Larchmere,
  Sunpeak Trail and Tideholm screenshots retaken.

## 0.9.9

- **Fever Line:** the hand tags sit on whole pixels, so they draw the same on every host.
- **Bolt Haulers:** the nebulae in the starfield sit in the same place on every host.

## 0.9.8

- **Sunpeak Trail:** the camera no longer swings out to a computer's reach and back, so the bright terrain no longer
  flickers across the screen during their turns.
- **Screenshots:** every game's screenshots are cut close again, readable on a phone, with no panel cut at the edge.

## 0.9.7

- **Crokinole:** the small level word beside a player's name is large enough to read.
- **Tideholm:** the fading change badges keep their outline.
- **Screenshots:** no panel or text is cut at a screenshot's edge in any game.

## 0.9.6

- **Player names:** Mandible, Tramontane and the other games that still showed "CPU" or "Player 1" name their
  players instead, with the level as a small word.

## 0.9.5

- **Vinewright:** grapes are smooth round berries with a waxy skin; red grapes turn purple from summer on so the
  bunches stand out against the leaves, which are a little smaller; a new cover with a purple bunch up close.

## 0.9.4

- **Bottleworks:** the bottles are real glass bottles (a round body, shoulder, neck and crown cap, with a sheen and a
  label band), everywhere they appear; a new cover, icon and screenshots with the bottles up close.

## 0.9.3

- **New covers, icons and screenshots** for Fever Line and Cinder Run; Ashlar, Kilowatt Country, Lantern Harbor and
  Vinewright covers restaged; Mandible, Facet, Cupola, Sevenfold Vale and Wealdmark retaken under their new light.
- **Lantern Harbor:** the quay's lanterns are harbour lamps, an iron lamp box on a post with a warm glowing pane.
- **Vinewright:** grape bunches are made of many small berries.
- **Tideholm:** the players have names (Maren, Tavish, Nessa, Calder), and resource cards land beside the hand panels
  instead of covering them.
- **Cupola:** tooltips keep off the prompt line and the other player's panel; the setup card's prompt reads cleanly.
- **Checks** for smeared results lines, machine-sounding seat names and tooltips over panels.

## 0.9.2

- **Lampline and Ochre Row:** the players have names (Hedda, Lars, Signe, Anton in Lampline) instead of "CPU 1
  (Normal)" or "Player 1"; the level shows as a small word, and the results line is plain.

## 0.9.1

- **New covers, icons and screenshots** for Lampline, Sunpeak Trail, Vinewright and Kilowatt Country; Tramontane,
  Crokinole and Rose Window retaken under their new lighting.

## 0.9.0

Every game's table is now lit like a bright room: brighter, more colourful and with more contrast, each measured
before and after by a colour check that fails on the old lighting.

- **Brighter tables:** Fever Line, the last of the thirty.

## 0.8.32

- **More contrast:** Bottleworks is brighter and more colourful, and its pieces stand out from the factory floor.

## 0.8.31

- **Brighter tables:** Cinder Run is lit like a bright room, with stronger colours, more contrast and a lighter
  background. Lampline's table is brighter too (in 0.8.30).

## 0.8.30

- **New covers, icons and screenshots** for Ashlar, Lantern Harbor and Tideholm; Kitamae's icon is its red porter.

## 0.8.29

- **More contrast:** Tramontane and Crokinole are brighter and more colourful, and their pieces stand out more from
  the table.

## 0.8.28

- **Brighter tables:** Sunpeak Trail and Vinewright are lit like a bright room, with stronger colours, more contrast
  and a lighter background; Lampline gets stronger colours and more contrast.

## 0.8.27

- **New covers, icons and screenshots** for Bottleworks, Kitamae, Atlas March, Kilowatt Country and Hoardwake (a 3D
  dragon icon); Worsted's, First Hearth's and Wealdmark's covers and icons touched up.

## 0.8.26

- **More contrast:** Mandible, Facet, Sevenfold Vale, Wealdmark and Cupola get a stronger key light against less fill
  and darker table edges, so pieces stand out from the table as well as being brighter and more colourful.

## 0.8.25

- **Vinewright:** the results card's play again / title line is plain words with the pad's buttons, no dark smear.
- **Hoardwake:** tooltips keep off the prompt bar, the dragon's panel, the pools and the other players' panels.

## 0.8.24

- **Rose Window:** the dice are clearly see-through again under the brighter light.

## 0.8.23

- **Brighter tables:** Ashlar, Lantern Harbor and Tideholm are lit like a bright room, with stronger colours, more
  contrast and a lighter background.
- **New covers, icons and screenshots** for First Hearth and Tramontane (redone), Bolt Haulers, Wealdmark, Saltmark
  and Worsted (in 0.8.22).

## 0.8.22

- **Brighter tables:** Atlas March is lit like a bright room, with stronger colours, more contrast and a lighter
  background.

## 0.8.21

- **Brighter tables:** Kilowatt Country is lit like a bright room, with stronger colours, more contrast and a lighter
  background.

## 0.8.20

- **Brighter tables:** Hoardwake is lit like a bright room, with stronger colours and a lighter background.

## 0.8.19

- **Brighter tables:** Kitamae is lit like a bright room, with stronger colours and a lighter background.

## 0.8.18

- **Brighter tables:** Bottleworks is lit like a bright room, with stronger colours and a lighter background.

## 0.8.17

- **New covers, icons and screenshots** for Mandible, Tramontane, Larchmere, Rose Window, First Hearth, Facet,
  Smokestack, Crokinole, Sevenfold Vale and Northlight Fair: close, staged scenes of each game's own pieces, and
  screenshots close enough to read on a phone.

## 0.8.16

- **Brighter tables:** Worsted is lit like a bright room, with stronger colours and a lighter background.

## 0.8.15

- **Northlight Fair:** the results card's play again / title line is plain words with the pad's buttons, no dark smear.

## 0.8.14

- **Larchmere:** the results card's play again / title line is plain words with the pad's buttons, no dark smear.

## 0.8.13

- **Brighter tables:** Saltmark is lit like a bright room, with stronger colours and a lighter background.

## 0.8.12

- **Rose Window:** the results card's play again / title line is plain words with the pad's buttons, no dark smear.

## 0.8.11

- **Brighter tables:** Wealdmark is lit like a bright room, with stronger colours and a lighter background.

## 0.8.10

- **Wealdmark:** the results card's play again / title line is plain words with the pad's buttons, no dark smear.

## 0.8.9

- **Brighter tables:** Bolt Haulers is lit like a bright room, with stronger colours and a lighter background.
- **Smalti:** the results card's play again / title line is plain words with the pad's buttons, no dark smear.

## 0.8.8

- **New covers, icons and screenshots** for Ochre Row, Smalti and Cupola: covers are close, staged scenes of each
  game's own pieces, and screenshots come in close enough to read on a phone.

## 0.8.7

- **Ashlar and Atlas March:** tooltips keep off the other players' panels.
- **Atlas March:** the dice words show only during an attack, with no leftover "-0".

## 0.8.6

- **Brighter tables:** Sevenfold Vale is lit like a bright room, with stronger colours and a lighter background.

## 0.8.5

- **Brighter tables:** Northlight Fair is lit like a bright room, with stronger colours and a lighter background.

## 0.8.4

- **Brighter tables:** Larchmere is lit like a bright room, with stronger colours and a lighter background.

## 0.8.3

- **Brighter tables:** Rose Window and Tramontane are lit like a bright room, with stronger colours and a lighter
  background.

## 0.8.2

- **Brighter tables:** Mandible, First Hearth, Facet, Smokestack and Crokinole are lit like a bright room, with
  stronger colours and a lighter background.

## 0.8.1

- **Facet:** the guilds have real names, the results line is clean, and the move line keeps off Guild 2's name bar.
- **Lantern Harbor:** the coin change badges sit clear of the boards and read cleanly; a clean results line.
- **Tooltips** keep clear of the player panels, and lines with button glyphs draw plain, without a dark smear.

## 0.8.0

- **Brighter tables:** Ochre Row, Smalti and Cupola are lit like a bright room, with stronger colours and a lighter
  background; the rest of the games follow.
- **Player colours** are full-strength red, blue, green and yellow in every game.

## 0.7.2

- **Tideholm:** computer players now sail out and settle the outer isles on the Outer Isles and Saltwaste maps.

## 0.7.1

The keyboard plays every game as the first pad: every wasmcart host maps the keyboard to pad 0 with one common keymap,
so the games read the controller only and name no keys.

- **Every game:** no game binds a key any more (the binding tables in each game, Crokinole's project input map, the
  kit's look action, Ochre Row's hands); every action keeps its pad, mouse and touch bindings, and none was key-only.
- **Every game:** a player on the keyboard (or the mouse) is shown the pad's buttons in every prompt, tip line, help
  and rules screen, where keycaps such as Space, A / D and V showed before (the kit's `bk_prompt_pad`, once a frame).
- **Tooltips:** the look closer line shows the pad's look button for a keyboard player, and for the mouse when the game
  has the right button for its own back.
- **Checks:** `tests/no-game-keys.mjs` (in CI) fails on a key binding, a raw keyboard read or a key named in player
  text, with a control fixture that must be reported exactly; the kit's tooltip test covers the keyboard, mouse and a
  forced touch seat, with a keyboard seat drawing nothing for the look action as its control.

## 0.7.0

A polish release on engine v0.93.1.

- **Ashlar:** bigger icons on the city cards, and the hand lifted for a pick finds a spot that covers no built card.
- **Bottleworks:** the market belt folds away while the market is empty, and a calmer cover.
- **Facet:** the first guild's stones sit clear of its name bar.
- **Northlight Fair:** bid stones pass behind the name plates, and the how-to card's control line reads as plain ink.
- **Mandible:** computer players no longer shuffle into a repetition draw a few moves in; the levels play as before.
- **Rose Window:** the near table under the windows is clean, sharp oak in play; the coloured light no longer smears
  across it.

## 0.6.0

Three new games, so the collection holds thirty, and a polish pass over every game, on engine v0.93.1.

- **Atlas March**, a new game for two to four: raise troops from the regions and continents you hold, trade sets of
  cards for more, and attack your neighbours with the dice across 42 regions of real geography. Every hand lies face
  up. Conquer everyone, or play capitals, the shorter game. Computer opponents at Easy, Normal and Hard.
- **Vinewright**, a new game for two to four: grow a hillside vineyard through the seasons. Pick a row of the dawn
  track each spring, send workers to the summer and winter actions to plant, build, harvest, make wine and fill wine
  orders, with visitors to help. Every hand lies face up. Computer opponents at Easy, Normal and Hard.
- **Tideholm**, a new game for three or four: settle a new island each game, on the Classic hexagon or a Wild coast.
  Roll for timber, clay, kelp, salt and basalt, build paths, hamlets and towns, trade with the bank and each other,
  and keep the corsair off your lands. Four sea maps (Outer Isles, Crosswater, Saltwaste, Scattered Sea) add ships,
  sailing, the pirate and a bonus for each new island. Every hand lies face up. Computer opponents at Easy, Normal and
  Hard.
- **Look closer, every game:** pointing at or selecting a card, tile, piece or panel shows what it is and does in
  words, and the look button opens a close-up. Cards and tiles with their own rules say those rules in full. The box
  keeps clear of the neighbouring cards and of your own panel.
- **Bigger tableaus at fewer seats:** the room left by an empty seat goes to the seats that play, so two or three
  players each get a larger, easier to read area.
- **Contrast, every game:** every text stands at least 4.5:1 against what is behind it, and each scene is bright
  enough with clear standouts; a check measures it on both renderers.
- **Sharper icons and boards:** Worsted, Ashlar and Vinewright draw their cards and tiles with bigger, outlined
  symbols that stay sharp at the table camera; Kitamae, Saltmark and Atlas March icons stand out more from what is
  behind them; maps and boards seen at a slant are filtered sharper in eight games; Bolt Haulers' and Worsted's tiles
  no longer break up into steps. Worsted's final count shows market bonuses and debt as their own columns.
- **Models:** new and more detailed pieces in Cinder Run, Smokestack, Cupola, Sevenfold Vale, Sunpeak Trail, Wealdmark,
  Ashlar, Hoardwake and Lantern Harbor (boat-shaped boats); Rose Window's dice are translucent with white pips;
  Tramontane's lead boat stands apart and its board is larger.
- **Maps and boards:** livelier Saltmark and Worsted maps; Fever Line's cubes have outlines and counts; Kilowatt
  Country burns wood (brown) and oil (black), with clean energy on light green cards.
- **Fixes:** Vinewright's board face lines up with its worker spots; Hoardwake's news banners stay up long enough to
  read; overlaps fixed in Bottleworks, Lampline, Worsted, Facet, Northlight Fair and Fever Line; Vinewright's flat
  cards and boards no longer shade themselves in diagonal stripes; Fever Line's prompt sits clear of the agents'
  panels; Lantern Harbor's cursor frame goes round the whole lifted job card; Worsted's how-to-play card explains debt;
  Wealdmark no longer freezes when a fading tooltip outlives the turn; Fever Line's city names no longer overlap;
  Smokestack's job cards and Tideholm's dock plaques are no longer cut off at the board's edge.
- **New launcher art and screenshots** for every game, from the current tables.
- **Rules cards grow from their hint:** the how-to-play card opens out of the button hint that shows it, and closes back
  into it; a card opened from the pause menu or as a match begins grows from the middle or the foot of the screen.
- **Lampline: The Southwest**, a seventh map of 38 towns from the Pacific coast to the Rockies, with Cajon Pass, Raton
  Pass and the Sunset Route among its 81 routes. The ticket cards on offer no longer blink while the computer chooses.

## 0.5.0

- **Bottleworks**, a new game for two to four: run a soda bottling works over five rounds. Bid for turn order with
  your crew, pick machines off the market belt into your works, choose which machines run each shift, and pay for the
  power at a price that keeps rising; the most cash after the fifth (double) payday wins. Every seat's cash, crew, kept
  tiles and the pay it would get right now are shown at all times. Computer opponents at Easy, Normal and Hard.
- **Ashlar**, a new game for three or four (computer players fill empty seats): raise a city-state and its three-stage
  wonder over three ages of card drafting. Pick a card from the hand in front of you and build it, set it under your
  wonder or sell it, buy goods you lack from your neighbours, then pass the hand on. Every hand lies face up and seats
  pick one at a time, the first picker moving on each round. Battles with your neighbours after each age, and points
  for wonders, civic works, trade, societies and learning. Computer opponents at Easy, Normal and Hard.
- **Ochre Row**, a new game for two to four: pigment traders on a street of colourmen. Gather ochre, refine it up
  through cinnabar and malachite to lapis, swap pigments by your trade cards, take new cards from the open row and rest
  to get your played cards back; pay pigments to claim commissions, the first ones with gold and silver coins. Every
  hand lies face up, and holding the hands button shows them all at reading size. Computer opponents at Easy, Normal
  and Hard.
- **Worsted**, a new game for two to four: build mills, works, potteries, collieries, ironworks and breweries across
  the West Riding wool towns, from Skipton to Sheffield, joined by canals and then railways. Two eras, two actions a
  turn, each paid with a card; coal, iron and beer move along your lines, goods sell to the outside markets, and links
  and flipped tiles score at each era's end. Every hand lies face up. Computer opponents at Easy, Normal and Hard that
  plan across the era.
- **Lampline**, a new game for two to four: lay rail between real cities on six maps (Europe, North America, The Alps,
  The Danube, Anatolia, The Ganges Plain). Draw coloured cards, claim routes with them (tunnels, ferries and doubles
  included), keep tickets and join their cities, and build stations that borrow a rival's route at a city. Every hand
  and ticket is shown face up, and ticket picks are made one player at a time. Computer opponents at Easy, Normal and
  Hard.
- **Kitamae**, a new game for two to four: trading houses on an Edo-period map of Japan, 29 real towns joined by roads
  and sea lanes. Play a card from your hand each turn to move porters and boats and build houses, make goods in a
  province, trade at the market, copy a rival's last card, buy new cards or take your played cards back. Each card
  you own scores for its patron at the end. Every hand lies face up. Computer opponents at Easy, Normal and Hard.
- **Hoardwake**, a new game for two to four: a deck-building burglary in a sleeping dragon's warren. Your cards give
  skill to recruit heroes and items, swords to beat monsters and cross guarded tunnels, and boots to move; grab a
  treasure from the depths and get out before the dragon's draws knock you out. Every noise you make goes into its
  bag. Each burglar's next five cards lie face up. Computer opponents at Easy, Normal and Hard.

## 0.4.3

Every game on engine v0.93.0 (from v0.92.0).

- **Cupola and Lantern Harbor:** the sea behind the title menu drew black; it now shows the water, as in play. Their
  program tables are regenerated for the engine's steadier water reflection, and each game has a new check that its
  sea stays within the photosensitive flash limits in play and is drawn behind the title, on GL and WebGPU.
- The engine's GL fix for textures marked as colour after loading changes no game here: every game marks its colour
  textures before loading them, and its GL and WebGPU pictures match, as before.

## 0.4.2

- **Sound for eight games that were silent:** Bolt Haulers, Cupola, Facet, Mandible, Saltmark, Sevenfold Vale,
  Smokestack and Tramontane now have soft sounds made in code for picks, pieces landing, confirms, the turn, scoring
  and the end of the game. Each has a check that every sound plays and stays gentle, with a muted control.
- **Saltmark:** the event, turn and choice lines in the bottom band no longer overlap, however long they get.
- **Mandible:** the end banner waits until the last piece is at rest and sits at the top, so the surrounded piece stays
  in view.
- Tutorial scripts and tools for ten games (tools/tutorial, games/<name>/tutorial).

## 0.4.1

Every game on engine v0.92.0 (from v0.84.0).

- **Lantern Harbor and Cupola:** the engine's newer water. Where a hull or the island's shore meets the surface the
  line is the water's own: what is under the surface shows through it and fades with depth instead of being cut off,
  the reflection meets a boat riding a swell, and at the High preset the outline under the surface stays sharp.
- **Cinder Run:** on GL the explosions' particles simulate in a fragment pass instead of transform feedback, with the
  same look; some drivers no longer stall on it.
- Every cart's program table surveyed again on GL and WebGPU: no game draws a state its table lacks.

## 0.4.0

Ten new games, so the collection now holds twenty. Each plays one to four seats on one shared screen, with computer
players at Easy, Normal and Hard, every move on the pad and the pointer, a how-to card, and highlighted legal moves.

- **Tramontane:** two fleets on a 5x5 sea chart, moved by sixteen wind cards that pass between the players; sink the
  other flagship or sail yours into their harbour.
- **Cupola:** step a builder, then build beside it on an island terrace; stepping up onto the third level wins. Two
  players, three, or four in teams, with ten optional gifts that bend the rules.
- **Larchmere:** roll two dice each turn and spend them to take, build and sell across a lakeside estate of hex
  tiles over five seasons; fill regions early for the bigger bonus.
- **Northlight Fair:** draw goods onto a row of stalls or ring the bell to auction the row with numbered seal stones,
  over three seasons of a winter fair; every bid is in the open.
- **Sevenfold Vale:** seven folks reshape a valley of seven kinds of land toward their home, build up from cottages,
  move power between three bowls and send sages up four paths over six rounds.
- **Sunpeak Trail:** a deck-building race across hex map pieces to a sun terrace, on four routes; every hand is shown.
- **Bolt Haulers:** take turns bolting freighters together from an open yard of scrap modules, then fly a route of
  rock showers, raiders and moons while pieces get knocked off; three rounds.
- **Wealdmark:** lay land tiles edge to edge and stand wardens on lanes, towns, chapels and meadows; seventy-two tiles.
- **Saltmark:** place and push traders on the routes between twenty-six real North Sea and Baltic towns, open
  offices and raise five abilities.
- **Cinder Run:** three-car crews race down a desert road whose rear falls away each round; ram, shove and shoot, and a
  knocked-out crew rolls boulders from the ridge.
- **Smokestack:** a crash when a new match started after the last one ended is fixed, with a test that restarts a match
  under a memory checker.

## 0.3.1

- **Kilowatt Country:** every city name now stands nearest its own city's dot, or has a leader line to it, so the
  names tell the real geography on all seven maps (a name drawn beside a neighbouring city read as that city).
  Leaders keep clear of other cities and their houses. On France, Berck-Plage on the north coast takes the place of
  Auxerre, crowded in beside Paris; on Central Europe, Halle takes Magdeburg's place; so every name finds a clear
  spot. The play test checks this on every map and every set of regions, with a control that must fail.

## 0.3.0

Every game on engine v0.84.0, with How to play and Credits on the title and each move type checked on the pad and
the pointer.

- **Facet:** take two stones of one kind from the pad or the pointer; a warm glow under the cards you can pay for on
  your turn; back steps out of a pick, and a click or tap puts a picked stone back; the cursor stays on the pile you
  took from; the player mats read stones, cards, buys. How to play and Credits on the title.
- **Rose Window:** the favour count is labelled; a used tool can be taken back with the pointer as well as the pad;
  player plates sized to their text at four seats; a stronger Hard that looks ahead by tree search and plays for the
  winning margin. How to play and Credits on the title.
- **Lantern Harbor:** each building's lantern value on a lantern, apart from its coin cost; goods as barrels with
  counts; score popups rise clear of the player names; computer players tuned for the winning margin. How to play
  and Credits on the title.
- **Kilowatt Country:** seven maps of real places in place of the made-up country: United States, Eastern States,
  Great Lakes, France, Iberia, The Balkans and Central Europe, each with thirty real cities at their real spots on a
  night map with real coasts, borders, lakes and rivers (GeoNames and Natural Earth data), links priced by the real
  distance between cities, five regions per map. People choose the map on a setup card before the first round, with
  the pad or the pointer. Smaller city plinths, and a thin leader line from a name that has to stand off from its
  city; no name hides another city on any map. Also: city names placed clear of each other on dark pills, the
  set-aside plants large and face up, larger fuel icons on the plant cards, money changes on the player panels, a
  weaker Easy so the levels stay apart.
- **Smalti:** colour pictures loaded as colour, clicks and taps in the recorded input.
- **Mandible:** a larger, clearer last-move line in words, clicks and taps in the recorded input.

## 0.2.0

Four new games and a readability pass over every game, on engine v0.84.0.

- **Rose Window (new):** draft dice and set coloured glass into a cathedral window, 1 to 4 players.
- **Lantern Harbor (new):** take roles, build up a harbour town and ship goods for lanterns, 2 to 4 players.
- **Fever Line (new):** a cooperative race to cure four fevers on nine maps of real cities, 1 to 4 players.
- **Kilowatt Country (new):** bid on power plants, buy fuel and light a night map, 2 to 4 players.
- **Every game:** How to play and Credits on the title screen, cards and counts readable at the table camera, launcher
  art and a README screenshot.
- **Crokinole:** region scores lettered on the board, a larger score panel, mouse and touch shots in the recorded
  input.
- **First Hearth:** each good shown with its own icon, count and name; cards show what they give as big icons and
  numbers.
- **Smalti:** glassier tiles, breakage penalties written as numbers, a stronger Hard at three and four seats.
- **Facet:** calmer commission cards, larger patron cards.
- **Smokestack:** larger job cards, score changes shown one at a time, a livelier economy.
- **Mandible:** threefold repetition draws, a stronger Hard, a walnut table with a felt mat.
- **Computer players:** the tree-search levels play for the winning margin, with Easy, Normal and Hard measured again.

## 0.1.0

The first release: six board games for one shared screen, each with computer opponents at Easy, Normal and Hard,
played with a gamepad, touch or a mouse.

- **Crokinole:** flick wooden discs toward the centre of a round board, 2 to 4 players (4 as two teams). Inspired by
  the traditional game.
- **First Hearth:** send your clan out to gather, build and grow a stone-age village, 2 to 4 players. Inspired by
  Stone Age.
- **Smalti:** draft coloured glass and set it into a Venetian mosaic, 2 to 4 players. Inspired by Azul.
- **Facet:** collect gems, buy cuts that make the next ones cheaper, and win patrons, 2 to 4 players. Inspired by
  Splendor.
- **Smokestack:** lay track across a hex valley and run goods between cities, 2 to 4 players. Inspired by Steam.
- **Mandible:** surround the rival Empress with carved insect pieces, 2 players or 1 against the computer. Inspired
  by Hive.
- The board-game kit (`games/common/boardkit`): turns with undo, computer players through the engine's game-tree
  search, decks, bags, dice, cards, cursors, the lobby and credits.
