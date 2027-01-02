#!/usr/bin/env python3
"""Write CHANGELOG.md: every change Zeetures has made to openc2e, from the
commit history (each commit's full message), grouped by version and day,
newest first.

    python3 .github/changelog.py           # print it
    python3 .github/changelog.py --write   # write CHANGELOG.md
    python3 .github/changelog.py --check   # exit 1 if CHANGELOG.md is stale

Run from anywhere in the repository. Commits that change only CHANGELOG.md
and this script are left out, so the commit that updates the file (with a
version's entry here) does not make it stale.

When the version is raised (OPENC2E_FORK_VERSION in
src/openc2e/openc2eimgui/C2ToolBar.cpp), add the version to VERSIONS below:
its last commit (the bump, or the last commit folded into it) and a short
summary. Commits after the last entry are listed as "Unreleased".
"""
import re
import subprocess
import sys
from collections import OrderedDict

REPO_URL = "https://github.com/DotairZee/zeetures"
FORK_POINT = "dfcd46f2"  # openc2e's commit of 7 October 2026
OUT = "CHANGELOG.md"

# (version, last commit in it, summary); oldest first
VERSIONS = [
    ("0.1.0", "99b5f845",
     "The first five days of the fork: the pluggable creature mind interface and the homeostat mind; "
     "C1/C2 creatures interacting with objects; breeding from courtship to hatching; world saving; "
     "the C2-style menus, toolbars and kits; speech and Nornish; temperament and relationships; "
     "map fixes and engine crash, deadlock and hang fixes. The version number first shown in Help > About."),
    ("0.3.0", "35cfb114",
     "Renumbered past openc2e's last release (v0.2, June 2020), since the base already ran 825 commits past it. "
     "Hand, toolbar and menu work, sealed-pocket rescue, speech and walking fixes."),
    ("0.4.0", "82320cdf",
     "Food that cannot be eaten no longer counts as food; stalled meals end; starving creatures leave a "
     "foodless place by a known way out; lift links only from real rides; bodies float away again; the "
     "game speed control on the toolbar; script-moved creatures glide between ticks; vivid babies."),
    ("0.5.0", "60b22c3f",
     "Every object in the world saved with it (stage 3), C2's announcement windows, starving creatures "
     "walking to a remembered teleporter, and a repeated device press judged as one try."),
    ("0.6.0", "ac33de2b",
     "Signature scents; the hand takes things from creatures and keeps its mode; fertility switches; "
     "sunken and stranded creatures and objects kept out of the rock; the speed spin box; the portability "
     "audit for Windows and macOS; shut doors stop thrown creatures; a light old-age gray for breeds without "
     "old-age pictures; grown creatures tend the young and the senile; scents on the Ecology Kit's map; the "
     "\"+N\" notice list; pinch zoom; the hand pets on the head, spanks at the hips and pushes on the body."),
    ("0.6.1", "2c1d95d0",
     "The first version published as Zeetures, with builds for Linux, Windows and macOS. "
     "Notices kept through restarts, the hand's hot spot at the fingertip, scent dose bands and habituation, "
     "a narrower notice list, 32-bit Windows and Linux builds, and the README brought up to date."),
    ("0.7.0", "e97a386e",
     "The memorial stone, an Easter egg for the four who grew old together, and the \"Together\" notice when "
     "four or more that hatched together die of old age together; the world's additions and art recipes in the "
     "repository; the waterwheel and seabed airlock rides a touch less smooth; this changelog."),
    ("0.8.0", "f63adf35",
     "The same default world on any machine: the world additions built into the program, their art shipped or "
     "made in the engine from the player's own game, Home's settings as defaults, and the Boney Grendels and Frog "
     "Norns V3 packs fetched and imported; an Intel Mac build; all sounds on to start. Seasons that change "
     "creatures' biology (eat more in autumn, save in winter), how strongly inherited from the parents. The west "
     "sea airlock lets creatures out into the pool east of it; mind fixes that freed creatures pinned at walls "
     "and waiting on food out of reach; real crowdedness, radiation and slope senses; the population limit counts "
     "every creature; more fruit and bushes; stranded objects set back inside the rooms; a census of hunger and "
     "food every 5 minutes; the relationship map's zoom and drag; where each creature died kept with the world."),
    ("0.9.0", "db095114",
     "Seasons that shape breeding, bonds, rest and play, weighted by life stage (a spring breeding season, "
     "company as warmth and stronger loneliness in winter, more rest in winter and play in summer); curiosity "
     "that follows learning progress; eating ahead of a long time without food; food less pleasant the fuller "
     "a creature is; the research behind Zeetures listed in Help > About, with newer work beside each older "
     "source; about half the CPU use (a room lookup grid, cached record and kinship lookups, lighter status-bar "
     "and drawing work) and a built-in sampling profiler."),
    ("0.10.0", "6e872d9a",
     "Temperament partly passed on from the parents. Old custom genomes work: eggs with an author's description "
     "read and hatchable (and Import Genome takes eggs); the genomes' sense, drive, decision and attention cells "
     "set from what the creature does, so their emitters work (the norns' kin pheromones among them); instincts "
     "naming senses or no drive become inborn nudges judged by the genome's reward and punishment chemicals; lobe "
     "7 read as attention (Canny Norns' eating instincts); brain profiles giving added lobes roles in the mind "
     "(Nova Subterra and Canny Norns known, others read from their wiring), shown in the Breeder's Kit."),
    ("0.11.0", "f5e5ae6f",
     "Temperament that shifts with experience while young (hurt, comfort, fights, exploring), tapering as a "
     "creature grows up; the soil's nutrient cycle (breakdown, seeping downhill, the dead feeding it, bushes "
     "growing by it), shown in the Ecology Kit with food smell as a scent; outdoor light following day and night; "
     "walking the way the creature faces (a cause of drownings); brain profiles reading search and chemical-fed "
     "lobes from wiring; Import Genome takes exported creatures; Creature's View without the viewer's own bubbles, "
     "seen through the creature's own eye (pupil by light and fear, blinking and drooping lids, iris tinted by its "
     "pigment genes, sight doubled when hurt and rippling underwater), centered on what it looks at, the world "
     "showing through a checkered screen."),
    ("0.12.0", "46e2d6ae",
     "Ways out of the seas: the submarine picks up swimmers along its path and lets them out dry at its next "
     "dock, the west sea's airlock draws in every creature down in the sea near it, and the three jump pads in "
     "the seas throw creatures in an arc onto the shore instead of into the sky; creatures fall to far floors "
     "instead of jumping there in one step (at the desert lift's shaft and the treehouse platform's end); no "
     "fruit bushes on the water's surface."),
    ("0.12.1", "44dd6505",
     "Fixes: creatures no longer fall down the cage lift's shaft stepping into the tunnel at its middle stop; "
     "wide creatures by the pipe machine stay in the room map; a creature stuck on the seabed tries the jump pad "
     "beside it instead of pacing (the way out of water ignores floors it cannot step up to); hatchlings stand "
     "where their egg lay instead of in the floor; the far-east lift balcony's railing keeps creatures in; a "
     "developer aid prints creatures' fuel chemicals."),
    ("0.13.0", "ee4c076a",
     "Lifts, boats, the submarine and call buttons are saved with the world, with their riders still aboard; "
     "five more fruit plants in compact and slender bush forms, potted away from the earth, and the upper-east "
     "deck's bush moved to the cave under the east dock; brain relay cells pass on their whole state, so every "
     "creature keeps a full energy reserve; the metabolism restart is off unless asked for; the sea jump pads "
     "land creatures by their size; pocket rescues fixed: the incubator's glass terrarium is a room behind a "
     "door, creatures at the gene lab's west wall step back onto its floor, and a rescued creature goes back "
     "to the side it came from; developer aids for the energy chain and for cutting a creature's air."),
    ("0.14.0", "2947236d",
     "Creatures look after their friends: food a creature carries over and drops counts as its gift, a well-fed "
     "creature brings food to a hungry friend, and creatures may go after one that just hurt a friend; foragers "
     "no longer row straight back to a shore they just searched; railings close the treehouse platform's and the "
     "scaffold's open ends; creatures no longer step off into the cage lift's shaft when a nearer floor is beside them; a fall that starts just under a floor line begins on it; lifts rest half as long "
     "between rides; no fruit bushes in lift shafts."),
    ("0.14.1", "58cd1380",
     "Fixes: the gene splicer works: two creatures in its pods give an egg crossed from both (one gives a "
     "clone), and the Owner's Kit says the baby was spliced from them; eggs being hatched can no longer be "
     "cut off by a creature pushing, pulling or hitting them, which left grendel, ettin and norn eggs that "
     "never hatched, and eggs stuck that way start again at load."),
    ("0.15.0", "cb77e0c8",
     "The Life Kit's Metamorph Device stands in every world, in the gene splicer room: a creature put in its "
     "cabin is replaced by a newly hatched copy of the other sex, and a switch on the device (a lightning bolt "
     "or a skull) chooses whether the creature put in is ended at once or poisoned, kept with the world; only "
     "the hand runs it. Fix: a click on hotspots that objects' scripts set up ran the wrong action."),
    ("0.16.0", "a1c18476",
     "The glass tube between the domed lab and the gene splicer room is walked: its car is gone, the tube "
     "slopes down into the gene lab, which is widened west behind a new rock face, with stalactites under the "
     "cave arch and the teleporter moved beside the tube's end; the cage lift by the huts no longer stops at "
     "the old deck, which now holds its pulley on bamboo props. The tube's pictures are made from the "
     "player's own game files, in the engine, the same on every machine."),
    ("0.16.1", "630f3c58",
     "Fix: the cage lift by the huts goes down to the lower deck again, with its caller there, in saved "
     "worlds too."),
    ("0.16.2", "7e8c9bf8",
     "Fixes: creatures pressed against the gene lab's east wall no longer bob up and down in the rock; the "
     "gene lab's console stands behind creatures walking past."),
    ("0.16.3", "784a4df6",
     "Fix: the domed lab's glass lift is behind creatures walking past it, and still in front of the "
     "creatures riding in it."),
    ("0.16.4", "3a71370b",
     "Fix: the glass tube's checkered glass runs on around the pulley by the huts, so creatures inside "
     "show through it there too."),
    ("0.16.5", "88f0214c",
     "The Metamorph Device stands 20 px further west in the gene splicer room, its switch with it."),
    ("0.16.6", "09400119",
     "Fix: creatures no longer walk in mid-air across the domed lab's left side and through its glass "
     "lift's shaft; a wall stands at the shaft's left side."),
    ("0.16.7", "cc218617",
     "The domed lab's power is switched on and off by the button on the dock's wall (where the pod used to be "
     "called), no longer by the generator on the desk; the gene splicer knows its power after a load, and its "
     "\"no power\" window no longer opens."),
    ("0.16.8", "585ae575",
     "The submarine has a caller at each of its three stops (the sea cave's dock, the airlock under the seabed "
     "and the east dock): a press brings it from wherever it is docked; a submarine saved mid-trip gets its "
     "buttons back at load."),
    ("0.16.9", "67a78941",
     "Fix: creatures at the east end of the sandy tunnel under the west sea now pass behind the tunnel's "
     "bronze collar, not in front of it."),
    ("0.16.10", "5f417596",
     "Fix: creatures share food with friends who are really hungry; a friend's hunger was read from a "
     "chemical that never changes in Creatures 2."),
    ("0.16.11", "7589bb9f",
     "A second skinny fruit bush in the gene splicing room, by the teleporter where the glass tube comes in. "
     "Fix: riders stay aboard the submarine (and other vehicles) for the whole trip; they were let out and "
     "taken back many times a second."),
    ("0.16.12", "2ccfcbd5",
     "The submarine is drawn in front of creatures and its callers behind them, beneath the submarine; the "
     "east dock's caller moves out from behind the rock onto the berth's back wall. The gene splicing room's "
     "west half has its floor on the drawn floor slab, 10 pixels higher."),
    ("0.16.13", "9772325e",
     "Fix: the egg machine under the gene lab lays one egg at a time; while the world was at its population "
     "limit it kept laying ettin eggs that could not hatch, and the pile is cleared at load."),
    ("0.16.14", "b71b325f",
     "The domed lab's power button is green while the power is on and red while it is off."),
    ("0.17.0", "59623f5f",
     "The Breeder's Kit has an Insemination tab for female creatures: choose any creature of her kind, male "
     "or female, living, departed or a genome file, see the two side by side with their temperaments and "
     "kinship, and she conceives from its genes. Creatures' genes are kept when they die so they can be "
     "chosen later."),
    ("0.17.1", "e4a93669",
     "Objects resting on open water sink (a toy, a tin and others lay on the east sea's surface). The "
     "Chronicles Kit's History shows a detail's full text on hovering, its Details column half as wide, and "
     "the kit fits each page, so Statistics is no wider than it needs. The changelog check no longer fails "
     "on every push."),
    ("0.17.2", "a572debe",
     "Fix: the Metamorph Device takes only a creature inside its cabin, no longer one standing beside it."),
    ("0.17.3", "de5f38a9",
     "Fix: the white line in the sky over the west sea is gone (a stray row of pixels in one frame of the "
     "game's own picture of the big tree, now made without it). The Insemination page keeps one width "
     "whichever donor or source is picked, and looks for genome files each time it is opened."),
    ("0.17.4", "ad766b2b",
     "The Owner's Kit's Relationships list shows seven rows and scrolls, so the kit is less tall."),
    ("0.17.5", "e26c1a31",
     "The Genetics folder is tidied when a world loads: babies' genomes that no world needs any more go "
     "to the system's Trash, so the folder no longer grows by hundreds of files a day."),
    ("0.18.0", "2d1670d4",
     "Install and play with no command line: a Windows installer, a Mac app in a disk image (Apple Silicon "
     "and Intel) and Linux AppImages. Zeetures finds Creatures 2 in the usual Steam and GOG folders, or asks "
     "for its folder once and remembers it (File > Creatures 2 Folder changes it). A release keeps a "
     "system's download from the one before when its build fails, so macOS no longer drops out."),
    ("0.18.1", "7cf503c5",
     "A starving creature with no food in sight and no known way out tries a lift: it rides one that is "
     "there, calls one, or walks to one it can see (the west airlock's corridor, whose only ways out are lifts)."),
    ("0.18.2", "3ee6c7a9",
     "A new program icon, drawn from scratch: an egg with a heartbeat, a pale pink core in a mauve shell "
     "with a plum outline. It is the window icon and the icon of the Windows, macOS and Linux packages."),
    ("0.18.3", "5ad16c0e",
     "Each creature ages at its own pace, 0.9 to 1.1 times its genome's lifespan, drawn at hatching: creatures "
     "of one genome no longer all die at the same age, and a hatching boom no longer becomes a wave of old-age deaths."),
    ("0.18.4", "c7ce359a",
     "Creatures no longer fall through the upper-east deck over the lift's shaft, or out of the lift's cage at its "
     "top stop: a floor line running along a room's bottom now holds creatures and objects too big for it."),
    ("0.19.0", "4e950b64",
     "Old Creatures 2 COBs work as they did in the original game: speech commands (SAY$, SAY#), scenery objects, "
     "scripts whose blocks do not nest, objects compared with numbers, and more; 115 of 116 objects from a large "
     "archive of fan COBs now work. A COB that cannot be added says why instead of closing the game. Custom worlds "
     "(not made from Eden) no longer get the additions written for Eden's map."),
    ("0.19.1", "565e665d",
     "Creatures explore more, and more wisely: a place stays interesting until visited a few times and becomes "
     "interesting again after a long while away, and the young explore most."),
    ("0.20.0", "3fbb1b63",
     "Genes shape the mind: part of each creature's temperament comes from its own genes' chemistry (bred and "
     "custom lines can be bolder, calmer or quicker to anger), and eight mind settings are inherited: how fast it "
     "learns, how decisive and patient it is, how much it wanders, and how readily it learns about danger, food, "
     "water and company. Shown in the Owner's Kit; genes.csv tracks the population's averages over generations."),
    ("0.20.1", "0eb8ea82",
     "A fruit bush grows in the west airlock's corridor, among the hungriest places with no food."),
    ("0.20.2", "b213d294",
     "The far west workshop's fruit bush is no longer hidden behind the dark rock: it stands in front, pot "
     "and all."),
    ("0.20.3", "fdec90f4",
     "The submarine no longer drifts off through the world after a game is loaded: saved mid-trip, it now waits "
     "at its last dock. The far west workshop's bush moved a little right, and the bush by the big gold pot under "
     "the domes stands in a planter."),
    ("0.20.4", "2bc272b1",
     "An object that came to rest half inside the rock is set back where it fits."),
    ("0.21.0", "db545f0c",
     "Creatures learn by watching each other, from their own family most and when young most: what things are "
     "good for, where food is, and which places and drops hurt. They name the things they use, often for a young "
     "one of their family, and family pick up each other's words faster."),
    ("0.21.1", "3a233b58",
     "The submarine no longer falls off the screen when a game is loaded. Creatures can no longer push it while it "
     "travels: that restarted its trip part-way, and over many trips it lost track of its own settings."),
    ("0.21.2", "8b899577",
     "A creature that starves is recorded as starved, not as \"organ failure,\" even when it fainted before its "
     "hunger had risen."),
    ("0.22.0", "0e4cbfc1",
     "Bacteria and disease, as in the original game: germs live in dark caves and rotting food and are carried by "
     "grendels; creatures catch them, sneeze, cough and run a fever, spread them by sneezing, and get better as "
     "their antibodies build up. Others look after the ill as they do the young. The Health Kit shows a creature's "
     "illness, and the Ecology Kit's map shows where the germs are. Each kit can now turn its own notices on the "
     "status bar on or off."),
    ("0.23.0", "aa0130fc",
     "Air pressure moves between rooms and makes the wind, as in the original game: storms raise it, the weather "
     "machines push it up or down, and the wind blows from high pressure to low, so the clouds drift with the "
     "weather instead of always meeting the same wind. The Ecology Kit's pressure and wind maps show it change."),
    ("0.24.0", "1cd1e5b2",
     "Radiation spreads out from the volcano and the sky as in the original game, following doors as they open "
     "and close. The fruit of the volcano's ember-red bushes now carries EDTA, the only cure for the heavy metals "
     "that radiation builds up in a creature."),
    ("0.25.0", "2da71d25",
     "Heavy metals now matter: a creature carrying them feels a dull pain that grows with the amount, and they slowly "
     "wear down one of its organs until, left for days, they can kill it; the volcano's fruit cures them. "
     "Radiation also lowers the chance of conceiving, and a baby exposed to it in its mother or its egg hatches "
     "with extra mutations, which its own children inherit."),
    ("0.25.1", "6b5845be",
     "Creatures in lasting pain now go back to places where it eased, and the volcano's fruit soothes the pain of "
     "heavy metals as soon as it is eaten, so poisoned creatures find their cure: in a twelve-day test their heavy "
     "metals fell almost twice as far, with less pain."),
    ("0.26.0", "0e6273fe",
     "Creatures poisoned by heavy metals are now cared for like the sick and the young, and creatures learn the "
     "volcano's fruit as a medicine of its own: those who know it eases pain bring it to sufferers and go looking "
     "for it when they hurt. The Health Kit's Doctor shelf has the volcanic fruit, for heavy metals from radiation "
     "poisoning. Swarm bees stuck against walls now join their hive."),
    ("0.26.1", "1e0c2adb",
     "The Breeder's Kit's Breeds page shows each breed as a whole creature facing you, male and female, instead of "
     "just their faces, and its list of breeds grows to match."),
    ("0.26.2", "e98cf280",
     "The program icon's egg is now tipped as if rolling, its heartbeat still level, to match the new Zeetures logo."),
    ("0.27.0", "a204085e",
     "Lighter and safer: the creature mind no longer writes a running commentary to the log (about 70 MB an hour "
     "in a world of a hundred creatures; now a few kilobytes), and each sound is decoded once instead of at every "
     "play. (An earlier version of this note also claimed about 100 MB less memory; measured again, the difference "
     "was the moment it was measured, not the change.) A save the game cannot read is kept aside rather than "
     "overwritten. The downloads carry only the game: no developer tools, and 2.7 MB of unused pictures gone."),
    ("0.28.0", "9a94d3fc",
     "Faster, and rotten fruit. A world loads in seconds (a crowded one took over a minute at every start in a "
     "player's folder), play takes about a third less of the processor, and players' downloads leave out the "
     "developer switches; Linux's are fully optimized. Our bushes' fruit now rots where it lies, feeding the soil "
     "and the germs of rotting food; eating it hurts and may bring illness, and creatures learn it apart from good "
     "fruit. A saved game that cannot be read is now shown on screen, with a way to put it back. Windows builds "
     "again (they had failed since 0.19.0)."),
    ("0.28.1", "2f6ff0cc",
     "The Breeder's Kit's Breeds page is as wide as its pictures, and the Mind Kit's Places page no longer grows as "
     "wide as the screen."),
    ("0.28.2", "030e599f",
     "File > Exit saved an emptied world: quitting now saves it whole, an empty world is never saved over a good "
     "one, and a world already stripped gets its objects back. File > Exit also works while paused. Players' builds "
     "open no listening port, so no firewall question at the first start."),
    ("0.28.3", "31d17d7e",
     "The first players' reports fixed: display scaling on Windows, speaking after naming a world, creatures that "
     "grew up unable to breed, sleep broken off within seconds, a crash at some births, and clearer wording of what "
     "a creature is doing."),
    ("0.28.4", "5e88e479",
     "Spring and summer fruit that feeds: hatchlings no longer starve on a full stomach in a new world."),
    ("0.28.5", "7dada256",
     "Z's over creatures for as long as they sleep, and grendel eggs that hatch without the Boney Grendels pack."),
    ("0.29.0", "c292a7f3",
     "Creatures move smoothly from pose to pose, with pictures made between the game's own by turning each part at "
     "its joint; Camera > Smooth Movement turns it off."),
    ("0.29.1", "07727e4b",
     "The hidden passage west of the incubator's pond can be walked both ways, and a world whose breed files are "
     "missing no longer crashes: its save is kept safe."),
    ("0.29.2", "1a1f7ddd",
     "Smooth walking without pauses or sudden turns, a world opened at every launch if you like, and creatures put "
     "down on the volcano's catwalk."),
    ("0.30.0", "6a7941e0",
     "Creatures that answer when spoken to: they look at you, try your words, look at what you name, and weigh the "
     "verbs they know; and Ctrl+S says your last words again."),
    ("0.31.0", "7b2eab6f",
     "Names of your own: teach creatures what to call your hand and things, and they use them and teach one another; "
     "and following goes with the creature selected."),
    ("0.32.0", "6f395b70",
     "Help in depth: 43 topics with a search and links, one for every kit, opened with F1."),
    ("0.32.1", "4ecc0052",
     "Favourite places saved; Save World As copies photos and genes; the Syringe brings back the newly dead; "
     "the arrow keys and dragging stop following."),
    ("0.33.0", "0504ceaf",
     "Zeetures updates itself from inside the game, with switches for checking and for installing automatically; "
     "Backspace no longer leaves a block in typed words."),
    ("0.33.1", "fb8699f5",
     "Creatures that drop off where they stand sleep properly, instead of dozing on and on."),
    ("0.33.2", "726e7673",
     "Creatures eat before bed, and hunger no longer cuts a sleep short; the horizontal scroll bar goes round with the world."),
    ("0.33.3", "52b45fdc",
     "The incubator's waterfall calms instead of lulling creatures to sleep; eyes shut while a creature is out cold; a larger icon."),
    ("0.33.4", "34984e9e",
     "Raindrops stuck against rocks are cleared away."),
    ("0.33.5", "69811014",
     "The laptop opens and shuts with a click, and can be picked up whether open or shut."),
    ("0.34.0", "ee3cf3ed",
     "View > Creature Frame Rate: choose how smoothly creatures move, from the original 5 per second to 60."),
    ("0.34.1", "8c12ec45",
     "Room heat is saved, so the boiler room no longer starts each session hotter than the volcano; the incubator's cave is lit, so newborns there get less sleepy."),
    ("0.35.0", "7e0b3908",
     "Preferences gathers every setting in one window; the words creatures learn can be changed per world or for all, with the game's six languages, Nornish and 19 draft translations; speech bubbles and the computers use Fusion Pixel, with Greek, Cyrillic, Japanese, Chinese, Korean, Hebrew, Arabic and Thai; the Creature's View can be resized and its blinking turned off; the status bar's parts can each be hidden; a landing in the lab lift's shaft."),
    ("0.36.0", "ecb1bd2a",
     "The music follows the creatures in view: their contentment and the danger they face shape it, it falls silent with none in view, and births, deaths and creatures close to death have their own pieces; CAOS MUSC."),
    ("0.36.1", "98253461",
     "The grendel egg pile hatches one grendel at a time: eggs that waited while the world was full no longer all hatch together."),
    ("0.36.2", "20c074ae",
     "Instincts and brain genes are read for any C2 brain (Nova, Canny, Akamai and their hybrids): an instinct keeps the conditions it can read, lobes are found by what reads them, and hybrids missing added lobes keep their object instincts."),
    ("0.36.3", "9e00d30d",
     "C2 genomes are read whole, whatever their genes: a damaged or imported gene no longer refuses the genome; chemistry, stimulus, gait and pose genes are read within the game's ranges. (0.36.2 had no installers; its change is in this one.)"),
    ("0.36.4", "b02c3a2e",
     "Damaged pose genes are read as the game reads them: a stray character becomes the pose the game would show."),
    ("0.37.0", "66a5014d",
     "Old objects' CAOS works: objects show speech and thought bubbles (BBLE: Holo Doc, Zora Castle, the Borg Doozer); eggs made by scripts get an \"Egg laid\" notice and objects can clear theirs (EVNT, RMEV); rooms' links can be read and dropped (RMNO, RMN#, RMNR, RMND, DELN: Volcano Garden, Plato Project); DRV! gives a creature's strongest drive, OBSV the door value ahead, and TELE lets a vehicle's riders out elsewhere."),
    ("0.37.1", "fb44a41d",
     "The airlock stays open to the sea, flooded and shut to land while the submarine comes to it, so creatures in the chamber no longer drain it in the submarine's way; it works as before once the submarine has docked."),
    ("0.38.0", "b2fc3a84",
     "Kits in their own windows (experimental; File > Preferences > Display): a kit, the Creature's View or Preferences dragged out of the game becomes a window of its own, on another monitor if you like, and comes back when dragged in; a bamboo bridge from the flying fox's landing up to the ledge before the stone arches."),
    ("0.39.0", "3e2e6f14",
     "Words from the C2 manual: typing \"yes\" or \"no\" praises or blames a creature that knows the word, \"what\" and \"why\" have it say what it is doing and the need behind it, and \"look\" turns it to the thing by the hand and has it name it; creatures say how strongly they need something, from \"very\" to \"extremely\"; the Creature's View can show the creature itself, its bubbles and (by default) its name in the window's title."),
    ("0.40.0", "a100cfb6",
     "Learning to talk as children do (experimental, Preferences > Creatures > Language): words mean what was in view when heard, phrases grow with the words known, speech aimed at a creature teaches most, words fade unless heard again after a pause or slept on, creatures make up names for things and the colony settles on one, and the young stretch words, babble and run words together; explained in Help > Learning to talk (experimental); the status bar keeps one height whatever parts it shows."),
    ("0.40.1", "631c3cad",
     "Crowded creatures walk out of a crowd toward the emptier side, so the crowd that gathered under the incubator, fed by the endless cave fungus, thins out; rooms Zeetures adds start with no wind instead of garbage values."),
    ("0.40.2", "b49c71ec",
     "For freezes on Windows: when the game stops responding for 8 seconds its log now says what it was doing and where (as on Linux), and the last session's log is kept as zeetures-log-previous.txt so it survives closing the game; settings are no longer read from disk every frame; a walk through the rooms that could loop for ever now gives up; the log says how long each save took."),
    ("0.40.3", "95b035b7",
     "Creatures stop gathering in crowds: they expect to feel crowded from walking up to, or staying in, a group of four or more, and no longer walk out of one crowd into the next; at the population limit a willing pair mates without an egg instead of not at all, and after any mating desire rests for about ten minutes, so would-be mates no longer cluster with their desire at its height. In copies of a full world they explored more, felt crowded and went hungry less."),
    ("0.40.4", "8c77ac47",
     "Toys and other things lying buried in the ground under the dome's garden, or in the pit beside the incubator, are set back where creatures can reach them; the tree house's bamboo lift is drawn in front of the tube's glass at its walkway stop; creatures can step between the arch-ledge bridge and the ledge."),
    ("0.41.0", "ebd8932a",
     "File > Export Current Creature saves a creature whole (body, chemistry, mind, words, friends and foes, temperament, life story, photos) to a Zeetures export file and takes it out of the world; File > Import Creature brings it back as it was, here or in another world; the cave fungus is no longer an endless meal (only a whole one feeds, and a bite leaves it bitten for a minute); foods smell of their own eating script only."),
    ("0.42.0", "bc91ce9c",
     "Three new choices in Preferences > Creatures: babies say their first words (a baby that has learned the word for what it wants says it); words come out a little wrong while being learned (\"han-nah-do,\" then \"wetht\" or \"hanb,\" then right); and creatures' heads follow the hand, angling up and down, as in Creatures 2. The first two are off unless ticked."),
    ("0.43.0", "44aac64a",
     "Lightning strikes creatures: a jolt of pain, as Creatures 2 meant but never managed; with Lightning has strange effects ticked (Preferences > World), a strike may now and then change a creature, give it a gift, or more, for you to discover; the bamboo lift east of the big hut is drawn in front of the tube's glass; every world has a fruit-bearing kelp clump on the sea floor."),
    ("0.43.1", "2c9f888c",
     "Two choices now on from the start, unless you untick them: words come out a little wrong while being learned (Preferences > Creatures), and lightning has strange effects (Preferences > World)."),
    ("0.43.2", "9ce48cb0",
     "The brain is now an organ that needs feeding: it takes a little of a creature's energy, never so much that it starves one, and a creature short of food grows dazed (slower to learn, less sure, slow on its feet) until fed; lamp-lit places, the incubator's cave among them, keep their light at night instead of going dark under the night sky."),
    ("0.44.0", "d4d2998a",
     "Each creature's brain now grows, holds up, and ages: it grows most while young, from conversation (talk with it, and let it answer), care, and sleep; a well-raised brain learns faster all its life. With age the signs show unless the brain kept busy (new words, places, friends) and the creature kept moving: slower walking, less sure choices, forgotten places, then words. Stress that soon passes makes the young hardier; stress that goes on does harm. See Help, How the brain grows."),
    ("0.44.1", "5b3d2f81",
     "Lamp-lit places across Albia get the light their pictures show, and keep it at night: lamp caves, the lab, the garden domes, the glowing lava, and the cave over the walkway east of the incubator's lift, among 40 rooms."),
    ("0.44.2", "aef1bccc",
     "Fixes: a save that fails part way is reported instead of ending the game; creatures no longer get stuck past the world's west edge; speech too long for the widest bubble is shortened instead of not shown; in Vietnamese (and any language whose words share a first syllable), saying a longer word is no longer also heard as the shorter one, so \"buồn ngủ\" (sleepy) is not also \"buồn\" (sad)."),    ("0.45.0", "29a18a90",
     "Grendels and ettins each have a role: bulbous grendels prowl by night and take eggs to their lair, Boney grendels roam in packs, scavenge and steal food, and ettins hoard gadgets, carry eggs to the incubator and food to the hungry; norns that fall ill near a grendel learn to keep away. Grendels and ettins breed while a mate of their kind lives, Preferences sets how many the game hatches, and they now come before norns' eggs at the population limit. C1 grendels arrive: RudeDog's C1-in-C2 Grendel, fetched as a third breed pack (its female's body data mended), on a genome made from your own game's grendel: gluttons and thieves, deaf to the hand, fearless loners that keep ettins' company, clean of germs, and mostly barren, now and then laying a lone egg. Things fall, bounce and sink as in Creatures 2; illness can harm organs (an option); worlds played in Creatures 2 open with their creatures, words and families; a census of hatchings, eggs and deaths; children talk themselves through what they do; things are no longer carried below the feet."),
    ("0.45.1", "13dfed06",
     "Grendels and ettins now shrink a little in old age, as norns do: senile ones are about seven-eighths of their grown size."),
    ("0.45.2", "e6f437f6",
     "The C1 grendels have a name: grouchy grendels."),
    ("0.46.0", "7b9358fa",
     "Every world keeps its own preferences, layout included: a new world starts with the defaults, and worlds from before keep the settings they had. A new tick box in Preferences, World, \"Grendel and ettin personalities,\" on unless you untick it: unticked, grendels and ettins are as the games made them, and C1 grendels hatch with Creatures 1's own grendel genome (from your Creatures 1, when it is installed beside Creatures 2) in a Creatures 2 body."),
    ("0.46.1", "cafd4863",
     "Help has a topic of its own for the grendel and ettin personalities: what each kind does, how they breed, and what changes when they are switched off."),
    ("0.47.0", "ab9119c1",
     "Kai, Scorpio, Goat and Midsummer Norns are fetched with the other recommended breed packs (a breed whose slot is taken goes to the first two letters of its name: Kai to ka, Goat to go). File, World Picker: open, password-protect, unprotect or delete your worlds (to the Recycle Bin or Trash). The game's grendels and ettins now hatch in male and female pairs, and no more while as many live as you set: the egg machine no longer turns ettin eggs into an extra grendel. The export message wraps instead of running across the screen."),
    ("0.47.1", "80b0b6db",
     "A Frankenstein's creature is likelier to rise while one of the other sex lives. The World Picker grows downward to show its questions, and sits below Save World As in the File menu. Creatures are drawn 15 times a second unless you choose otherwise (File, Preferences, Display)."),
    ("0.47.2", "9981b60f",
     "Ants' nests stay on the ground: they no longer bounce in place or hop away into the sky, and a nest already stranded up there falls back down when the world opens. Every breed's babies and young are drawn with the proportions of Creatures 2's own norns against their grown-up pictures, so the Kai Norns' babies get their big heads."),
    ("0.47.3", "89efec51",
     "Zooming in or out while following a creature keeps following it, centred at the new zoom."),
    ("0.47.4", "c5a5e6f4",
     "The toy gun is held by its grip, whichever way it faces and while it fires, by the hand and by creatures; before, it jumped about in the hand as it animated."),
    ("0.48.0", "8a296ee2",
     "The Metamorph Device now lays an egg at the gene lab's chute, where the gene splicer's eggs come out, and it hatches as the other sex. In the Owner's Kit family tree, a creature changed by the device shows its former self as its one parent, and a creature from the gene splicer shows the two it was spliced from; both are kept with the world, even if you save before the egg hatches. Anything held, by the hand or a creature, stays at its grip when it turns: the toy gun no longer jumps about in the hand."),
    ("0.48.1", "067b0e8d",
     "The Creatures menu describes each creature in lower case: \"Norn 0003 (female norn).\""),
    ("0.49.0", "57711f5c",
     "New weather, Zeetures' own: about once a day the season chooses clear skies, light showers, showers, a thunderstorm (in summer sometimes with hail), torrential rain, fog, snow in winter, a heatwave in summer, or a wind storm. It has its own clouds over the whole sky, thinner and paler the milder the weather; rain, hail and snow that fall through open air and stay off whatever has a roof, bridge or platform above it; snow that lies and a cold white haze; drifting fog; blowing dust and leaves; and lightning that strikes from the clouds with a flash, and touches creatures as before. It is on unless you untick Zeetures weather (File, Preferences, World), which brings back Creatures 2's own weather; Weather now, there, chooses the weather at once."),
    ("0.49.1", "a00b0f2e",
     "Weather: no more straight line drifting across the clouds; wind storms, thunderstorms, and torrential rain blow over in about 5 to 15 minutes, so one dust storm no longer lasts the whole evening; a wind storm under the long rope bridge blows only above the bridge, not through the valley below; the snow's white haze there is even, with no seams; rain lands on the volcano walkway's floor and stays off its underside; a heatwave makes the air shimmer over open ground, with speech bubbles held steady; and the falling and drifting dots stay in step with one another instead of flickering. Typing works in Kits moved to their own windows, such as the name box of Save As in Preferences."),
    ("0.49.2", "309bc439",
     "In snow, the cold white haze fills the valley under the long rope bridge down to its floor, from the big waterfall to the incubator's wall; beside the waterfall and around the rocks behind the small waterfall it used to stop high up."),
    ("0.50.0", "107d7f7f",
     "The stone temple has a top floor: the lift goes up onto the long slab across its front, under a desert-worn pulley on a swan-neck bracket, and the horned statue beside it calls the lift with the amber gem in its brow; creatures walk behind the temple's west column. The great bell swings and rings: pull its rope, or tap it, higher up for higher notes, and it has its secrets for the curious (and the weather). Temperament now shapes how a creature learns: the curious pick up new words and places faster, the reactive learn danger fast and let a fear go slowly, the sociable learn from others, and so on, each with its own strengths; the Temperament tab says how, and is half as tall. The status bar shows the weather, named on hover. Weather: the snow haze is even at the world's edge, covers the volcano's rims and stops at the crater's walkway; rain, snow and dust are already falling when you get somewhere; fog drifts sideways through the open air; and dust and fog stay above the ground. With the experimental language system, creatures learn names for particular things (\"cheese,\" \"tomato\"), the young first, and still know what kind of thing each is."),
    ("0.51.0", "e4586412",
     "The weather now touches creatures: out in the rain or in water they get soaked, drawn darker and feeling the cold until they dry off somewhere sheltered; in rain, hail or snow they look for a roof; snow chills the open air and sends them huddling together; a heatwave makes them thirsty and slow; hail stings; thunder frightens them, the nervous most; walking into a wind storm is slow going; and fog halves how far they see. Torrential rain brings flash floods to the desert's dips, where creatures wade and eggs float, leaving mud that feeds the soil, and the desert blooms afterwards. A rainbow may follow the rain in daylight; puddles gather; frost whitens plants and the ivy on the bridges' railings; small pools ice over; in a long snow the seas freeze hard enough to walk across, the boats stay moored until the thaw, and anyone left on the ice is set ashore; and wind storms blow light things about. The temple bell swings alone, without the stone or sky behind it, and its slab is a floor right out to the west column's cap. No dust or fog in the open column east of the long rope bridge, and tooltips wrap their words."),
    ("0.52.0", "6983de4d",
     "Torrential rain floods underground too, a couple of minutes into the downpour as the run-off seeps down: the cave floor by the old machine under the volcano, and the bottom of the world, where the lake by the old wreck turns brackish, rises over its banks, and spills west past the treasure and the throne room into the potion room, right up to the tunnel to the volcano. The water fills slowly, drains slowly, and leaves mud behind, with a scum of silt on the lake."),
    ("0.53.0", "00eec49c",
     "Toys and food that end up in the stream under the waterwheel ride it round and out onto the ledge at the wheel's top, as creatures do, instead of being put back in the cave (a toy dog that walks by itself no longer goes round and round). Creatures under the temple's west end walk on the sand bank, not inside it, and no longer get stuck by the column. Floods sit behind the rock in front of them, fill the underground pockets right to their edges, run flush down the desert dune's bank, and leave joined, uneven mud. In the Owner's Kit family tree the writing stays sharp at every zoom, in pixel fonts; Ctrl and the wheel zoom in finer steps, and the wheel or two fingers move the tree in any direction."),
    ("0.53.1", "3b24f11d",
     "The engine's name is written openC2e wherever you read it, and in About the list of its developers starts closed. Nothing grows on the stone temple's top any more, and the desert bloom no longer plants there. The temple bell's skirt swings whole: a small dark piece at its lower left no longer stays behind."),
    ("0.54.0", "23c9dac4",
     "The cage lift above the potion room now goes on down through the wine cellar to the potion room's floor, with its own caller there, so creatures can ride down to it and back; its cables run all the way down to a weight under where it stands, and the mixing machine has moved aside to make room."),
    ("0.54.1", "cf3e8f7e",
     "At the stone temple's west end, creatures coming off the long rope bridge now walk up the face of the sand bank to the column's foot and on to the lift, rather than along its top edge."),
    ("0.55.0", "3dd392c3",
     "You can zoom out to 25% now and see nearly the whole world at once (the Zoom list, Ctrl and the wheel, a pinch, or the View menu)."),
    ("0.55.1", "ccde3b59",
     "The clouds no longer jump when the view crosses the world's east-west seam (most noticeable zoomed out, scrolling back and forth); they drift with the wind as before."),
    ("0.55.2", "589f6004",
     "An angry Brown Mouse male facing you no longer has a dark box round his head."),
    ("0.55.3", "703926f7",
     "Creatures standing on the temple ledge are now drawn in front of the amber gem that calls the lift, as they are in front of the sculpture it sits in."),
    ("0.55.4", "12075b77",
     "The Observation Kit keeps a steady width instead of jumping wider and narrower as creatures' doings change, and no longer grows in a window of its own. On Windows, a crash now leaves a report, zeetures-crash.dmp, beside the log: please send it with the log. The Help's export link opens the right page."),
    ("0.56.0", "c69a3096",
     "The Health Kit has an Analyse page: choose any object in the world, or pick one up, to see what eating, pushing, pulling, or hitting it gives a creature. The Doctor's medicines and the Breeder's Kit's aphrodisiacs show the same before you add them. A new Chemicals help topic says what every chemical does, and the chemicals some breed packs use now show their names. On Windows, a crash with kits in their own windows is fixed."),
    ("0.56.1", "771b9502",
     "0.56.0 for Windows: its Windows downloads did not build, so this brings the Analyse page, the Chemicals help, and the fix for the crash with kits in their own windows to Windows too."),
    ("0.57.0", "6fba4e1d",
     "The Owner's Kit's photos now show just the creature on its background unless you tick what else to include: objects, other creatures, speech bubbles, and thought bubbles, with the picture framed to fit a bubble in. In the Observation Kit's Details list, Go now comes first in each row."),
    ("0.57.1", "3572e686",
     "Each world remembers which boxes you ticked for the Owner's Kit's photos."),
    ("0.58.0", "6843992f",
     "Kit pages moved to the kits they belong in: Breeds to the Hatchery, the world's counts to Chronicles, "
     "Mood under Feelings, one Places page, and the mind genes to a Genes page in the Mind Kit. Analyse moves "
     "to the Ecology Kit, opens from Census's kinds, and says which creatures need the object now; "
     "the Health Kit's Mind page is gone."),
    ("0.58.1", "355a3b96",
     "The Mind Kit's Feelings, Choosing, and Words pages are shorter: the Over time chart is half as tall, "
     "the choices sit closer together, and the Words page's lists of names are laid out in columns."),
    ("0.58.2", "c662831d",
     "A Weather frame rate choice in Preferences > Display: the rain, hail, snow, dust, and clouds can move "
     "every frame (as before) or in steps, 30, 20, 15, 12, or 10 times a second, closer to how the creatures move. "
     "Each world keeps its own choice."),
    ("0.59.0", "5999a7bd",
     "Changes from a player's stream. The Observation Kit lets you choose its columns (illness, weakest organ, drives, mood, "
     "and more) and tick which kinds to list, norns, grendels, and ettins, and each world remembers your choice. Following a "
     "creature moves the view only when it nears the edge (or keeps it centred, in Preferences), and the view waits while you "
     "carry the creature. An illness notice stays on the status bar while the creature is ill, and the pointer no longer "
     "vanishes when you drag a creature over a kit. The Science Kit lists every drive's Increase and Decrease together, leaves "
     "no chemical out of its group, and can sort A-Z; organs are named correctly, the health wording is plainer, and the help "
     "covers organs, immunity, and the ageing clock. Words take a few spaced hearings to learn, adolescents quickest; "
     "right-click a teaching computer to choose a word from a list; and the young are drawn to a teaching computer while it "
     "still teaches them. Coughs are spaced out and varied, Speech History shows each line as it is said, a star adds a "
     "favourite place, and the help has a Plants topic."),
    ("0.60.0", "6aac6361",
     "More changes from the stream. C1's cough syrup, fever drops, and painkiller join the Doctor shelf, and a medicine "
     "dispenser stands beside the incubator: a creature that pushes it gets the medicine that helps it most, and you can "
     "click a medicine's key to give that one. The Health Kit shows an illness card with what fights it, and \"?\" signs "
     "lead to the help on illness and chemicals. A familiar toy now calms a frightened creature, and the Owner's Kit shows "
     "how well it knows its toys. When a creature voices a need and you answer \"then\" with advice, it shows it "
     "understood, sounds glad when it is relieved, and forgets advice it never tried; its inborn nudges now survive a "
     "reload. Creatures no longer bite empty honey pots or fruit that is not ready. The Mind Kit's temperament bars read as "
     "plain questions. In the walkable tube, the backdrop trees and pieces sit behind creatures and the glass. The "
     "teaching computers' word list stays open, Ctrl+S saves the world and Ctrl+R says the last thing again, and an "
     "imported creature is no older than the time it has lived."),
    ("0.61.0", "912c1d89",
     "The C1 norns (Brown Mouse, White Haired Pixie, Horse, Purple Mountain, Forest, Ron) have new surprised and sleepy "
     "faces when they look at you, at every age and for both sexes, greyed in old age. They are built from your own copy "
     "of the game as it loads. The comfort test also passes on 32-bit Linux."),
    ("0.62.0", "82633404",
     "Creatures eat again: since 0.60.0 they saw most food as out of reach and went hungry. Drowning takes about three "
     "minutes, with suffocation rising all the while. Both frozen seas have ways on and off the ice. The C1 norns have "
     "new surprised and sleepy faces drawn small for babies and children, and the old show every new face, greyed with "
     "the whole body. Choose your own keys in Preferences, Space pauses, and the Syringe mixes and saves Custom "
     "mixtures, each chemical with its own colour. The Agent Injector can put new objects in the hand. Kits in their "
     "own windows no longer open under one another, the snow haze stays even at every zoom and fades away at its "
     "edges, the medicine cabinet needs no rest, and a favourite place can be moved by naming it again. A crash when "
     "talking to an ettin is guarded against. Thanks to Caitlin Koi, lead playtester."),
    ("0.62.1", "fe58a442",
     "Creatures no longer slip behind the medicine cabinet and other objects: the order things are drawn in could get "
     "muddled when something was carried or rode a lift, and is now put right before each picture is drawn. Thanks to "
     "Caitlin Koi for the report."),
    ("0.62.2", "0dcff36c",
     "Frozen seas thaw again. Since the snowbanks were added, a sea that froze over could stay frozen for good, out "
     "of sight once the frost had gone: creatures walked across open water and were held at the end of the east "
     "dock. A world saved like this thaws as soon as it is loaded."),
    ("0.62.3", "3aaad234",
     "The Health Kit no longer grows taller than the screen when the volcanic fruit is chosen on the Doctor shelf. "
     "What a medicine or aphrodisiac gives is now in a box that scrolls, so a kit in its own window is not moved off "
     "where it seemed to be or lost. Thanks to Caitlin Koi for the report."),
    ("0.62.4", "1474edb3",
     "Babies learn their words again. A creature turns to look at you when you speak to it, and every word typed "
     "after that was taken as the name of the hand; now what you name is taken to be what it was looking at a moment "
     "before. A baby's first eight words also come quicker, in about two or three hearings, before the usual pace "
     "sets in. The bamboo lift beside the temple is drawn behind creatures walking past it, and still in front of "
     "those in the tunnel below. Thanks to Caitlin Koi for the reports."),
    ("0.63.0", "28bca5ae",
     "A tip of the day: a few seconds after a world opens, a short tip about something to try, a feature you may "
     "not have found, or a secret of the original game. Show me opens the kit page it is about, Tell me more opens "
     "its help, and Previous and Next go through all 72. Tips you have seen wait until you have seen the rest, and "
     "tips about new features come first after an update. Untick Show a tip when Zeetures starts, in the tip or in "
     "File > Preferences > Display, to stop them; Help > Tip of the Day shows one whenever you like."),
    ("0.63.1", "ab4bf8bf",
     "Every lift is drawn behind the creatures walking past it. Three bamboo lifts were drawn in front: the one beside "
     "the temple, the one by the huts, and the one east of the big hut. Each now stays in front only at the one stop "
     "that needs it, the waterfall tunnel or the glass tube's walkway. The big hut on the tube's walkway is drawn "
     "behind creatures too, so those walking past it are no longer hidden in its bamboo."),
    ("0.63.2", "e7f25265",
     "Rain no longer falls in a thin strip past the east end of the long rope bridge, down the rock face and into "
     "the pool: a narrow gap between two parts of the map let it through. The snow haze in the valley under the "
     "bridge now fades softly where the open air ends, into the rock face on the east and the cave mouth on the "
     "west, along a wavy edge instead of stopping in a straight line."),
    ("0.63.3", "4c958b71",
     "The tip of the day's text runs the full width of its window, so there is no empty space above the Previous "
     "and Next buttons."),
    ("0.63.4", "b83b5a28",
     "Talking to creatures no longer turns them all round to look at the hand. A creature looks at the hand when "
     "you say its name, or, once it knows the words, \"look\" with nothing near the hand or \"look hand\"; "
     "otherwise it keeps looking at what it was looking at, so teaching it the name of a thing is easier and it no "
     "longer takes new words to mean the hand. Babies still turn to the hand when spoken to, unless the hand is "
     "holding or pointing at something. \"Hello there\" no longer teaches the toy under the hand that it is "
     "called \"there.\""),
    ("0.64.0", "4bdb4a24",
     "Something stirs beneath the swamp, for the curious to find. Saying \"yes\" to a creature makes it giggle and "
     "\"no\" makes it yelp, as praise and blame, and a newborn bonds with the hand that first talks to it; babies wait "
     "until they know a verb before saying \"me.\" Creatures keep watching what they are busy with, and a tickle or "
     "slap no longer turns them round to the hand. You can pick up and drop objects and creatures while the game is "
     "paused, and objects without a category are named when you point at them. The Observation Kit has an Ailment "
     "column showing starvation, dehydration and drowning, and immunity to an illness lasts longer each time it is "
     "beaten. The world's fruit bushes are back wherever they were missing, including the three in the volcano, and "
     "they no longer spread; toadstools no longer pile up endless caps; pear plants no longer grow under water; the "
     "doghouse stands clear of its bush; and in the stone arcade below the incubator the cheese machine and punching "
     "bag have swapped places, with the memorial stone under the triangle. Reloading no longer ages creatures, the "
     "Graveyard Kit can filter by kind and open a dead creature's family, custom mixtures hold 255 cc in all, clicks "
     "go to what is drawn under the pointer, and kit windows show curly quotes, dashes and the ellipsis. Thanks to "
     "Caitlin Koi for the reports."),
    ("0.65.0", "86cc83cd",
     "Three new plants grow in places of their own and reseed themselves there: the Terrarium Bell-Gourd in the "
     "biodomes, the Stone-Speckled Plum by the grey rock with the stone head, and the Pearl-Drop Sea-Willow in the "
     "willow garden in the glass sphere. Each keeps a fruit hanging on either side, and its fallen fruit can root a new "
     "plant nearby. Seeds and flowering plants that used to give a creature nothing now feed it: the trumpet flower's, "
     "cactus's and spiky plant's seeds, and the trumpet flowers, spiky plants and teal pod plants themselves, which "
     "wither once eaten. New World now offers a single fresh world instead of two identical ones. And more stirs "
     "beneath the swamp, for those who have already found it."),
    ("0.65.1", "c9625ee2",
     "The hand puts anything down anywhere: it no longer refuses to let go in the lift shafts, over rock, or "
     "anywhere else, and what it lets go of is set down where it fits. And what lies beneath the swamp is a little "
     "kinder: nothing that wanders off the edge down there is left stranded."),
    ("0.65.2", "c04c6f20",
     "The last of what lies beneath the swamp is in place: still water where there was none, and birdsong for those "
     "who listen."),
    ("0.65.3", "82cf5468",
     "Lifts are quick now: they speed up as they leave and slow gently into each stop. Cheese no longer piles up by "
     "the incubator with every load, the medicine cabinet stands behind the other objects, and what lies beneath "
     "the swamp answers the hand."),
    ("0.65.4", "9c3a2a21",
     "The mushroom patch by the incubator can be picked up and moved by the hand, and only by the hand: creatures "
     "still eat from it but can't carry it off."),
    ("0.65.5", "a11d230d",
     "Babies of every breed walk as well to the left as to the right: some young creatures' legs came out "
     "uneven, and many gaits stepped backwards before moving on. The Mind Kit and the Owner's Kit's Relationships "
     "tab are smaller and tidier, and the Choosing tab says plainly why each choice ended. A new preference lets the "
     "hand move every stationary object. Callers stand behind creatures, lifts sound as they come and go, mushroom "
     "patches lost from older worlds grow back, \"pheromone\" is spelt right, the toolbar's Web button opens "
     "Zeetures's own page, and Creature's View and Halo can have keys of their own. And there is more to see "
     "beneath the swamp, for those who have already found it."),
    ("0.66.0", "2c35df3a",
     "A sauna where cold creatures warm up in the steam, staying longer the colder they came in. Ctrl+Z and Ctrl+Y "
     "undo and redo the hand's moves of objects, and a small toolbar on a moved object raises or lowers it, locks it "
     "in place or lets it fall. The snow haze fades into the valley's cliffs instead of ending in straight edges, and "
     "fine patterns no longer shimmer while the view moves at 150% scaling. Pear plants stay out of the glass tube's "
     "sand, the Feelings tab is smaller, and the kits' maps have a checkbox under them."),
    ("0.66.1", "f2377e48",
     "The sauna's lift moves at a brisk pace, its base sits behind the platform and creatures ride it standing on "
     "the deck. The walkway valves spin smoothly and steam puffs from all round the sphere while the sauna runs. "
     "Stray death caps rot away after a while, and a cap that stops past the end of a dock sinks."),
    ("0.66.2", "fe42e843",
     "Creatures answer to names with hyphens, full stops or apostrophes in them, such as R2-D2 or O'Neil, and the "
     "help explains which names cause trouble when you speak: a single letter, or a name that is also one of the "
     "creatures' words, such as Food. And the night light along the rock beneath the swamp is smoother, for those "
     "who have found it."),
    ("0.67.0", "45fa1c6a",
     "Creatures dream. Each remembers the day's strongest moments (a word learned, a meal that went well, a "
     "tickle or a slap, a new friend, a bad fall) and, after a minute or so of deep sleep, dreams of them in a "
     "pale, drifting bubble. Dreaming settles the day's words, so a creature woken early keeps only some, and "
     "a dream of something that went well fixes the lesson. A creature that goes to sleep badly stressed has "
     "nightmares in a dark, shaking bubble, and may wake with a start; a tickle, a kindness, or a friend close "
     "by soothes it. The Mind Kit shows what each creature dreamt of, and Help explains it under Sleep and rest. "
     "And the sauna lift's base stays hidden under its platform until the platform rises."),
    ("0.68.0", "73f46895",
     "Old Albia sits 100 px lower, with new earth between the two maps, and the way down from the swamp is "
     "drawn in fuller bamboo, with a third brace, lashed joints and a deeper shaft. Creatures can ring the "
     "temple bell: its rope is a toy, the bell rests after a ring, and at dawn it calls creatures up. Fixes: "
     "creatures no longer bob at the end of the temple top or of the island's upper cave, the C1 boat no "
     "longer takes a creature straight back aboard after letting it out, approaches turn toward their "
     "target, kit windows come to the front on Windows, and creatures are they, not it."),
    ("0.69.0", "7e5126ee",
     "The sauna takes up to three creatures at once, though it feels crowded when shared, and creatures "
     "warmed up in it together grow fonder of each other: the colder they were, the more, while one they fear "
     "only frightens them more. The tree's two big roots now carry on down through the earth above Old Albia "
     "instead of stopping flat, and the vines on the way down reach the treehouse deck again."),
    ("0.70.0", "0495ef32",
     "Teaching the hand's name works again: \"look hand,\" or \"look\" and a name of your own, turns a "
     "creature to the hand even before they know the word, and holds their eyes there for about twelve "
     "seconds, instead of turning them to a toy nearby or naming the thing behind them. Wave the hand back "
     "and forth by a creature's head for about three seconds to get their attention: they keep watching the "
     "hand until told to look at something else or the hand moves away, though hunger or sleep still wins. "
     "Wave around a group and your next words are meant for all of them, so \"left\" sends the more obedient "
     "off together."),
    ("0.70.1", "74140411",
     "Waving now works as the playtester who asked for it described: within about 50 pixels of a creature's "
     "head for two and a half seconds, it holds only their eyes, so they carry on walking, eating or playing "
     "with their head turned to the hand, and your words to them are about the hand. It ends when you say "
     "\"look\" with the hand on something else or name a thing they know, when they fall asleep, or when the "
     "hand and they are out of earshot; an order no longer ends it. Preferences > Creatures can have heads "
     "follow the hand always, only when the creature is looking at it, or never. The Windows build works again."),
    ("0.70.2", "343b4650",
     "Only a norn of one of Creatures 1's breeds (Brown Mouse, White Haired Pixie, Horse, Santa, Purple "
     "Mountain, Forest or Ron), or one descended from one, can open the way down to Old Albia now. A "
     "descendant counts even if it looks nothing like its C1 ancestor. Other norns, grendels, ettins and the "
     "hand cannot open it; Preferences still can."),
    ("0.70.3", "1e46cc9e",
     "Waving the hand by a creature's head now holds its attention on the hand, over everything else, as the "
     "playtester who asked for it meant: the creature's view shows \"Looking at the hand,\" so the words you say "
     "go with what you see. Whatever it would do with a thing it does with the hand; walking and resting go on. "
     "It ends as before: \"look\" with the hand on something else or at a thing it knows, sleep, or the hand and "
     "it out of earshot. Waving now reaches about 100 pixels from the head (was 50)."),
    ("0.71.0", "5a9de769",
     "Curiosity: a bored creature is now drawn to rooms it knows of on other floors and to lifts it has never "
     "ridden, takes the ride that lands nearest where it is going, and keeps to one goal. A first visit to a "
     "room, or a first sight of a kind of thing, eases boredom. In test worlds norns went down to Old Albia "
     "about two and a half times as often. Creatures also learn a lift ride by watching another take it. Old "
     "Albia gains fourteen objects by the Creatures 1 community, from the Eem Foo archive, credited to their "
     "makers: a joke book, a saxophone, a punchbag, a cheese tray, underground mushrooms, water pumps, a pear "
     "tree, potatoes, a fern, hunny carrots, colorful mushrooms, bats, ornamental fish, and goldfish. Old "
     "Albia's submarine, cart, and rafts set riders down clear of them. C2's dinghy no longer sinks below the "
     "sea. On frozen seas, creatures can walk off the ice onto every dock. The snow haze no longer flickers "
     "gray while the view scrolls. The hand presses when a click only selects a creature."),
    ("0.72.0", "ae3f0c8a",
     "Playtester fixes and requests. The Science Kit no longer crashes when you choose a game mixture after one "
     "of your own over the 255 cc cap, and the Syringe's chemical lists have a search box. The Ecology Kit's "
     "Analyse page names every plant, weed, and berry and lists what comes from each; Old Albia's death cap "
     "gives glycotoxin again, and nuts now feed the creature that eats them. Honey pots set under a beehive "
     "show full again. With \"Make all stationary objects movable\" on, moved machines keep their pieces, "
     "stand on the floor instead of hovering, and go back exactly where they stood; Old Albia's stove and "
     "shower stay put as scenery. Old Albia's carrots and potatoes stay in the ground. A creature waved at "
     "while the hand holds something looks at that thing. A click that selects a creature no longer tickles or "
     "slaps it (Preferences, on by default). \"Open this world at launch\" now takes effect. Speech History "
     "lists only what you said, each line once. Adding an object no longer moves the view. Menus and popups "
     "open over kits in their own windows. The word list no longer flashes copies of the verb computer. The domed lab's lift caller now stands left of the lift."),
    ("0.73.0", "afe1ecbf",
     "Playtester fixes. Frogs no longer flash \"obs0\" in the middle of the screen, a check left in by the "
     "frog's makers. The Halloween pack's pumpkin pies, jack-o'-lanterns, skeletons, and devilish critters "
     "appear once each instead of multiplying without end and holding the view, and a world they filled "
     "calms down at its next load. The cage swing can be taken out of the world. Objects put into the hand "
     "from the Agent Injector are set down on the floor when let go instead of hanging in the air. Added "
     "without \"Into the hand,\" the view goes to the new object; one with a place of its own says so. "
     "Green thumb makes nearby plants grow twice as fast. Weather moves at 30 frames a second and smooth "
     "scrolling is on unless a world chose otherwise."),
    ("0.74.0", "6fb3645a",
     "The Cryolab, in the domed lab. It unlocks after 25 two-creature splices or a world's first "
     "Frankenstein's creature. Its cryo cabinet freezes a creature of any age on a slow clock, and the "
     "Cryolab window plans changes made at the thaw: lightning's effects and gifts for a chosen time, and "
     "twelve recipes (Predator aura, Calming presence, Mood contagion, Mimicry, Seasonal habits, Wanderer, "
     "Thrall scent, Imprinting, Healer, Guardian, Hivemind, and Assimilation). The Health Kit shows the time "
     "left on each, the Chronicles record them, and the Help explains it all. Lightning's Healer gift is now "
     "Healing touch. Playtester fixes: the flying saucer beams up its creature and the puffer fish carries a "
     "drowning one up smoothly; the lab lift carries everyone waiting, as other lifts do. Shift or Alt with "
     "the mouse wheel scrolls sideways, and Preferences > Keys sets what the wheel does. \"Creatures' heads "
     "follow the hand\" is a dropdown."),
    ("0.74.1", "cd122db6",
     "Fixes. A creature frozen in the cryo cabinet shows nothing outside it, and nothing moves it until it is "
     "let out (the lab lift had carried one off). The Cryolab window is only as wide as its page, its text "
     "wrapping, and a newly frozen creature no longer sees the last one's planned changes. Spliced eggs come "
     "out from behind the gene lab's dispenser. The big hut's roof by the tube is in front of creatures "
     "walking in the tube."),
    ("0.74.2", "154326a9",
     "Fixes. In winter, the docks by the frozen sea have short, steep ramps onto the ice, so creatures walk "
     "on the drawn ice instead of floating above it. The Cryolab window is a middle width: wide enough that "
     "the tall pages are not long columns, narrow enough to leave no empty band."),
    ("0.75.0", "40649b4c",
     "In the Cryolab, each choice's name now comes first and its list after it, the lists lined up and wide "
     "enough to show every choice whole, each starting with a capital. The Cryolab calls creatures they and "
     "them, as the rest of the game does. The Cryolab's snowflake has a toolbar of its own, Special, that can "
     "be moved apart from the kits."),
    ("0.76.0", "0349666e",
     "Creatures always learn to talk as children do: what was first an experimental choice is now the only "
     "way, and the old way of learning words is gone. Words mean what was in view when they were heard, talk "
     "grows with the words known, and a colony settles on its own words. \"Words can be forgotten,\" "
     "\"Babies say their first words,\" and \"Words come out a little wrong while being learned\" stay in "
     "Preferences. Creatures keep every word they already know."),
    ("0.76.1", "9b433f45",
     "Faster: a busy world takes about a sixth less time each tick, as creatures look about, the sky's tint "
     "at dawn and dusk, thought bubbles and the drawing order all do less work, with the same results. A new "
     "choice in File > Preferences > Creatures: \"Newborns have more vibrant colours.\" Ticked, as before, "
     "babies are drawn in richer colours until they grow into children; unticked, in their breed's own "
     "colours."),
    ("0.77.0", "4e75bbea",
     "Night lights: the glow bugs, the temple's braziers, the lab's flickering lamps, the volcano's flame jet, "
     "the teleporters as they beam, the jellyfish and the cave mushrooms give light after dark, and a creature "
     "left glowing by lightning lights the dark round them as they go. Doozers teach the names of things, as "
     "in Creatures 2, without the blank bubble that taught \"stay,\" and the Agent Injector has a Doozer that "
     "comes to the hand. Base worlds: File > Save as Base World keeps a world as it is to start new ones from; "
     "Preferences > Use for new worlds starts new worlds with your preferences, and your keys are the same in "
     "every world. Help > Report a Crash zips the crash file and logs for a report. From a playtester: the "
     "Creature's View's iris in the creature's own eye colour, illness, starving, dehydration and poisoning in "
     "the Life Story, a search box in Biochemistry, nouns apart from the other words in the Mind Kit, and the "
     "Doctor's medicine brought to the hand."),
    ("0.77.1", "f622d04e",
     "The night lights can be turned off: untick \"Lights after dark\" in File > Preferences > World, under "
     "Weather (on unless you untick it; each world keeps its own choice). The big teleporter by the incubator "
     "no longer flashes on and off after dark: it gives no light of its own. The small teleporters still light "
     "up while they beam someone away."),
    ("0.78.0", "82988a0c",
     "Immunity learns only from the body's own fight: antibodies given from outside protect and can end an "
     "illness, but fade faster and teach nothing, so lasting immunity grows with the share of antibody a "
     "creature made itself. Every Cryolab and lightning change now comes with a cost, and the Cryolab can pass "
     "changes down by chance, with carriers. Goldfish spawn in spring and their eggs hatch into goldfish; norn "
     "eggs can grow and hatch in water (File > Preferences > World, off unless you tick it). The water "
     "fountain is in the Agent Injector. Seed shooters for the Terrarium Bell-Gourd and the Pearl-Drop "
     "Sea-Willow, each with its own fruit on the label. Clouds hang higher (not in fog), and the rainbow is "
     "behind everything but the far sky. Fixes: a stuck jellyfish drifts again; a seed launcher saved mid-volley "
     "can be picked up again; creatures no longer fall from the sea into the glass tube, which has a hole for "
     "the Gelsemium's flowers; the dome lift's callers stand beside the lift; the chameleon is behind "
     "creatures; the temple lift's ropes are closer together; the potion lift's cables are in front of the "
     "machine's flask."),
    ("0.79.0", "75339664",
     "From a playtester's suggestions: the Agent Injector's Into the hand brings what you add into view, into "
     "the hand if it can be carried (objects with places of their own stay there and the view goes to them), "
     "and Remove one... takes out a single added object with a click. A death from organ failure says in the "
     "Life Story what wore the organ down (a chemical, no energy, or age). Creature's View eyes are shifted a "
     "little by pigment genes. File > Preferences can copy its settings to other worlds. The fresh world is "
     "Eden again, and is the name offered for a world made from it. The sauna is a machine; Help explains "
     "which word goes with which kind of object, and the Science Kit says what the echo chemicals are. Honey "
     "gives pleasure as well as food. Fixes: the cage swing's buttons work, the wasps' nest makes wasps, the "
     "Devilish Critter comes one at a time, falling objects no longer stick, yes-or-no boxes open in the "
     "middle of the game, an add-on's removal works even when its own script fails, and a script that moves "
     "the camera with nothing selected no longer crashes the game."),
    ("0.80.0", "2af7f1ed",
     "From a playtester's suggestions: preferences can be saved as a file, keys included, and loaded into any "
     "world (File > Preferences > Save to a file and Load from a file). Each world keeps its own keys again, "
     "and a new world starts with the keys you set most recently. New World chooses the preferences a world "
     "starts with: a base world's own, those kept for new worlds, the usual ones, or a file. Save as Base "
     "World fills in the base world you started from and can replace it. Creatures who are asleep or "
     "unconscious say nothing, and the unconscious hear nothing, so a teaching computer teaches them nothing."),
    ("0.81.0", "33f03fce",
     "Achievements: a hundred to earn, in ten kinds from care and breeding to rare happenings and the long "
     "haul, some of them secret until earned. The Achievements Kit (the medal at the head of the Special "
     "toolbar, or Tools > Achievements Kit; a window you can size) shows what this world has earned, when and "
     "by whom, and what you have earned in any world. Each one earned is a gold notice with a little chime. "
     "Old worlds are credited at once with what their records already show. Also: soil that holds steady "
     "(old worlds' worn-out ground recovers), plants that come back where they died out, teal pods and "
     "trumpet flowers that seed again; hatching eggs kept within the population limit; juicy cactus seeds, "
     "the Spikeocausius in the desert and its launcher on the tree deck; truer eye colours in Creature's "
     "View; \"Stay\" taught by the verb computer; the Shee statue known as \"Shee\"; the Doozer and water "
     "fountain built into every world; file dialogs in front of the game window."),
    ("0.81.1", "154b9686",
     "Fixes: the bubble the hand types in no longer vanishes part-way through a word (the rest of the line "
     "went into a new bubble); creatures can press the memorial stone again, for its comfort and its "
     "tablet; and when the Cryolab opens, the view goes to the cryo cabinet wherever it stands."),
    ("0.82.0", "3dd826d8",
     "Creatures swim: they float, paddle and dive, judge their breath, learn to swim by experience, "
     "watching and age, remember ways across water, and haul themselves out onto ledges and docks. "
     "Amphibians: Frog Norns and others who breathe water dry out on land over three days, faint when dry, "
     "and are saved by water, rain or puddles, and they hop out of the water. The west sea's airlock is "
     "pressed from either side instead of working by itself; the submarine no longer sweeps up swimmers; "
     "the west sea's current and jump pads are gone, and swimmers no longer bounce up through the west dock. "
     "Three new achievements; speech bubbles no longer carry a clear box through snow haze; a fix for a "
     "Windows crash in the sound thread and a weather hang."),
    ("0.82.1", "6e4d97ff",
     "Windows: 0.82.0 for Windows, which did not build (the Windows downloads stayed at 0.81.1)."),
    ("0.82.2", "b0c81787",
     "Amphibians find their way back to the water: a drying frog on a boardwalk or dock over water hops "
     "down into it instead of fainting on the planks, and frogs near the world's edge no longer walk away "
     "from water just across it."),
    ("0.83.0", "32137780",
     "MerNorns (Wafuru; genome by Lis Morris) are fetched with the other breed packs, and only the breeds are "
     "installed from the packs, not their objects (the Kai Norns' milk vendor is gone from the Agent Injector). "
     "MerNorns breathe in the sea, grow legs on land and their tail back in the water, and anything with a "
     "fish's tail, crossbreeds included, always swims and never walks the seabed. Creatures find their way back "
     "to the water over walks, drops and lifts, and keep to the lift they chose. Snow without any haze or tint: "
     "only falling and lying snow. Zeetures's own Flood Volcano (after Jay Dino's) in the Agent Injector, "
     "replacing the original wherever it is found. Creatures learn the name of a thing they are holding; "
     "suffocation falls fast once a creature can breathe; waving catches attention in two seconds; history "
     "search in the Chronicles Kit."),
    ("0.83.1", "330e738b",
     "Fixes. A creature growing into an age whose body data a breed pack left unreadable no longer crashes "
     "the game at every load (GitHub issue #2): another of the breed's files is used. A picture of the "
     "same name with too few frames no longer replaces a game sprite, which made a Hatchery egg one huge "
     "picture (GitHub issue #1). The Flood Volcano's airlock hatches open and shut with the hand, the dry "
     "airlocks lose their blue line, and swimmers at its east end float on the water and climb onto the "
     "balcony. Old COBs that end a script part way with ENDM, such as the multi-vendors, work, and EDIT puts "
     "the new object in the hand. Plague Bunni is credited as a playtester."),
    ("0.84.0", "d30b5c4f",
     "Plague Bunni's reports. Full creatures find food unpleasant and leave it for the hungry. Creatures "
     "learn which machines make food, the cheese machine among them, and go back to them when hungry; "
     "hungry creatures with nothing to eat try dispensers. The Flood Volcano's airlocks change over one "
     "at a time, never showing both doors open, and creatures get through them both ways. Creatures lost "
     "outside the rooms (stuck in the sky) are put back on a floor. The Observation Kit shows "
     "unconscious, and drowning only in the water. Norns walking the seabed no longer seem to pass "
     "through the glass tube's bubble. New achievements: Sea Legs, Ebb and Flow, and Help Yourself."),
    ("0.84.1", "874b288a",
     "Fixes. Creatures walking to a place stop when they get there instead of pacing back and forth "
     "past it, and a creature heading for food no longer turns back at every step between a "
     "remembered meal and a smell the other way. A drying amphibian's Suffocation reading holds "
     "steady instead of jumping about."),
    ("0.84.2", "4d3d3f80",
     "Fixes. The Flood Volcano is flooded the moment a world opens, so the creatures swimming in it "
     "stay where they were instead of dropping to its floor while its water appears. A creature's "
     "blue tint under water no longer blinks on and off as it walks the seabed or the water's edge."),
    ("0.85.0", "b3030bc8",
     "The Health Kit has a Body tab: a creature's walking pace and what changes it, how big they are "
     "against others of their kind and age, and the breeds their parts come from. A trait a creature "
     "carries without showing is now called recessive, and the new Skipped a Generation achievement is "
     "earned when a baby shows one that neither parent shows. The hand shows its praise and punish "
     "signs only over the selected creature, since a click on any other creature just selects it."),
    ("0.86.0", "2ab7751f",
     "Creatures inherit colour morphs (albino, leucistic, melanistic, erythristic, xanthic, piebald and "
     "speckled) through a new layer of genes, dominant or recessive, and the Cryolab's changes passed "
     "down are genes too: the player chooses dominant or recessive. Breeding can be switched off by kind "
     "(norns, grendels, ettins), and players can make their own names for new creatures, with their own "
     "name lists, generation, sex and parents. Sounds pan on the front speakers only, so surround setups "
     "no longer lose them, and Help has a Sound Report. The west sea's airlock has no lamps and opens to "
     "the hand, and a creature against the wall beside it keeps its underwater tint."),
    ("0.87.0", "11489d9a",
     "The speckled colour morph is now a jaguar print, kept off the face: dark rings open on one side "
     "round rust-brown middles, with a few solid spots between. How bold it is comes from a new gene, "
     "print depth: each copy of speckled or print depth makes it a step bolder, from faint to full, and "
     "the new Full Print achievement goes to a baby with all four. Creatures glowing from lightning are "
     "marked with violet branching lightning patterns on the body, never the face, instead of a pale "
     "wash that looked like albino."),
    ("0.87.1", "8ff1ef02",
     "Fixes 0.87.0 giving creatures colour genes at random as a world loaded: a gene a saved creature "
     "has no copies of now stays that way. Eggs grow and hatch in water unless Preferences > World says "
     "they wait for dry land, and the Health Kit's Colour section lists everything changing a "
     "creature's look, such as being soaked, scorched or greyed by age."),
    ("0.88.0", "9cba5287",
     "Amphibians drying out on land show it on a Dryness bar of their own in the Health Kit, and their "
     "Suffocation stays at nothing in water and on land; the Observation Kit's drying-out warning and "
     "the help follow it. The Owner's Kit's notes wrap a long word too (both reported by Caitlin)."),
    ("0.88.1", "03c66e38",
     "Fixes creatures under water flashing out of their underwater tint for a moment whenever they "
     "changed pose with smooth movement on (reported by Caitlin)."),
    ("0.89.0", "fd801cfd",
     "Creatures that swim or go under the water turn a light blue-green all over, fading as they dry, "
     "instead of being tinted only below the surface line."),
    ("0.90.0", "3a67f86c",
     "Caitlin and Bunni's batch: a Sound tab with volume sliders, a speed list, ages in days and hours, "
     "and family trees with every generation, siblings and mates; grendels and ettins breed; three new "
     "colours (axanthic, monochrome in inherited tones, and Starfreckle, rings of light that glow after "
     "dark); a Baby's Milk vendor for every baby, after Lis Morris's, and Kai Norn parents who stay near "
     "their young; the medicine cabinet, its medicines and the cryo cabinet redrawn, the cabinet moved "
     "to the arcade; a choice of where Zeetures keeps its data; and rooms an object changes kept with "
     "the world's save."),
    ("0.91.0", "18d3088c",
     "Nursing and voices: mothers nurse their babies and fathers nurse orphans, with a Rich milk gene and "
     "a Preferences box for each kind (Kai Norns, after Lis Morris and Wafuru, always nurse, their "
     "mothers broody from hatching); ettins speak a new tongue of their own, and grendels and ettins "
     "have their own cries for what they borrowed from norns, all made from scratch; suckling sounds for "
     "each kind; and young MerNorns' legs no longer drawn too big."),
    ("0.92.0", "609d9ffa",
     "Right-click to lock doors and airlocks, or to disable lifts, vehicles and teleporters; ask "
     "creatures how they feel (\"sleepy?\"); weather in photos; frog norns and grown MerNorns sleep "
     "under water, all from Caitlin's notes; and the Volcano Garden added beside the Flood Volcano or "
     "alone, with the right hatches, vents, bushes and lake, and removed cleanly. Moving Zeetures' "
     "folder on Windows no longer takes other games' folders out of My Games (found by Bunni)."),
    ("0.93.0", "42c13a83",
     "Creatures can fly, if you want them to: a gene their young inherit, without wings, with wings on "
     "the body, or with wings for arms (the badges' silhouettes after the Winged Emerald by Alien and "
     "the Duck Norns by Tafgana with Alien and Rhanee). Creatures are tinted by the colour genes they "
     "inherit, with a tick box to turn it off. And Borg Norns (Matthew Holmes, Kate Skinner, Timothy "
     "Judge, Bill Murray and Jeff Croops), if you import them, live by their genes with no COB: linked "
     "minds, assimilation, shields, mending and beaming. The Cryolab gains a Shield recipe, and "
     "Assimilation by a blow."),
    ("0.93.1", "7c28a519",
     "A new version is offered only once its download for your computer is there. Before, a release "
     "still missing it told installed copies that they could not update themselves."),
    ("0.94.0", "e8402728",
     "Babies inherit their parents' colour genes: until now every baby born in a world was given "
     "colours at random. Lop Ear Norns (Alex of Norns of the Round Table, after Wafuru's image) and "
     "El Dorado Norns (Quetzal) join the breeds fetched for you, and norn breeds are kept in norn "
     "slots. Kai babies go to milk when hungry, and their mothers stay near. Ettins are no longer "
     "distorted by a norn breed filed with them, things no longer get stuck at the top of the "
     "waterwheel, and the Observation Kit no longer grows ever wider (all found by Bunni). The bog "
     "lifts out creatures who fall in again."),
    ("0.95.0", "890813df",
     "Weather changes how creatures fly, without ever grounding them, and slow fliers with no wings "
     "or with wings for arms go upright. \"Fly\" and \"swim\" are words the verb computer teaches and "
     "creatures follow, and Preferences has \"Creatures can swim\" (on by default). Only version 8.3 of "
     "the Borg Norns works now: earlier ones are refused or switched off with a link to the latest, "
     "living Borgs are brought up to it, and their joints, sizes, and limbs are put right. Hivemind "
     "Ettins (Cuff Droppin, Christian Herwitz, and Carolyn Horn) live as queens and drones without "
     "their COB. The toolbar's buttons light up for what is on, and Baby's Milk stands lower."),
    ("0.95.1", "062da050",
     "Creatures' colour genes tint them the right way round: Hivemind Ettin queens are pink and "
     "Borg Norns green, and some other creatures' colours change too. The queens have forest green "
     "eyes, and their heads no longer come off their necks when they look up. In Old Albia the "
     "shower cools creatures instead of heating them, and dropped lemons no longer vanish behind "
     "plants and machines (both faults found by LibreCreatures, h4rm0n1c and anon569)."),
    ("0.95.2", "58d3684e",
     "The submarine no longer stops working with norns shut in its airlock when it is called just "
     "as it sets off, and an egg whose brain genes have mutated to an impossible size hatches "
     "instead of crashing the game (both reported by Bunni)."),
    ("0.95.3", "a2a77ff0",
     "Imported breeds have the right sizes at every life stage and joints that fit, tested with 164 "
     "breed packs from eem.foo: each part grows by the same percentages as in the breed it was drawn "
     "over, breeds drawn small on purpose stay small, and pictures or joints that were copied or "
     "resized wrongly are mended (the Devil, Mice, and \"from Hell\" norns and the Eryx Grendels "
     "among them). Version 8.3 of the Borg Norns is no longer mistaken for an earlier one and "
     "switched off; any that were come back by themselves."),
    ("0.95.4", "96bf85c0",
     "Worlds open sooner, and crowded ones ask less of the computer. Fixed: a crash when a call "
     "button's lift had been removed, creatures swimming above the painted water line in the pools "
     "by the incubator, and jaguar prints and lightning marks that belonged to another creature "
     "until theirs first got wet."),
    ("0.96.0", "97b75901",
     "Creatures can hop: little hops, frog leaps, kangaroo bounds, or a mix, for one creature or a "
     "whole breed, passed on to their young like flight (off until ticked in Preferences > World). "
     "A honeycomb cell floats over everyone who shares a hivemind, in the hive's own colour, so it "
     "can be seen to spread. Norns, grendels, and ettins can interbreed, in whichever pairs "
     "Preferences > World allows. The game opens on the monitor it was closed on. All four were "
     "requested by Bunni. \"Special Delivery\" can now be earned."),
    ("0.97.0", "3cfedc36",
     "The Breed Builder: a breed of your own, made inside the game. Step by step mixes the game's own "
     "breeds or takes a drawing of each part, then colours, temperament, size, life span, abilities, egg, "
     "and voice; Advanced opens every picture, joint, gene, and scent rule. Breeds can be tried in the "
     "world, installed, and exported as one zip. An example comes with it, the Emerald Test Norns, made "
     "from the player's own copy of the game. Imported breeds must have all their parts, and a later "
     "version of a breed takes the earlier one's place. Open and save windows start in the last folder "
     "used, breed eggs show in the world, a tail turns round with its creature, and the latest Borg Norns "
     "import over an earlier version again. Creatures 2 worlds saved while someone was speaking open, and "
     "a world that cannot be opened returns to the list of worlds instead of closing the game."),
    ("0.97.1", "9e12524f",
     "Fixed: Leopard Ettins fell unconscious for good soon after hatching (reported by Bunni). Any that "
     "had already fainted come round when their world is opened."),
    ("0.98.0", "3c18c094",
     "Faces for the Creatures 1 norns: happy, sad, angry, surprised, and sleepy, from the front and the side, "
     "at every age, with gray hair in old age. Every creature now looks surprised and sleepy when they are. "
     "Creatures and breeds can both hop and fly; breeds made to do so in the Breed Builder do in every world "
     "and show it in the Hatchery; new hopping badge colors; the Breeds page keeps its size."),
    ("0.99.0", "3819cad9",
     "Faces for the Grouchy grendels (the Creatures 1 grendels of RudeDog's C1-in-C2 Grendel pack): happy, "
     "sad, angry, and surprised from the side, both sexes, built from the player's own copy of the pack. "
     "New achievement: Resting Grouch Face."),
    ("0.99.1", "6619c1b3",
     "Old Grouchy grendels have gray hair, and are muted only in the last stage of life, as other creatures are. "
     "New achievement: Grumpy Old Grendel."),
    ("0.100.0", "d0179a3b",
     "Breeds with wings that open: in the Breed Builder a breed that flies on wings on its body can have a second "
     "body, shown only from take-off to landing, and those wings can beat, in up to four positions, as a "
     "butterfly's, a bird's, or a bee's. New achievements: Spread Your Wings and In a Flap."),
    ("0.101.0", "374adf97",
     "Creatures that breathe water now live in it: they swim at a depth of their own, explore, sleep on the seabed, "
     "and come ashore when they are hungry. New achievements: Sleeps with the Fishes, Catch of the Day, Full Fathom "
     "Five, In at the Deep End, and Making Waves."),
    ("0.101.1", "3b48715a",
     "Creatures no longer freeze at the very end of a floor over a drop."),
    ("0.102.0", "192d7be7",
     "The Breed Builder has a Main Screen button on every step and tab, and "
     "the breeds on its main screen scroll, sort, and show as large, medium, "
     "or small pictures, or as a list. A new achievement, Quite the "
     "Menagerie."),
    ("0.102.1", "2f3b71da",
     "The Breed Builder's main screen always fits its window: only your "
     "breeds scroll."),
    ("0.102.2", "8538ba0a",
     "In the Breed Builder, a breed no longer shows the drawings of the one "
     "opened before it; Ctrl+Z and Ctrl+Y undo and redo; its voices are "
     "heard with the game's sound off; and a new breed has no Rich milk "
     "unless it is chosen. Right-clicking in any text field offers Copy, "
     "Paste, Undo, and Redo."),
    ("0.103.0", "b824bcd1",
     "A breed's pictures saved as PNGs, for artists; the population limit "
     "holds grendels and ettins; fertility by species kept when a world is "
     "loaded; creatures told to look keep looking; Frog Norns hop by "
     "default."),
    ("0.104.0", "2dd39a4f",
     "A tutorial for the Breed Builder: eight short lessons, one step at a "
     "time, with a gold ring round what to press; the Builder's step pages "
     "fill the window."),
    ("0.105.0", "cb8ac472",
     "The Breed Builder's step by step takes drawings from the front and the "
     "back as well as the side, and saves any breed as a sheet or as PNGs to "
     "trace; breed slots of up to four letters, typed or chosen from a list; "
     "autosaves no longer stop the game; and busy worlds run more smoothly, "
     "with creatures looking about on several cores."),
    ("0.106.0", "c368173c",
     "Playtesters' bug reports: lifts, docks, doors, bees, toys, Old Albia's "
     "sea, and more than a dozen mends in the map; Record a Clip saves a few "
     "seconds of play as a GIF; inbreeding does harm, and it compounds; the "
     "Insemination page works from the male side too; the hand is on the "
     "Relationships page; and albino creatures are snow white."),
    ("0.107.0", "3397da29",
     "Creatures walk hand in hand; what a creature is born with is in their "
     "genes: inbreeding, temperament, and every grendel's and ettin's ways; "
     "the Health Kit says when inherited trouble hurts; and the Breed "
     "Builder has a control for all of it."),
    ("0.108.0", "cfe5f5cb",
     "The Breed Builder saves sprite sheets and brings them back in, and "
     "starts from any breed you have installed; a yo-yo that finds hidden "
     "floors; a bar for how two creatures feel about each other; lightning "
     "that lights up what is around it; air that shimmers over the "
     "volcano's lava; and many fixes."),
    ("0.109.0", "1ac1e600",
     "A hundred quirks: small ways each creature can differ, some from their "
     "family, some by chance, and some learned from life; a Popularity tab "
     "that ranks everyone by how they feel about you; hungry Kai babies who "
     "seek out milk; a rooms layer; tennis balls within reach at last; and "
     "fixes to the incubator, lifts, and locked objects. With thanks to the "
     "playtester late."),
    ("0.109.1", "01d29ba5",
     "Shorter tabs in Preferences, which scroll when they hold more than "
     "fits."),
    ("0.109.2", "e059c324",
     "Creatures heed the hand again: they weigh an order at once, and it "
     "counts for more. The Mind Kit's Choosing page shows what they were told "
     "and what came of it. Outdated statements in the Help corrected."),
    ("0.109.3", "319b33a4",
     "The Mind Kit's Choosing page says which scent a creature is following, "
     "and no longer says \"following a scent\" of creatures who are caring, "
     "sharing, or keeping away from one. Mistakes corrected in the windows, "
     "the tips, and the Help."),
    ("0.110.0", "3abefb1a",
     "Zeetures now speaks 25 languages: choose yours under File > Preferences "
     "> Display. No native speaker has checked the translations yet, so "
     "corrections are very welcome. The Mind Kit shows your tickles and slaps, "
     "and what each was for, and creatures now take a quick one to be for what "
     "they have just done. Voices are muffled under water, where talking costs "
     "a creature breath, and they learn to keep quiet. Once you have unlocked "
     "the Cryolab, it is active in your new worlds too (a box in Preferences "
     "turns that off). Choose a World can copy, protect, and delete worlds, "
     "with a big red warning before anything goes. Click an earned achievement "
     "to go to its creature. Fixed: creatures swimming out through the shut "
     "seabed airlock, creatures rescued from the gene splicer vanishing all "
     "the same, heads floating beside the bodies of mixed breeds, ant queens "
     "and other critters getting stuck on gently sloping ground, caterpillars "
     "hanging in the air, swimmers flashing upright as they turned, and "
     "sleepers sinking into the seabed. The bell tower is louder. Files from "
     "other people (breeds, COBs, creatures, and worlds) are checked far more "
     "strictly, so please update before you install any."),
    ("0.111.0", "91f5fee8",
     "Coats now do more than look good: most bring a mild gift, a drawback, "
     "or both. Albinos get sore in strong sun and learn to find shade, "
     "melanistic creatures shake off illness, speckled ones are hard for "
     "grendels to spot among plants, and more. It is all in their genes, "
     "nobody dies of their coat, and the Health Kit says when one is causing "
     "trouble (a box in Preferences > World turns it off). New: colour-blind "
     "colours and marks, in Preferences > Display, an idea from late. Also "
     "new: snow white patches on piebald creatures, five achievements, and a "
     "submarine that waits for the airlock's sea door to open."),
    ("0.112.0", "958dbed0",
     "Albia has never looked like this: snow settles on ledges, roofs, "
     "ropes, and branches, leaves turn in autumn, sunlight plays through the "
     "seas, lava and lamps glow, and zooming in is sharper (each has a box "
     "in Preferences > Display). Creatures have a richer social life, too. "
     "Friends crowd them less than strangers, they can take sides in a "
     "fight, and norns, grendels, and ettins who live together in peace may "
     "slowly grow fond of each other. They can also become superstitious: if "
     "food turns up just as one of them pushes a toy, they may decide that "
     "the toy did it, and others may copy them. The Mind Kit lists what they "
     "believe. Mates hold hands and share a heart, and every sign over "
     "creatures' heads can be turned off in Preferences. Also new: eight "
     "achievements, clips of up to two minutes, and the missing word for "
     "\"message\" in Spanish, German, and Italian. Thank you for the ideas on "
     "Discord that started much of this!"),
    ("0.113.0", "efecc49b",
     "There is a Bag of Holding on the toolbar now, bigger inside than out: "
     "carry any number of objects and eggs, duplicate them, pack them as "
     "sets, or send them to another of your worlds. Its Space view keeps "
     "each thing where you left it, with threads between things that are "
     "alike. Creatures dance: nine dances, to music, in the rain, for joy, "
     "when courting, or when you ask. Babies and children who play together "
     "become childhood friends for life. Ask a creature \"why sad?\" and they "
     "tell you. Drums and guitars wake sleepers, who may not thank you for "
     "it. Words creatures make up now give way to the ones you teach them, "
     "the Mind Kit has a button to make them forget one, and Preferences can "
     "turn made-up words off. Overall health is a true average of the whole "
     "body, so one lost organ no longer reads as 0%. Also: domes whose walls "
     "keep norns in, biodomes and ivy that stay green in autumn, a mended "
     "temple bell, and a guitar held the right way. Many of these ideas and "
     "reports came from late and Caitlin Koi on Discord: thank you both!"),
    ("0.114.0", "1ed07a45",
     "The Breed Builder takes parts from any creature now: give a norn an "
     "ettin's arms or a grendel's legs, paint every part its own colour, and "
     "add stars, lightning, spots, or stripes. Small arrows turn a creature "
     "to any side. Albia's climate changes over the years, through mild, "
     "warm, and cold ages, and creatures inherit how warm they like it; the "
     "Ecology Kit's new Generations page shows how each trait drifts. Crabs "
     "breed, and turn red in the sauna. Flytraps eat harmful bugs and grow "
     "from seed. Light ripples over the sea floor, more leaves turn in "
     "autumn, and snow settles on eggs, which wait for the thaw, and on "
     "drums, until somebody strikes one. A sneeze can be seen. The Bag of "
     "Holding can hoover up everything of a kind, the toolbar has a Previous "
     "Creature button, and sections of the kits fold away and stay folded. "
     "Also mended: a crash with the Breed Builder open, babies with heads "
     "too large, and swimmers lifted onto the ice when they had plenty of "
     "breath. Thanks to late, Hex, Plague Bunni, and Caitlin Koi for the "
     "ideas and reports."),
]

MONTHS = ["January", "February", "March", "April", "May", "June", "July",
          "August", "September", "October", "November", "December"]


def git(*args):
    return subprocess.run(["git", *args], check=True, capture_output=True, text=True).stdout


def commits():
    """Oldest first: (full hash, date, subject, body)."""
    out = git("log", "--reverse", "--date=short", "--format=%H%x1f%ad%x1f%B%x1e", f"{FORK_POINT}..HEAD")
    result = []
    for rec in out.split("\x1e"):
        rec = rec.strip("\n")
        if not rec:
            continue
        h, date, msg = rec.split("\x1f", 2)
        files = [f for f in git("show", "--format=", "--name-only", h).split("\n") if f]
        # (the changelog's own upkeep: the file, and a version's entry in
        # this script, committed together after the version bump; counting
        # that commit made the file it carries stale on every push)
        if files and all(f in (OUT, ".github/changelog.py") for f in files):
            continue
        lines = [l for l in msg.strip("\n").split("\n") if not l.startswith("Co-Authored-By:")]
        subject = lines[0].strip() if lines else "(no message)"
        body = "\n".join(lines[1:]).strip("\n")
        # (one word, the owner, 2027-01-01; older commits have it as two)
        subject, body = (re.sub(r"([Hh])ive[ -][Mm]ind", r"\1ivemind", t) for t in (subject, body))
        subject = subject.replace(" (a test, not for release yet)", "")  # (kept apart until the owner had tried them)
        # (the shaders began as a trial, and shipped in 0.112.0)
        if subject.startswith("Shader trial: "):
            subject = subject[len("Shader trial: "):].replace(" (off by default, not for release)", "")
            subject = subject[0].upper() + subject[1:]
        result.append((h, date, subject, body))
    return result


def escape_inline(s):
    # keep the text as written, without markdown or HTML reading it as
    # markup; `code spans` are left as they are
    parts = re.split(r"(`[^`]+`)", s)
    return "".join(p if p.startswith("`") and p.endswith("`") and len(p) > 1 else escape_plain(p) for p in parts)


def escape_plain(s):
    s = s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
    s = re.sub(r"(?<!\\)\*", r"\\*", s)
    s = re.sub(r"(?<![A-Za-z0-9])_", r"\\_", s)
    s = s.replace("[", "\\[").replace("]", "\\]")
    return s


def escape_body(body):
    out = []
    for line in body.split("\n"):
        if line.startswith("    ") or line.startswith("\t"):
            out.append(line)  # an indented code example: shown as code
            continue
        bullet = ""
        m = re.match(r"^(\s*)([-*] )", line)
        if m:
            bullet, line = m.group(1) + "- ", line[m.end():]
        e = escape_inline(line)
        if not bullet:
            e = re.sub(r"^(\s*)(#|\+ |\d+\. |=+$|-+$)", lambda m: m.group(1) + "\\" + m.group(2), e)
        out.append(bullet + e)
    return "\n".join(out)


def nice_date(d):
    y, m, dd = d.split("-")
    return f"{int(dd)} {MONTHS[int(m) - 1]} {y}"


def build():
    cs = commits()
    index = {h: i for i, (h, *_rest) in enumerate(cs)}
    groups = []  # (version, summary, [commits]) oldest first
    # each commit under the first version that has it: by what the version's
    # last commit contains, not by date (a branch merged later has older ones)
    filed = set()
    before = FORK_POINT
    for version, last, summary in VERSIONS:
        full = git("rev-parse", last).strip()
        if full not in index:
            sys.exit(f"changelog.py: {version}'s last commit {last} is not in {FORK_POINT}..HEAD")
        new = set(git("rev-list", full, "^" + before, "^" + FORK_POINT).split()) - filed
        groups.append((version, summary, [c for c in cs if c[0] in new]))
        filed |= new
        before = full
    rest = [c for c in cs if c[0] not in filed]
    if rest:
        groups.append(("Unreleased", "Changes since the last version.", rest))

    total = len(cs)
    w = []
    w.append("# Zeetures changelog\n")
    w.append(
        f"Every change Zeetures has made to [openc2e](https://github.com/openc2e/openc2e) since it was forked "
        f"from openc2e's commit [{FORK_POINT}](https://github.com/openc2e/openc2e/commit/{FORK_POINT}) "
        f"(7 October 2026): {total} commits, newest first, each with its full description. "
        "It is generated from the commit history by `.github/changelog.py`, so it lists everything, "
        "down to test aids and build fixes.\n")
    w.append(
        "Not listed here: the world additions (the scripts and art recipes run from the player's Additions "
        "folder, such as the walkways, airlocks, lifts and seasonal bushes), which are kept outside this "
        "repository for now. Commits that changed the engine for them are listed.\n")
    w.append("## Versions\n")
    for version, summary, group in reversed(groups):
        if not group:
            continue
        anchor = "unreleased" if version == "Unreleased" else "version-" + version.replace(".", "")
        days = f"{nice_date(group[0][1])}" if group[0][1] == group[-1][1] else \
            f"{nice_date(group[0][1])} to {nice_date(group[-1][1])}"
        w.append(f"- [{version}](#{anchor}): {len(group)} commits, {days}")
    w.append("")
    for version, summary, group in reversed(groups):
        if not group:
            continue
        title = "Unreleased" if version == "Unreleased" else f"Version {version}"
        w.append(f"## {title}\n")
        w.append(summary + "\n")
        days = OrderedDict()
        for c in reversed(group):
            days.setdefault(c[1], []).append(c)
        for day, items in days.items():
            w.append(f"### {nice_date(day)}\n")
            for h, _date, subject, body in items:
                w.append(f"#### {escape_inline(subject)}\n")
                w.append(f"[`{h[:8]}`]({REPO_URL}/commit/{h})\n")
                if body:
                    w.append(escape_body(body) + "\n")
    return "\n".join(w).rstrip("\n") + "\n"


def main():
    top = git("rev-parse", "--show-toplevel").strip()
    import os
    os.chdir(top)
    text = build()
    if "--write" in sys.argv:
        open(OUT, "w", newline="\n").write(text)
    elif "--check" in sys.argv:
        try:
            have = open(OUT).read()
        except FileNotFoundError:
            have = ""
        if have != text:
            print(f"{OUT} is out of date: run  python3 .github/changelog.py --write  and commit it.")
            sys.exit(1)
    else:
        sys.stdout.write(text)


if __name__ == "__main__":
    main()
