# cartwheel-boardgames

[![CI](https://github.com/monteslu/cartwheel-boardgames/actions/workflows/ci.yml/badge.svg)](https://github.com/monteslu/cartwheel-boardgames/actions/workflows/ci.yml)

Thirty tabletop games for one shared screen, built with
[cartwheel-engine](https://github.com/monteslu/cartwheel-engine). Every game:

- plays on one screen with up to four people, even when they share a single gamepad;
- plays with a gamepad alone, and with touch or a mouse;
- has computer opponents at Easy, Normal and Hard, so you can always play solo;
- keeps nothing hidden that a shared screen would give away.

Each game is a [wasmcart](https://github.com/wasmcart/wasmcart) cart (`.wasc`): one file that runs in a browser,
in Node, in a native player and in RetroArch, on GL or WebGPU.

## Play

Download the `.wasc` files from the [latest release](https://github.com/monteslu/cartwheel-boardgames/releases/latest)
and open one in any wasmcart player.

## The games

| Game | Players | In one line | Status |
|---|---|---|---|
| [Crokinole](#crokinole) | 1-4 | flick wooden discs toward the centre of a round board | playable |
| [First Hearth](#first-hearth) | 1-4 | send your clan out to gather, build and grow a stone-age village | playable |
| [Smalti](#smalti) | 1-4 | draft coloured glass and set it into a Venetian mosaic | playable |
| [Facet](#facet) | 1-4 | collect gems, buy cards that make the next ones cheaper, win patrons | playable |
| [Smokestack](#smokestack) | 1-4 | lay track across a hex valley and haul goods to the cities that want them | playable |
| [Lantern Harbor](#lantern-harbor) | 1-4 | take a job each round and grow a lantern-lit harbour town | playable |
| [Rose Window](#rose-window) | 1-4 | draft glass dice into your own stained-glass window | playable |
| [Kilowatt Country](#kilowatt-country) | 1-4 | bid on power plants, buy fuel and light up real cities on seven maps | playable |
| [Mandible](#mandible) | 1-2 | surround the rival Empress with carved insect pieces | playable |
| [Fever Line](#fever-line) | 1-4 | work together to cure four fevers spreading across a map | playable |
| [Tramontane](#tramontane) | 1-2 | sail ships by the wind cards you hold, then pass each wind on | playable |
| [Cupola](#cupola) | 1-4 | build white towers on an island terrace and be first to step onto the third level | playable |
| [Larchmere](#larchmere) | 1-4 | roll two dice, take hex tiles and build a lakeside estate | playable |
| [Northlight Fair](#northlight-fair) | 1-4 | draw goods onto a row and win it in open bids with numbered seal stones | playable |
| [Sevenfold Vale](#sevenfold-vale) | 1-4 | reshape a valley of seven lands into your folk's home and build on it | playable |
| [Sunpeak Trail](#sunpeak-trail) | 1-4 | race through jungle, rivers and villages, building a deck as you go | playable |
| [Bolt Haulers](#bolt-haulers) | 1-4 | bolt a freighter together from scrap tiles, then fly it through rocks and raiders | playable |
| [Wealdmark](#wealdmark) | 1-4 | lay land tiles into one countryside and stand wardens on its lanes, towns and meadows | playable |
| [Saltmark](#saltmark) | 1-4 | trade along the routes of the North Sea and the Baltic and open offices in real towns | playable |
| [Cinder Run](#cinder-run) | 1-4 | race three cars down a road through the ash that falls away behind you | playable |
| [Bottleworks](#bottleworks) | 1-4 | run a soda bottling works for five rounds while the power price climbs | playable |
| [Ashlar](#ashlar) | 1-4 | draft cards from open hands over three ages, build a city-state and raise its wonder (two players share a neutral city) | playable |
| [Ochre Row](#ochre-row) | 1-4 | refine and swap pigments with your trade cards and paint commissions for points | playable |
| [Worsted](#worsted) | 1-4 | build mills, works and pits across the West Riding, join them by canal then railway, and sell to the markets | playable |
| [Lampline](#lampline) | 1-4 | lay rail between real cities on seven maps, every hand and ticket face up | playable |
| [Kitamae](#kitamae) | 1-4 | play cards to send porters and boats across Edo-period Japan and build in real towns | playable |
| [Hoardwake](#hoardwake) | 1-4 | sneak into a dragon's warren, build a deck of thieves, grab a treasure and get out | playable |
| [Atlas March](#atlas-march) | 1-4 | raise armies, roll the dice and take the world region by region | playable |
| [Vinewright](#vinewright) | 2-4 | grow a hillside vineyard through the seasons, make wine and fill orders, every hand face up | playable |
| [Tideholm](#tideholm) | 1-4 | settle a new island each game, build and trade with every hand face up | playable |

<!-- One section per game, in the table's order. Template:
### <Title>
![<what the screenshot shows>](docs/screenshots/<folder>.jpg)
<2-4 sentences: what you do and how you win, in plain words.>
- **Players:** ... (computer at Easy, Normal or Hard for any empty seat)
- **Folder:** `games/<folder>`
- **Credits:** inspired by <game> (or: a traditional game)
-->

### Crokinole

![Four players in two teams mid-round: maple and ebony discs spread across the rings of a round maple board, a CPU lining up a shot at an ebony disc by the pegs](docs/screenshots/crokinole.jpg)
Flick your discs from the edge of your quarter of the board toward the hole in the middle. If the other side has a
disc on the board you must hit one, or yours comes off. A disc in the hole scores 20 at once; when all discs are
played, discs score 15, 10 or 5 by ring and the higher side scores the difference, to 100.

- **Players:** 2-4 (four as two teams), any mix of people and computer opponents; one person plays a Normal computer opponent
- **Folder:** `games/crokinole`
- **Credits:** a traditional game

### First Hearth

![Four villages mid season: a roll at the hunting grounds worked out in the banner, huts on the building yards, and each village's goods on its hide mat with its cards in front](docs/screenshots/firsthearth.jpg)
Each round, take turns sending your kin to hunt, to gather wood, clay, stone or gold, to grow the village, to make
tools, or to claim a lore card or a building. Every kin at a gathering place rolls a die and the pips decide the
haul; then every kin must eat. When the cards run out or a building pile is empty, the most points wins.

- **Players:** 2-4, any mix of people and computer opponents; one person plays a Normal computer opponent
- **Folder:** `games/firsthearth`
- **Credits:** inspired by Stone Age

### Smalti

![Smalti, round five: four players' boards with coloured glass on their staging rows and mosaics, around the round trays on a teal runner](docs/screenshots/smalti.jpg)
Take every tile of one colour from a tray and stage it on your rows. At the end of a round each full row sets one
tile into your 5x5 mosaic, scoring for the run it joins across and down. Tiles that don't fit break and cost
points. The game ends after the round in which someone completes a mosaic row.

- **Players:** 2-4, any mix of people and computer opponents; one person plays a Normal computer opponent
- **Folder:** `games/smalti`
- **Credits:** inspired by Azul

### Facet

![Three computer guilds mid-game: the tray of cut stones with a count beside each stack, the market of commission cards beside their decks, the patrons along the far edge and each guild's mat](docs/screenshots/facet.jpg)

Take three stones of different colours from the tray, or two of one colour from a stack of four or more, and
spend them on commission cards; every card you own is a bonus stone that pays part of each later one. Set a card
aside to buy later and take a wild topaz, and win a patron when your bonuses meet theirs. The first guild to 15
points ends the round, and the most points wins. On your turn the cards you can pay for now glow from beneath,
and back steps out of a pick one stone at a time.

- **Players:** 1-4, any mix of people and computer guilds at Easy, Normal or Hard; one person plays a Normal guild
- **Folder:** `games/facet`
- **Credits:** inspired by Splendor

### Smokestack

![Smokestack, round four with four players: coloured track between towns and cities on the large valley, a train hauling a good to its city, the job cards beside the board](docs/screenshots/smokestack.jpg)
Bid for first place, take a job card, then lay track tiles to link towns and cities across hills, forests and a
river. Haul goods over finished links to the city of their colour: every link a good uses pays its owner a point,
and your own links pay you as points or as income. After the last round each finished link adds two points, every $4
left adds one and each share you issued takes one away; the most points wins.

- **Players:** 2-4, any mix of people and computer opponents; one person plays a Normal computer opponent
- **Folder:** `games/smokestack`
- **Credits:** inspired by Steam

### Lantern Harbor

![Lantern Harbor, mid-game in the evening light: four players' pale boards of plots and workshops with their townsfolk, the row of jobs and the building market in the middle, three painted cargo ships and the ferry moored in the harbour below the quay's lanterns with their open holds](docs/screenshots/lanternharbor.jpg)
Each round everyone takes one job from an open row, and then every player carries it out: claim plots, staff them
with townsfolk off the ferry, raise workshops and guild houses, make goods, sell them at the stall or load them onto
the boats for lanterns. Goods that cannot be stored spoil after the boats sail. The game ends after the round in
which the lanterns or the townsfolk run out or a town fills; lanterns, building values and staffed grand buildings
score.

- **Players:** 2-4, any mix of people and computer opponents; one person plays a Normal computer opponent
- **Folder:** `games/lanternharbor`
- **Credits:** inspired by Puerto Rico

### Rose Window

![Rose Window, round nine: four stained-glass windows on oak frames nearly full of glass dice, the round track holding the dice left over from each round above the goal and tool cards, and a player plate under each window with its colour and favour](docs/screenshots/rosewindow.jpg)
Each round coloured glass dice are rolled into a pool and everyone takes two, setting them into their own window
of twenty panes: colours and numbers marked on a pane must match, and dice side by side never share a colour or a
number. Tools paid with favour bend the rules. After ten rounds the shared goal cards, your own colour and your
leftover favour score, and every empty pane costs a point; alone, you try to beat the dice left on the round track.

- **Players:** 1-4, any mix of people and computer opponents; one person alone plays against the round track
- **Folder:** `games/rosewindow`
- **Credits:** inspired by Sagrada

### Kilowatt Country

![Kilowatt Country, round 6 on the Central Europe map: a night map with Amsterdam, Berlin, Prague, Vienna, Warsaw and Budapest among thirty named real cities, houses in four company colours glowing from the Low Countries to Dresden, plants for sale on the left, the fuel market on the right, and each company's plant cards along the near edge](docs/screenshots/kilowattcountry.jpg)
Bid for power plants at auction, buy wood, oil, garbage or uranium as prices climb, and wire houses into real cities
across a night map, paying for every link from your network by its real distance. Each round your plants burn their
fuel to light your cities and pay you for each one lit. When a company reaches the city goal, the most cities lit that
round wins. Plant cards are coloured by fuel: brown wood, black oil, ochre garbage, red uranium, brown and black for a
plant that burns either, and pale green for wind and sun, which need no fuel.

- **Players:** 2-4, any mix of people and computer opponents (Easy, Normal or Hard); one person plays a Normal
  computer opponent; 2 players get three of a map's five regions, 3 get four, 4 get all five
- **Maps:** United States, Eastern States, Great Lakes, France, Iberia, The Balkans, Central Europe: thirty cities
  each (city data from GeoNames, CC BY 4.0; land, borders, lakes and rivers from Natural Earth)
- **Folder:** `games/kilowattcountry`
- **Credits:** inspired by Power Grid

### Mandible

![Mandible: a large interlocked group of ivory and walnut carved insect pieces, gold rings marking where the chosen piece can go](docs/screenshots/mandible.jpg)
No board: carved hexagonal pieces are placed and moved on an open table, always touching as one group. Surround
the other side's Empress on all six sides to win. Each insect moves its own way: the Empress one step, the Ram
one step and over the top of others, the Locust in a straight jump, the Weaver exactly three steps, the Runner as
far around the group as it likes.

- **Players:** 2, or 1 against the computer
- **Folder:** `games/mandible`
- **Credits:** inspired by Hive

### Fever Line

![Fever Line on the World map at night: glowing fever cubes on real cities across four continents, three fevers cured on the top bar, danger rings around cities at three cubes, and four agents with open hands along the bottom](docs/screenshots/feverline.jpg)
Four fevers spread across a night map of real cities, and your team of agents races to cure them all. Each turn an
agent takes four actions (travel, treat a city, build a clinic, share a card, cure a fever at a clinic), draws two
cards, and then the fever spreads; a city that gets a fourth cube breaks out into its neighbours. Cure all four to
win together; eight outbreaks, an empty cube supply or an empty deck lose it.

- **Players:** 1-4 working together, every card face up; one person can play two to four agents, and the computer
  plays any agent at Easy, Normal or Hard; Intro, Normal or Heroic setup
- **Maps:** World, North America, Europe, Nordic, British Isles, India, Africa, East Asia, Japan (city data from
  GeoNames, CC BY 4.0; coasts from Natural Earth)
- **Folder:** `games/feverline`
- **Credits:** inspired by Pandemic

### Tramontane

![Tramontane mid-game: Crimson and Cobalt ships on a teal five by five chart, two wind cards beside each fleet and a waiting wind further out, a see-through ghost showing where the chosen ship will sail](docs/screenshots/tramontane.jpg)
Two fleets face each other across a five by five chart, with five wind cards between them. On your turn you pick one
of your two winds and sail a ship along one of its arrows, onto open water or onto an enemy ship to sink it; the wind
you used then goes to the other fleet. Sink the other lead boat (the tall three-master with the gold flag), or sail your own lead boat into the other fleet's
harbour, to win.

- **Players:** 2, or 1 against the computer
- **Folder:** `games/tramontane`
- **Credits:** inspired by Onitama

### Cupola

![Four builders in two teams on a sandstone terrace high on a sunny island: white towers of one, two and three levels, a blue cupola capping one, a gold arrow over the space a builder is choosing](docs/screenshots/cupola.jpg)
Each turn, step one of your builders to a space next to it, up one level at most, then build a level next to it.
Step up onto a third level and you win at once, so cap the towers your rivals could climb with a cupola. A side
that cannot step and build is out. Optional gifts give each seat one rule to bend.

- **Players:** 2-4 (four as two teams), any mix of people and computer opponents; one person plays a Normal computer opponent
- **Folder:** `games/cupola`
- **Credits:** inspired by Santorini

### Larchmere

![Larchmere in its fourth season: four lakeside estates of hex tiles (red keeps, ochre workshops, blue barges, green flocks, grey quarries, violet scrolls) around the six numbered stalls, the season track with its shrinking bonuses and the market](docs/screenshots/larchmere.jpg)
Each turn you roll two dice and use each one: take a hex tile from the stall with that number, build a stored tile
on a space of its colour that shows that number, sell crates of that number, or hire farmhands, who turn a die up or
down. Tiles act when built, and filling a whole region scores its size plus a bonus that shrinks each season. After
five seasons the most points wins.

- **Players:** 2-4, any mix of people and computer opponents; one person plays a Normal computer opponent
- **Folder:** `games/larchmere`
- **Credits:** inspired by The Castles of Burgundy

### Northlight Fair

![Three traders in the last season at a lantern-lit table on a wool cloth with a woven border: a field, a hall, pots and a field on the row, the empty sky board waiting for northern lights, the bag on the left and the bell in its oak frame on the right, and each trader's seal stones and ledger of goods on a mat along the near edge](docs/screenshots/northlightfair.jpg)
A winter fair over three seasons. On your turn draw a good from the bag onto the row, or ring the bell to sell the
whole row: everyone bids once in the open with a numbered seal stone, and the best bid takes the row and swaps its
stone for the one in the middle. Amber, banners, fields and rain, sets of crafts and landmarks score; hazards cost the
winner, and the fourth northern light ends the season. Most points after three seasons wins.

- **Players:** 1-4 (computer at Easy, Normal or Hard for any empty seat); one person plays two computer traders
- **Folder:** `games/northlightfair`
- **Credits:** inspired by Ra

### Sevenfold Vale

![Sevenfold Vale in the middle of a four-player game: a river valley of seven coloured lands, cottages, markets and a keep in each player's colour on reshaped hexes, the path board on the right and the player panels with their power bowls above](docs/screenshots/sevenfoldvale.jpg)
Choose a folk with a home land, then reshape the hexes beside your buildings into that land and build on them:
cottages grow into markets, shrines, a sanctum and your keep. Building beside a rival offers them power, which flows
from bowl to bowl; send sages up four paths, join four buildings into a town, and score what each round's tile
asks for. After six rounds the biggest joined group, each path's leaders and what you have left add up; the most
points wins.

- **Players:** 2-4, any mix of people and computer opponents; one person plays a Normal computer opponent
- **Folder:** `games/sevenfoldvale`
- **Credits:** inspired by Terra Mystica

### Sunpeak Trail

![Riverbend in round 10: four expeditions spread along a river through hex jungle, rapids and lily pads, every explorer's open hand on the left, the market and the reserve on the right, and the hand of the explorer to move along the bottom](docs/screenshots/sunpeaktrail.jpg)
Race your explorer from the landing to the sun terrace. Each card moves you through hexes of its own terrain (jungle,
water or village coins), and you buy one better card a turn with the rest of your hand. Open barriers, climb rubble,
leave weak cards behind at camps and raid caves on the way; the first to the terrace ends the race at the end of the
round.

- **Players:** 2-4, any mix of people and computer opponents; one person plays one to three computer rivals
- **Folder:** `games/sunpeaktrail`
- **Credits:** inspired by The Quest for El Dorado

### Bolt Haulers

![Bolt Haulers in the last round's flight on a salvage dock in space: three freighters bolted together from module tiles with thrusters, cannons and domed cockpits, rocks flying in at the hulls, a route card showing a side shower and the crews' little ships strung along a starlit route under a starfield](docs/screenshots/bolthaulers.jpg)
Each round you take tiles from an open yard one at a time and bolt them to your hull, clamp to clamp, then fly it
along a route of rocks, raiders, depots and markets. Rocks and raider shots knock tiles off, and a hull can split in
two. Payday pays for finish place, the tidiest hull and cargo, less every tile lost; most credits after three rounds
wins. Tiles clank and bolt home, rocks thud, cannons zap, a soft chime marks your turn and coins ring at payday.

- **Players:** 1-4 (computer at Easy, Normal or Hard for any empty seat)
- **Folder:** `games/bolthaulers`
- **Credits:** inspired by Galaxy Trucker
### Wealdmark

![A countryside of square land tiles on an oak table: walled towns full of red-roofed houses, two chapels among green meadows, lanes winding between them, and wardens in four colours standing on what they claim](docs/screenshots/wealdmark.jpg)
Each turn, draw a land tile and lay it so every edge matches its neighbours: lane to lane, town wall to town wall,
meadow to meadow. Then you may stand one of your seven wardens on a lane, town, chapel or meadow of that tile.
Finished lanes, towns and chapels score at once and send their wardens home; when the tiles run out, the rest and
the meadows score, and the most points wins.

- **Players:** 2-4, any mix of people and computer opponents; one person plays a Normal computer opponent
- **Folder:** `games/wealdmark`
- **Credits:** inspired by Carcassonne

### Saltmark

![Saltmark mid-game: a sea chart of the North Sea and the Baltic with real trading towns from London and Bruges to Bergen, Visby and Novgorod, wooden trader blocks in four colours on the posts between them and little office houses on the towns' squares](docs/screenshots/saltmark.jpg)
Place traders on the posts of the routes between real medieval trading towns. Hold every post of a route to claim it:
open an office in one of its towns, learn the ability a town teaches, or take a point, while each town scores for
whoever holds the most offices there. Push rivals off posts (they get a trader back for it), and at the end add your
abilities, the towns you hold and your widest chain of office towns.

- **Players:** 2-4, any mix of people and computer opponents (Easy, Normal or Hard); one person plays a Normal
  computer opponent
- **Map:** 26 real towns at their real places (coastlines from Natural Earth)
- **Folder:** `games/saltmark`
- **Credits:** inspired by Hansa Teutonica

### Cinder Run

![Four crews mid-race on a black-sand road at dusk: rams and dust in the pack, a wreck burning behind them, boulders and lava vents across the lanes, the dice on the dash](docs/screenshots/cinderrun.jpg)
Each turn roll three dice and give one to each of your cars, then pick the way it drives: straight on, or veer to ram
and shove rivals into boulders, lava vents and off the road's edge. Your Sting can fire after you drive. The road falls
away behind the leaders and takes any car left on it. Score by crossing the finish line first, by wrecking rival cars,
and by being the last crew left racing; a crew with no car left rolls boulders down from the ridge.

- **Players:** 2-4 crews of three cars, any mix of people and computer opponents; one person races a Normal computer crew
- **Folder:** `games/cinderrun`
- **Credits:** inspired by Thunder Road: Vendetta

### Bottleworks

![Four soda works in round four: bottling carousels, robot arms and crate racks on each floor, an order tile up for auction and tiles waiting on the belt above, each works paying out by its meters](docs/screenshots/bottleworks.jpg)
Run a soda bottling works for five rounds. Bid crew for your place in line, bring tiles to the market belt, then
buy bottlers, robot arms, crew bots and crate racks for your floor. Each shift pays for every batch you can both bottle
and store, less the power you draw at a price that keeps rising; the last round pays double, and the most cash wins.

- **Players:** 2-4 works, any mix of people and computer opponents; one person plays a Normal computer works
- **Folder:** `games/bottleworks`
- **Credits:** inspired by Power Grid: Factory Manager

### Ashlar

![Four city-states late in the third age: their wonders rising stage by stage on stone plinths, cities of coloured cards in columns, and the hand of the seat choosing lifted face up in the middle of the table](docs/screenshots/ashlar.jpg)
Over three ages, draft cards from hands that lie face up and pass round the table, one seat picking at a time. Build each
card into your city with goods you make or buy from your neighbours, set it under your wonder to raise the next stage,
or sell it for coins. Arms are compared with both neighbours after each age; the most points from buildings, wonder,
coins, battles, trade, societies and learning wins.

Two players share a neutral third city that sits between them. It has a city-state, coins and a face-up pile of cards
instead of a hand. Each round one player holds its marker: they take the pile's top card into their hand, pick their
own card, then pick a second card from the same hand for the neutral city, which builds it or raises its wonder (it
sells only a card it can do nothing else with). The other player then picks, the hands swap, and the marker changes
hands. The neutral city fights both players and is scored, but it cannot win.

- **Players:** 2-4 (two play with the neutral city between them; computer at Easy, Normal or Hard for any empty seat; a lone person plays two Normal computer players)
- **Folder:** `games/ashlar`
- **Credits:** inspired by 7 Wonders (the two-player game is its official two-player rules)

### Ochre Row

![Three computer traders mid-game: five painted commissions with gold and silver coins above them, a row of swap and gather cards, bowls of ochre, cinnabar, malachite and lapis cubes, the hand of the trader to move along the front, and each trader's chest of cubes and cards on their mat](docs/screenshots/ochrerow.jpg)
Trade pigments on a street of colourmen. Gather ochre, then refine and swap it up into cinnabar, malachite and lapis
with the trade cards in your hand, buy better cards from the open row, and spend the pigments on painters'
commissions; the first two carry gold and silver coins. When someone claims their sixth commission (fifth with four
players) the round is played out, and the most points wins.

- **Players:** 1-4 (computer at Easy, Normal or Hard for any empty seat)
- **Folder:** `games/ochrerow`
- **Credits:** inspired by Century: Spice Road

### Worsted

![Worsted in the railway era with four players: a map of the West Riding from Skipton to Sheffield with mills, works, kilns and pit heads in four colours on the towns' spaces and railways in their owners' colours between them, every hand face up in the panels on the left, the price board and the player's tiles on the right, and Indigo choosing the card it pays with](docs/screenshots/worsted.jpg)
Build mills, works, potteries, collieries, ironworks and breweries in the real towns of the West Riding, join them by
canal and then by railway, and sell cloth, metal goods and pots to the outside markets, paying for each action with a
card (every hand is face up). Sold and used-up tiles raise your income; at the end of each era your links score the
towns they join and your flipped tiles score their points. Most points after the railway era wins.

- **Players:** 2-4, any mix of people and computer opponents (Easy, Normal or Hard); one person plays a Normal
  computer opponent
- **Map:** 20 real towns, 2 brewing villages and 5 outside markets with the real canals and early railways between them
- **Folder:** `games/worsted`
- **Credits:** inspired by Brass: Birmingham

### Lampline

![Four rail companies mid-game on the Europe map: red, blue, green and gold trains on cream bases along routes between real cities, the market's five cards, the deck and the ticket pile on the right, and every company's open hand and tickets along the bottom](docs/screenshots/lampline.jpg)
Draw coloured cards, then spend a set of one colour to lay your trains on a route between two real cities. Tickets
name two cities: join them with your own trains by the end to score them, or lose their points. Every hand and every
ticket lies face up, so you can see who is racing for which route; a station lets you borrow one rival route at its
city. Most points wins once a company runs down to its last two trains.

- **Players:** 2-4 companies, any mix of people and computer opponents at Easy, Normal or Hard; one person picks one
  to three computer rivals
- **Maps:** Europe, North America, The Alps, The Danube, Anatolia, The Ganges Plain, The Southwest (city data from
  GeoNames, CC BY 4.0; land, rivers, deserts, state lines and mountain ranges from Natural Earth; the Southwest's
  relief from NOAA's ETOPO 2022, public domain)
- **Folder:** `games/lampline`
- **Credits:** inspired by Ticket to Ride and Ticket to Ride: Europe
### Kitamae

![Kitamae near its end with four players: houses in four colours round nearly every town from Nagasaki to Edo, porters and boats on the roads and sea lanes, the market in the Sea of Japan down to its last card, a Merchant trading at the goods plaques](docs/screenshots/kitamae.jpg)
Each turn play one card from your hand, all of it face up: move your porters and boats and build houses in the towns
they reach, make goods in a province, trade at the market, buy new cards, or take your played cards back. The game ends
when someone builds a fifteenth house or buys the market's last card (a safety cap of 100 rounds never comes near).
Every card you own then scores for its patron: coins, towns, provinces, kinds of goods, travellers or a craft.

- **Players:** 2-4, any mix of people and computer opponents (Easy, Normal or Hard); one person plays a Normal
  computer opponent
- **Map:** 29 real towns at their real places (coastlines from Natural Earth)
- **Folder:** `games/kitamae`
- **Credits:** inspired by Concordia

### Hoardwake

![Four burglars mid-game in the dragon's warren: pawns carrying glowing treasures across the stone board, the dragon coiled beyond the depths with its bag and the noise tray, the deep row of hero, item and monster cards on the right, every next hand face up on the left](docs/screenshots/hoardwake.jpg)
Your cards give skill to buy better cards, swords to fight monsters and boots to walk the warren's tunnels. Take one
treasure and get out through the gate: escaping is worth 20 points more. Noise drops your cubes into a tray; when the
dragon wakes they go into its bag and every one of yours it draws is a wound, and ten wounds in the depths knock you
out with nothing. Most points wins, from treasures, gold, cards, caches and crowns.

- **Players:** 2-4 burglars, any mix of people and computer opponents (one person plays against 1 to 3 computer burglars); hands lie face up
- **Folder:** `games/hoardwake`
- **Credits:** inspired by Clank!: A Deck-Building Adventure

### Atlas March

![Three armies at war on a map of the real world: wooden troops with their counts on every region, the hand of the player to move face up in the South Pacific, the dice in their tray and the plaques under the map](docs/screenshots/atlasmarch.jpg)
Each turn raise troops from the regions and whole continents you hold, trade sets of cards for more, then attack your
neighbours with the dice: up to three for the attacker, two for the defender, highest against highest. Take a region
and earn a card; end with one move of troops through your own land. Every hand of cards lies face up. Put every rival
out of the game, or play capitals, the shorter game: hold your own capital and take every rival's. The defender always
rolls the most dice allowed, and a war still on after 100 rounds goes to the player with the most regions.

- **Players:** 2-4, any mix of people and computer opponents (Easy, Normal or Hard); with two, a neutral army holds a
  third of the map; one person plays a Normal computer opponent
- **Map:** 42 regions of our own in six continents, from real geography (coastlines and countries from Natural Earth)
- **Folder:** `games/atlasmarch`
- **Credits:** inspired by Risk

### Vinewright

![Four estates in their sixth summer: leafy vines in the fields, small buildings on the plots, workers on the board's summer actions and every hand of wine orders and visitors face up](docs/screenshots/vinewright.jpg)
Grow a hillside vineyard over the years. Each spring pick a row of the dawn track (an early start or a better gift),
then send your workers to the summer and winter actions: plant vine cards, build, harvest grapes, make wine and fill
wine orders (you pick which wines) for points and steady income, with visitors from your hand to help. Every hand lies face up. The year
someone reaches 20 points is the last; the most points wins.

- **Players:** 2-4, any mix of people and computer opponents at Easy, Normal or Hard; one person plays a Normal computer
- **Folder:** `games/vinewright`
- **Credits:** inspired by Viticulture Essential Edition

### Tideholm

![Four players mid-game on the Crosswater sea map: four islands of pinewoods, clay pits, kelp shallows, salt flats and basalt cliffs round a cross of turquoise water, ships under each player's sails between them and the black pirate ship in the middle, hamlets, towns and paths on the islands, harbour piers, every hand face up on the left and the turn's plaques on a wooden dock](docs/screenshots/tideholm.jpg)
Each game deals a new island, on the Classic hexagon or a Wild coast grown at random. Roll two dice each turn: every
land showing the number yields its card to the hamlets and towns on its corners. Spend timber, clay, kelp, salt and basalt on paths, hamlets, towns and charts, trade with the
bank or offer a trade to another player, and keep the corsair off your lands. Every hand is face up. The first to ten
points wins.

Four sea maps add open water between islands: Outer Isles (a home island and three small isles, 13 points),
Crosswater (four islands round a cross of water, start on any, 12 points), Saltwaste (a big island cut by a belt of
dunes, 12 points) and Scattered Sea (islands scattered at random, 12 points). Build ships (timber and kelp) along the
sea from a coastal hamlet, sail the open end of a line once a turn, settle a new island for a bonus point, and keep
the pirate, who blocks ships and robs their owners, off your shipping lines. Longest Path counts paths and ships
together.

- **Players:** 3-4, any mix of people and computer opponents; one or two people get Normal computer opponents to make three
- **Folder:** `games/tideholm`
- **Credits:** inspired by Catan and its Seafarers expansion

## For developers

```sh
scripts/fetch-deps.sh   # the pinned engine SDKs (scripts/deps.lock)
scripts/build.sh        # build/native and build/cart-wgpu/carts/<game>.wasc
```

- [AGENTS.md](AGENTS.md): building, tests, gates and how to add a game.
- [docs/boardkit.md](docs/boardkit.md): the shared board-game kit (turns with undo, computer players, decks, dice,
  cards, cursors, lobby, credits).
- `games/kitdemo`: a tiny two-player card game that uses every part of the kit. It is the template new games copy
  and is not part of the release.

## Licence

MIT (see [LICENSE](LICENSE)). Each game's credits and third-party licences are in `games/<folder>/CREDITS`.
