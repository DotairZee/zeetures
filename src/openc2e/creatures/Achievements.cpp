#include "Achievements.h"
#include "TestCreatures.h"

#include "Agent.h"
#include "AgentRef.h"
#include "Engine.h"
#include "Map.h"
#include "Room.h"
#include "PathResolver.h"
#include "Weather.h"
#include "World.h"
#include "creatures/CreatureAgent.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/Experiments.h"
#include "creatures/Kinds.h"
#include "creatures/Lightning.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/oldCreature.h"
#include "fileformats/genomeFile.h"
#include "historyManager.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <fmt/core.h>
#include <fstream>
#include <functional>
#include <sstream>

extern char** environ;

namespace Achievements {

// ---- the hundred ------------------------------------------------------------
// (player text: British spelling; the keys are ours and never change)

namespace {
using N = Needs;
const N NO = N::NONE, SL = N::STRANGE_LIGHTNING, PE = N::PERSONALITIES, ZW = N::ZEETURES_WEATHER;
} // namespace

const std::vector<Def>& table() {
	static const std::vector<Def> t = {
		// care and raising
		{"first_light", CARE, "First Light", "Hatch your first creature in this world.", "", false, NO, 1, 1},
		{"hand_to_mouth", CARE, "Hand to Mouth", "A creature eats food straight from your hand.", "", false, NO, 1, 1},
		{"good_norn", CARE, "Good Norn!", "Tickle creatures 25 times.", "", false, NO, 25, 1},
		{"firm_but_fair", CARE, "Firm but Fair", "Give a creature their first slap.", "", false, NO, 1, 1},
		{"square_meal", CARE, "Square Meal", "A starving or parched creature is fed and watered again.", "", false, NO, 1, 2},
		{"coming_round", CARE, "Coming Round", "A creature who fell unconscious comes round.", "", false, NO, 1, 2},
		{"on_the_mend", CARE, "On the Mend", "A creature gets over an illness.", "", false, NO, 1, 2},
		{"well_stocked", CARE, "Well Stocked", "Give cough syrup, fever drops, and a painkiller.", "", false, NO, 3, 2},
		{"heavy_going", CARE, "Heavy Going", "A creature is cleared of heavy metals.", "", false, NO, 1, 3},
		{"the_nursery", CARE, "The Nursery", "Ten babies alive at once.", "", false, NO, 1, 3},
		// (CreatureAI.cpp: a genome drive bond, KinSenses.h)
		{"brood_watch", CARE, "Close Beside", "A broody parent stays close beside their baby (a breed with a broodiness drive, such as the Kai Norns).", "", false, NO, 1, 2},
		// (additions/milk-vendor.cos, ACHV: the Baby's Milk vendor's bottles)
		{"bottle_fed", CARE, "Bottle-Fed", "A baby drinks milk from a bottle from the Baby's Milk vendor.", "", false, NO, 1, 1},
		// (Nursing.cpp: mothers and wet nurses nursing babies)
		{"first_feed", CARE, "First Feed", "A baby nurses for the first time.", "", false, NO, 1, 1},
		{"wet_nurse", CARE, "Wet Nurse", "A father nurses a baby whose mother is not around.", "", false, NO, 1, 2},
		// (HandHolding.cpp)
		{"follow_my_leader", CARE, "Follow My Leader", "One creature takes another by the hand.", "", false, NO, 1, 1},
		{"stay_a_while", CARE, "Stay a While", "Two mates stay hand in hand after their kiss.", "", false, NO, 1, 1},
		{"weaned", CARE, "Weaned", "A baby who nursed at least three times grows into a child.", "", false, NO, 1, 2},
		// breeding and genetics
		{"birds_and_bees", BREEDING, "The Birds and the Bees", "Two creatures conceive.", "", false, NO, 1, 1},
		{"second_generation", BREEDING, "Second Generation", "A baby hatches whose parents both hatched in this world.", "", false, NO, 1, 2},
		{"family_tree", BREEDING, "Family Tree", "A creature's line goes back five generations.", "", false, NO, 1, 3},
		{"dynasty", BREEDING, "Dynasty", "A creature's line goes back twenty generations.", "", false, NO, 1, 4},
		{"helping_hand", BREEDING, "Helping Hand", "Inseminate a female with the Breeder's Kit.", "", false, NO, 1, 2},
		{"encouragement", BREEDING, "A Little Encouragement", "Give a creature an aphrodisiac.", "", false, NO, 1, 1},
		{"gone_not_forgotten", BREEDING, "Gone but Not Forgotten", "A baby hatches whose father died before they were conceived.", "", false, NO, 1, 3},
		{"mixed_heritage", BREEDING, "Mixed Heritage", "A baby hatches whose parents were of different breeds.", "", false, NO, 1, 2},
		{"two_by_two", BREEDING, "Two by Two", "Lay a pair of eggs of one breed at once.", "", false, NO, 1, 1},
		{"making_waves", BREEDING, "Making Waves", "Two creatures conceive under water.", "", false, NO, 1, 2},
		// (two species' young: Interbreeding.h)
		{"star_crossed", BREEDING, "Star-Crossed", "A baby hatches whose parents were of two different species.", "", false, NO, 1, 2},
		{"melting_pot", BREEDING, "Melting Pot", "Babies hatch of all three pairings: norn and grendel, norn and ettin, and ettin and grendel.", "", false, NO, 3, 4},
		// (Nature.cpp: the ways of a kind are genes)
		{"runs_in_the_family", BREEDING, "It Runs in the Family", "A norn is born with a grendel's or an ettin's ways in their genes.", "", false, NO, 1, 3},
		{"two_into_one", BREEDING, "Two into One", "A baby hatches from two creatures spliced in the gene splicer.", "", false, NO, 1, 2},
		// (BreedTraits.cpp)
		{"first_of_their_line", BREEDING, "First of Their Line", "An egg of a breed made in the Breed Builder hatches.", "", false, NO, 1, 2},
		{"proud_parent", BREEDING, "Proud Parent", "One creature has ten children.", "", false, NO, 1, 3},
		// life stages and lifespan
		{"finding_feet", LIFE, "Finding Their Feet", "A creature grows into a child.", "", false, NO, 1, 1},
		{"awkward_age", LIFE, "Awkward Age", "A creature reaches adolescence.", "", false, NO, 1, 1},
		{"prime_of_life", LIFE, "Prime of Life", "A creature grows into an adult.", "", false, NO, 1, 2},
		{"grey_whiskers", LIFE, "Grey Whiskers", "A creature grows old.", "", false, NO, 1, 3},
		{"whole_journey", LIFE, "The Whole Journey", "A creature who hatched in this world lives through all seven stages.", "", false, NO, 1, 3},
		{"good_innings", LIFE, "A Good Innings", "A creature dies of old age.", "", false, NO, 1, 3},
		{"old_as_the_hills", LIFE, "Old as the Hills", "A creature lives forty days. (A usual life is about twenty.)", "", false, NO, 1, 4},
		{"remembered", LIFE, "Remembered", "Write an epitaph in the Graveyard Kit.", "", false, NO, 1, 1},
		{"not_today", LIFE, "Not Today", "Bring a newly dead creature back with the Science Kit.", "", false, NO, 1, 2},
		{"gone_together", LIFE, "Gone Together", "Four who hatched together die of old age together.", "Something about the memorial stone, and four old friends.", true, NO, 1, 4},
		// amphibians drying out (Drying.h; Caitlin's idea, 2026-12-15)
		{"back_to_the_water", LIFE, "Back to the Water", "A drying amphibian makes their own way back to the water.", "", false, NO, 1, 2},
		{"fish_out_of_water", LIFE, "Fish Out of Water", "An amphibian who dried out and fainted is wet again in time, and comes round.", "", false, NO, 1, 3},
		// a fish's tail (MerNorns, by Wafuru and Lis Morris, and their
		// crossbreeds: SkeletalCreature::landLegsTick; owner, 2026-12-17)
		// (Flying.cpp, Flight.cpp)
		{"first_flight", LIFE, "First Flight", "A creature takes to the air.", "", false, NO, 1, 1},
		{"high_flier", LIFE, "High Flier", "A creature lands 400 pixels or more above where they took off.", "", false, NO, 1, 2},
		{"air_mail", LIFE, "Air Mail", "A creature flies off carrying something.", "", false, NO, 1, 2},
		// (and the weather: FlightWeather.h, Flying.cpp)
		{"warm_air", LIFE, "Riding the Warm Air", "A creature with wings on their body circles 150 pixels up on rising air.", "", false, NO, 1, 2},
		{"into_the_wind", LIFE, "Into the Wind", "A creature flies 300 pixels against a wind storm and lands where they meant to.", "", false, NO, 1, 2},
		{"outran_the_storm", LIFE, "Outran the Storm", "A creature sets off as a storm comes and lands under cover.", "", false, NO, 1, 3},
		{"lightning_rod", LIFE, "Lightning Rod", "A creature is struck by lightning in the air, and lands to tell of it.", "", false, NO, 1, 3},
		{"under_the_rainbow", LIFE, "Under the Rainbow", "A creature flies while a rainbow stands in the sky.", "", false, NO, 1, 2},
		{"every_which_way", LIFE, "Every Which Way", "See creatures fly all three ways: wingless, by the wings on their bodies, and by their winged arms.", "", false, NO, 3, 3},
		{"born_to_fly", BREEDING, "Born to Fly", "A baby hatches who inherited flight.", "", false, NO, 1, 2},
		{"two_ways_to_fly", BREEDING, "Two Ways to Fly", "A baby hatches with one kind of flight from their mother and another from their father.", "", false, NO, 1, 3},
		// (Hops.cpp, Hopping.cpp)
		{"hop_to_it", LIFE, "Hop to It", "A creature hops instead of walking.", "", false, NO, 1, 1},
		{"hop_skip_and_jump", LIFE, "Hop, Skip, and Jump", "See creatures hop all four ways: little hops, frog leaps, kangaroo bounds, and little hops and bounds.", "", false, NO, 4, 3},
		{"written_all_over", LIFE, "Written All Over Their Face", "See Creatures 1 norns you have selected look happy, sad, angry, surprised, and sleepy.", "", false, NO, 5, 3},
		{"hop_and_away", LIFE, "A Hop, a Skip, and a Sky", "A creature who hops takes to the air.", "", false, NO, 1, 2},
		{"spring_in_their_step", BREEDING, "A Spring in Their Step", "A baby hatches who inherited hopping.", "", false, NO, 1, 2},
		{"sea_legs", LIFE, "Sea Legs", "A creature with a fish's tail walks out of the water and grows legs.", "", false, NO, 1, 2},
		{"ebb_and_flow", LIFE, "Ebb and Flow", "A creature who grew legs on land goes back into the water and grows their tail again.", "", false, NO, 1, 3},
		// (living under water: Swimming.cpp, livesUnderWater)
		{"sleeps_with_the_fishes", LIFE, "Sleeps with the Fishes", "An amphibian falls asleep on the bed of the sea.", "", false, NO, 1, 1},
		{"catch_of_the_day", LIFE, "Catch of the Day", "An amphibian eats under water.", "", false, NO, 1, 1},
		{"full_fathom_five", LIFE, "Full Fathom Five", "An amphibian dives from the surface to 500 pixels below it.", "", false, NO, 1, 2},
		{"in_at_the_deep_end", LIFE, "In at the Deep End", "A baby who cannot breathe water hatches in it, and reaches dry land alive.", "", false, NO, 1, 3},
		// (talking under water: CreatureSpeech.cpp; ideas from late)
		{"blub_blub", WORDS, "Blub, Blub", "Hear a creature talk under water.", "", false, NO, 1, 1},
		{"mums_the_word", WORDS, "Mum's the Word", "A creature holding their breath thinks better of talking.", "", false, NO, 1, 2},
		{"saved_by_the_rain", LIFE, "Saved by the Rain", "The rain brings round an amphibian who dried out and fainted.", "Something to do with storms, and a frog left high and dry.", true, ZW, 1, 4},
		// the mind and words
		{"first_word", WORDS, "First Word", "A creature learns their first word.", "", false, NO, 1, 1},
		{"chatterbox", WORDS, "Chatterbox", "A creature knows twelve words, and starts to put them together.", "", false, NO, 1, 2},
		{"silver_tongue", WORDS, "Silver Tongue", "A creature knows forty words.", "", false, NO, 1, 3},
		{"walking_dictionary", WORDS, "Walking Dictionary", "A creature knows seventy words, without the Stone's help.", "", false, NO, 1, 4},
		{"kiss_for_knowledge", WORDS, "A Kiss for Knowledge", "A norn kisses the Stone of Ancient Knowledge and knows every word at once.", "", false, NO, 1, 2},
		{"whats_my_name", WORDS, "What's My Name?", "A creature learns a name of your own.", "", false, NO, 1, 2},
		{"do_as_told", WORDS, "Do as You're Told", "A creature does what you told them to, in words.", "", false, NO, 1, 1},
		{"how_do_you_feel", WORDS, "How Do You Feel?", "Ask a creature about a feeling (\"sleepy?\") and they tell you how strongly they feel it.", "", false, NO, 1, 1},
		{"tell_me_why", WORDS, "Tell Me Why", "Ask a creature why they feel as they do (\"why sad?\") and they know the reason.", "", false, NO, 1, 1},
		{"shall_we_dance", LIFE, "Shall We Dance?", "A creature dances.", "", false, NO, 1, 1},
		{"by_request", WORDS, "By Request", "Say \"dance\" to a creature, and they do.", "", false, NO, 1, 1},
		{"strike_up_the_band", LIFE, "Strike Up the Band", "A creature dances to music you play.", "", false, NO, 1, 1},
		{"may_i_have_this_dance", LIFE, "May I Have This Dance?", "Two creatures share a slow dance, hand in hand.", "", false, NO, 1, 2},
		{"conga_line", LIFE, "Form an Orderly Queue", "Five creatures or more in one conga.", "", false, NO, 1, 2},
		{"full_floor", LIFE, "Full Dance Floor", "Five creatures or more dance together.", "", false, NO, 1, 2},
		{"singing_in_the_rain", LIFE, "Not Afraid of Getting Wet", "A creature does the rain dance.", "", false, NO, 1, 2},
		{"kiss_and_make_up", LIFE, "Dance It Off", "Two who had fallen out dance together until they no longer mind each other.", "", false, NO, 1, 2},
		{"monster_mash", LIFE, "Stomping Ground", "A norn does the grendels' stomp.", "", false, NO, 1, 2},
		{"family_tradition", LIFE, "Family Footwork", "A creature picks up the favourite dance of their mother or father.", "", false, NO, 1, 2},
		{"fleet_of_foot", LIFE, "Fleet of Foot", "A creature becomes a wonderful dancer, by dancing.", "", false, NO, 1, 2},
		{"wake_up_call", LIFE, "Wake-Up Call", "Loud music wakes a creature who was fast asleep.", "", false, NO, 1, 1},
		{"sound_advice", WORDS, "Sound Advice", "A creature takes your answer as advice, tries it, and it goes well.", "", false, NO, 1, 2},
		{"word_of_their_own", WORDS, "A Word of Their Own", "Your creatures settle on a word of their own making for something.", "", false, NO, 1, 3},
		{"help_yourself", WORDS, "Help Yourself", "A creature works out that a machine makes food, and goes back to it for more.", "", false, NO, 1, 2},
		{"shees_shelter", WORDS, "Shee's Shelter", "A troubled creature goes to the Shee statue of their own accord.", "", false, NO, 1, 3},
		// the world and places
		{"down_below", PLACES, "Down Below", "A creature rides the submarine.", "", false, NO, 1, 2},
		{"under_lock_and_key", PLACES, "Under Lock and Key", "Lock a door, so nobody can come through it.", "", false, NO, 1, 1},
		// (Yoyo.cpp)
		{"walk_the_dog", PLACES, "Walk the Dog", "Let a yo-yo out to the end of its string.", "", false, NO, 1, 1},
		{"hanging_basket", PLACES, "Hanging Basket", "A creature rides the flying fox.", "", false, NO, 1, 2},
		{"behind_the_water", PLACES, "Behind the Water", "A creature walks the path behind the waterfall.", "", false, NO, 1, 2},
		{"splashdown", PLACES, "Splashdown", "A jump pad throws a swimmer onto the shore.", "", false, NO, 1, 2},
		{"through_the_lock", PLACES, "Through the Lock", "A creature goes through the west sea's airlock.", "", false, NO, 1, 2},
		{"hot_foot", PLACES, "Hot Foot", "A creature walks the passage between the volcano and the potion room.", "", false, NO, 1, 3},
		{"top_of_the_temple", PLACES, "Top of the Temple", "A creature reaches the temple's top floor.", "", false, NO, 1, 2},
		{"sweat_it_out", PLACES, "Sweat It Out", "A creature sits in the steam sauna.", "", false, NO, 1, 1},
		{"well_travelled", PLACES, "Well Travelled", "One creature remembers 25 places.", "", false, NO, 1, 3},
		{"the_long_haul", PLACES, "The Long Haul", "A creature carries the Spinnomosa's seed launcher all the way to the desert.", "Somebody very determined, and a long way to carry it.", true, NO, 1, 4},
		// ecology
		{"year_goes_by", ECOLOGY, "A Year Goes By", "See all four seasons in one world.", "", false, NO, 4, 3},
		{"every_sky", ECOLOGY, "Every Sky", "See all eight kinds of weather in one world.", "", false, ZW, 8, 3},
		{"deep_freeze", ECOLOGY, "Deep Freeze", "Snow lies on an egg, which waits for the thaw.", "", false, ZW, 1, 2},
		{"snowed_in", ECOLOGY, "Snowed In", "Snow lies on the ground.", "", false, ZW, 1, 2},
		// (PictureEffects.cpp: by the calendar, whether or not this computer can draw it)
		{"leaf_fall", ECOLOGY, "The Turn of the Leaf", "Autumn is at its height.", "", false, NO, 1, 2},
		{"after_the_rain", ECOLOGY, "After the Rain", "The desert blooms.", "", false, NO, 1, 2},
		{"prickly_treat", ECOLOGY, "Prickly Treat", "A creature eats a barrel cactus's sweet fruit.", "", false, NO, 1, 3},
		{"bad_apple", ECOLOGY, "Bad Apple", "A creature eats rotten fruit.", "", false, NO, 1, 1},
		{"struck_lucky", ECOLOGY, "Struck Lucky", "Lightning strikes a plant and it fruits.", "", false, SL, 1, 3},
		{"something_fishy", ECOLOGY, "Something Fishy", "Goldfish spawn.", "", false, NO, 1, 2},
		{"pincer_movement", ECOLOGY, "Pincer Movement", "Crabs have young.", "", false, NO, 1, 2},
		{"shellfish_behaviour", ECOLOGY, "Shellfish Behaviour", "Steam a crab in the sauna.", "", false, NO, 1, 2},
		{"feed_me", ECOLOGY, "Feed Me!", "A flytrap drops a seed after you feed it a harmful bug.", "", false, NO, 1, 2},
		{"restless_roots", ECOLOGY, "Restless Roots", "A creeping plant wanders far from where it began.", "", false, NO, 1, 3},
		{"soil_scientist", ECOLOGY, "Soil Scientist", "Analyse something with the Ecology Kit.", "", false, NO, 1, 1},
		// kits and science
		{"say_cheese", KITS, "Say Cheese", "Take a creature's photo in the Owner's Kit.", "", false, NO, 1, 1},
		{"making_it_official", KITS, "Making It Official", "Register a birth in the Owner's Kit.", "", false, NO, 1, 1},
		{"keeping_watch", KITS, "Keeping Watch", "An Observation Kit alarm goes off.", "", false, NO, 1, 1},
		{"sharp_scratch", KITS, "Sharp Scratch", "Inject a chemical with the Science Kit's syringe.", "", false, NO, 1, 1},
		{"mirror_image", KITS, "Mirror Image", "A creature changed by the Metamorph Device hatches.", "", false, NO, 1, 2},
		{"every_kit", KITS, "Every Kit", "Open every kit at least once.", "", false, NO, 10, 2},
		// the Bag of Holding (Bag.h; late's idea, 2027-01-01)
		{"bigger_on_the_inside", KITS, "Bigger on the Inside", "Have twenty things in the Bag of Holding at once.", "", false, NO, 1, 2},
		{"nature_abhors_a_vacuum", KITS, "Nature Abhors a Vacuum", "Hoover up ten things or more into the Bag of Holding in one go.", "", false, NO, 1, 2},
		{"a_place_for_everything", KITS, "A Place for Everything", "Have things in three pockets of the Bag of Holding.", "", false, NO, 1, 1},
		{"common_threads", KITS, "Common Threads", "In the Bag of Holding's Space view, click a thing with five others like it.", "", false, NO, 1, 1},
		{"seeing_double", KITS, "Seeing Double", "Copy an egg in the Bag of Holding.", "", false, NO, 1, 1},
		{"forwarding_address", KITS, "Forwarding Address", "Send something to another world from the Bag of Holding.", "", false, NO, 1, 2},
		{"lab_wakes", KITS, "The Lab Wakes", "Unlock the Cryolab.", "", false, NO, 1, 4},
		{"cold_feet", KITS, "Cold Feet", "Freeze a creature in the cryo cabinet and thaw them.", "", false, NO, 1, 3},
		{"hand_me_down", KITS, "Hand-Me-Down", "A Cryolab change passes down to a creature's young.", "", false, NO, 1, 4},
		// (owner, 2026-12-18: family trees that show every generation; OwnersKit.cpp FamilyPage)
		{"deep_roots", KITS, "Deep Roots", "Open a family tree in the Owner's Kit that reaches ten generations back.", "", false, NO, 1, 3},
		{"family_reunion", KITS, "Family Reunion", "Open a family tree in the Owner's Kit with a hundred relatives in it.", "", false, NO, 1, 2},
		// (owner, 2026-12-17: recessive traits; Experiments::hatched)
		{"skipped_generation", KITS, "Skipped a Generation", "A baby hatches showing a recessive trait that neither parent shows.", "", false, NO, 1, 4},
		// colour morphs (Heredity.h; owner, 2026-12-17)
		{"colour_morph", BREEDING, "A Different Colour", "A baby hatches showing a colour morph.", "", false, NO, 1, 2},
		{"hidden_inheritance", BREEDING, "Hidden Inheritance", "A baby shows a recessive colour morph that both parents carried unseen.", "", false, NO, 1, 3},
		// (Inbreeding.cpp)
		{"skeletons", BREEDING, "Skeletons in the Cupboard", "A baby hatches with an inherited weakness that both parents carried unseen.", "", false, NO, 1, 2},
		{"fresh_blood", BREEDING, "Fresh Blood", "A healthy baby hatches to a parent from a badly inbred line.", "", false, NO, 1, 3},
		{"albino_hatched", BREEDING, "Snow White", "An albino baby hatches.", "", false, NO, 1, 4},
		{"axanthic_hatched", BREEDING, "Slate Grey", "An axanthic baby hatches: no yellow or red, only slate greys and blues.", "", false, NO, 1, 4},
		// (Heredity.cpp: the Rich milk gene, Nursing.h)
		{"land_of_milk", BREEDING, "Land of Milk", "A baby hatches with two copies of the Rich milk gene, enough milk to raise a baby on.", "", false, NO, 1, 2},
		{"monochrome_hatched", BREEDING, "Dyed in the Wool", "A monochrome baby hatches: one natural tone all over, darker at the points and lighter on the belly.", "", false, NO, 1, 4},
		// their pigment genes (Pigment.h; owner, 2026-12-23)
		// what coats do (CoatEffects.h, 2026-12-31)
		{"made_in_the_shade", LIFE, "Made in the Shade", "A creature who burns in the sun finds their way to shade.", "", false, NO, 1, 2},
		{"hidden_in_plain_sight", LIFE, "Hidden in Plain Sight", "A grendel close by fails to notice a creature because of their coat.", "", false, NO, 1, 3},
		{"light_in_the_dark", LIFE, "A Light in the Dark", "A starfreckled creature's glow comforts someone who is frightened.", "", false, NO, 1, 2},
		{"all_that_glitters", LIFE, "All That Glitters", "A golden creature whose coat had dulled shines again.", "", false, NO, 1, 2},
		{"dark_horse", LIFE, "Dark Horse", "A dusky or melanistic creature gets over an illness.", "", false, NO, 1, 2},
		{"shade_of_their_own", BREEDING, "A Shade of Their Own", "A baby hatches clearly tinted by their colour genes.", "", false, NO, 1, 1},
		{"new_shade", BREEDING, "Where Did That Come From?", "A baby hatches tinted a colour that neither of their parents shows.", "", false, NO, 1, 3},
		{"starfreckle_surge", BREEDING, "Lit from Within", "A starfreckled creature's lights surge to full brightness after dark.", "", false, NO, 1, 3},
		{"full_print", BREEDING, "Full Print", "A baby hatches with the boldest jaguar print: two copies of speckled and two of print depth.", "", false, NO, 1, 4},
		{"morph_collector", BREEDING, "Every Colour", "Creatures showing five different colour morphs have hatched in this world.", "", false, NO, 5, 4},
		// Borg Norns, for players who bring them (Collective.h)
		{"first_contact", KITS, "First Contact", "One of the collective arrives in your world.", "Some breeds come as one.", true, NO, 1, 1},
		{"one_of_us", KITS, "One of Us", "A creature is turned through into one of the collective.", "Some breeds do not take no for an answer.", true, NO, 1, 2},
		{"we_have_adapted", KITS, "We Have Adapted", "The collective learns to shield against an attacker altogether.", "What strikes one of them teaches them all.", true, NO, 1, 3},
		{"my_own_person", KITS, "My Own Person", "One cut off from the collective becomes their own person.", "Even one of many may be one of a kind.", true, NO, 1, 4},
		// "fly" and "swim" as words (NewVerbs.h)
		{"cleared_for_take_off", KITS, "Cleared for Take-Off", "A creature flew when you told it to.", "", false, NO, 1, 2},
		{"everybody_in", KITS, "Everybody In!", "A creature swam when you told it to.", "", false, NO, 1, 2},
		// Hivemind Ettins, for players who bring them (HiveQueen.h)
		{"a_queen_rises", KITS, "A Queen Rises", "A female of the Hivemind Ettins comes of age.", "Some ettins answer to a queen.", true, NO, 1, 2},
		{"long_live_the_queen", KITS, "Long Live the Queen", "A hive's drones are there when their queen's need is met.", "What she needs, they need.", true, NO, 1, 3},
		{"one_mind", KITS, "One Mind", "A creature joins a hivemind.", "", false, NO, 1, 4},
		// (HiveSign.cpp)
		{"hive_of_activity", KITS, "Hive of Activity", "Ten creatures share one hivemind.", "", false, NO, 1, 4},
		{"rival_hives", KITS, "Rival Hives", "Two hiveminds live in the world at once.", "", false, NO, 1, 4},
		// grendels and ettins
		{"something_stirs", GRENDELS, "Something Stirs", "A grendel hatches.", "", false, NO, 1, 1},
		{"the_gadgeteer", GRENDELS, "The Gadgeteer", "An ettin hatches.", "", false, NO, 1, 2},
		{"bare_bones", GRENDELS, "Bare Bones", "A Boney grendel hatches.", "", false, NO, 1, 2},
		{"grumpy_guts", GRENDELS, "Grumpy Guts", "A Grouchy grendel hatches.", "", false, NO, 1, 2},
		{"resting_grouch_face", GRENDELS, "Resting Grouch Face", "See Grouchy grendels you have selected look happy, sad, angry, and surprised.", "", false, NO, 4, 3},
		{"grumpy_old_grendel", GRENDELS, "Grumpy Old Grendel", "A Grouchy grendel goes grey.", "", false, NO, 1, 3},
		{"the_full_set", GRENDELS, "The Full Set", "All three kinds of grendel alive at once.", "", false, NO, 1, 3},
		{"thick_as_thieves", LIFE, "Thick as Thieves", "Two children play, eat, or dance together so often that they become childhood friends.", "", false, NO, 1, 1},
		{"old_friends", LIFE, "We Go Way Back", "Two childhood friends grow old, and are friends still.", "", false, NO, 1, 3},
		{"childhood_sweethearts", BREEDING, "Childhood Sweethearts", "Two childhood friends have a baby together.", "", false, NO, 1, 2},
		{"unlikely_friends", GRENDELS, "Unlikely Friends", "A grendel and a norn become friends.", "", false, NO, 1, 3},
		{"odd_couple", GRENDELS, "Odd Couple", "An ettin becomes friends with a norn or a grendel.", "", false, NO, 1, 3},
		// (groups: HomeostatMind::addJoin, addLeave)
		{"all_for_one", LIFE, "All for One", "A creature joins in when a friend picks a fight.", "", false, NO, 1, 2},
		{"better_part_of_valour", LIFE, "The Better Part of Valour", "A creature walks away from someone they do not get on with.", "", false, NO, 1, 1},
		{"change_of_heart", GRENDELS, "Change of Heart", "A Bulbous grendel won over by a norn stands up for them.", "A grendel, a norn, and a long kindness.", true, PE, 1, 4},
		{"the_hoard", GRENDELS, "The Hoard", "An ettin's hoard holds ten gadgets and toys.", "", false, PE, 1, 3},
		{"special_delivery", GRENDELS, "Special Delivery", "An ettin carries a stray egg to the incubator.", "", false, PE, 1, 2},
		// (KindSounds.cpp: the ettin tongue, and each kind's own sneeze)
		{"tinkers_tongue", GRENDELS, "Tinker's Tongue", "Hear an ettin speak in the ettin tongue.", "", false, NO, 1, 1},
		{"bless_you", GRENDELS, "Bless You!", "Hear a norn, a grendel, and an ettin sneeze.", "", false, NO, 3, 2},
		{"lair_born", GRENDELS, "Lair Born", "A grendel or ettin hatches to parents of their own kind.", "", false, PE, 1, 3},
		// rare events and secrets
		{"bolt_from_the_blue", RARE, "Bolt from the Blue", "A creature is struck by lightning.", "", false, NO, 1, 2},
		{"gifted", RARE, "Gifted", "Lightning leaves a creature with a gift.", "", false, SL, 1, 3},
		{"collector_of_gifts", RARE, "Collector of Gifts", "Six different gifts seen in this world.", "", false, SL, 6, 4},
		{"night_light", RARE, "Night Light", "A creature left glowing by lightning walks about after dark.", "", false, SL, 1, 3},
		{"it_lives", RARE, "It Lives", "A body struck just after death rises again.", "Something to do with storms, and the newly dead.", true, SL, 1, 4},
		{"struck_by_love", RARE, "Struck by Love", "A creature raised by lightning finds their match, and both are mortal again.", "Something to do with storms, and a match.", true, SL, 1, 4},
		{"born_different", RARE, "Born Different", "An egg struck by lightning hatches a changed baby.", "Something an egg went through.", true, SL, 1, 4},
		{"sdrawkcab", RARE, "Sdrawkcab", "A backwards talker's words are picked up by a listener.", "Something said the wrong way round.", true, SL, 1, 3},
		{"bell_remembers", RARE, "The Bell Remembers", "The temple bell's tune of ages names a line's oldest ancestor.", "Listen to the temple at the turn of the year.", true, NO, 1, 2},
		// (what they believe brings something about: HomeostatMind, "Superstitions")
		{"weather_maker", RARE, "Weather Maker", "A creature does something because they believe that it changes the weather.", "Some creatures think the sky is listening.", true, ZW, 1, 2},
		{"common_knowledge", RARE, "Common Knowledge", "Five creatures share the same superstition.", "What one believes, others may come to believe.", true, NO, 1, 4},
		{"pigeon_logic", RARE, "Pigeon Logic", "A creature does something because they believe that it makes something good happen.", "It worked once. Surely it will work again.", true, NO, 1, 2},
		// (Climate.h and Generations.h)
		{"fire_and_ice", LONG_HAUL, "Fire and Ice", "The world has lived through a warm age and a cold one.", "", false, NO, 1, 4},
		{"fit_for_the_times", BREEDING, "Fit for the Times", "Over the generations, a population comes to suit the climate of the day, more than chance would explain.", "", false, NO, 1, 4},
		{"moments_peace", RARE, "A Moment's Peace", "A creature presses the memorial stone.", "", false, NO, 1, 2},
		// long-haul and community
		{"hundred_hatchings", LONG_HAUL, "A Hundred Hatchings", "A hundred creatures hatched in this world.", "", false, NO, 100, 3},
		{"thousand_lives", LONG_HAUL, "A Thousand Lives", "A thousand creatures hatched in this world.", "", false, NO, 1000, 4},
		{"full_house", LONG_HAUL, "Full House", "The world reaches its limit on norns.", "", false, NO, 1, 2},
		{"popular", LONG_HAUL, "Popular", "One creature has ten friends.", "", false, NO, 1, 3},
		{"crowd_pleaser", LONG_HAUL, "Crowd Pleaser", "Ten creatures are fond of you.", "", false, NO, 1, 3},
		{"second_spring", LONG_HAUL, "Second Spring", "The world reaches its second year.", "", false, NO, 1, 3},
		{"old_hands", LONG_HAUL, "Old Hands", "The world reaches its tenth year.", "", false, NO, 1, 4},
		{"welcome_back", LONG_HAUL, "Welcome Back", "Open a world you played in Creatures 2.", "", false, NO, 1, 1},
		{"pen_pal", LONG_HAUL, "Pen Pal", "Export a creature, and import one, in the same world.", "", false, NO, 1, 2},
		// (Quirks.h, 2026-12-30)
		{"a_bit_different", LIFE, "A Bit Different", "A creature gives in to one of their quirks.", "", false, NO, 1, 1},
		{"takes_all_sorts", LIFE, "It Takes All Sorts", "Twenty-five different quirks seen in this world.", "", false, NO, 25, 2},
		{"one_of_everything", LONG_HAUL, "One of Everything", "Fifty different quirks seen in this world.", "", false, NO, 50, 3},
		{"the_full_hundred", LONG_HAUL, "The Full Hundred", "Every quirk there is, seen in this world.", "", false, NO, 100, 4},
		{"quite_the_character", LIFE, "Quite the Character", "One creature shows four quirks at once.", "", false, NO, 1, 2},
		{"in_the_blood", BREEDING, "In the Blood", "A quirk shows in a creature, their parent, and their parent's parent.", "", false, NO, 1, 3},
		{"made_for_each_other", LIFE, "Made for Each Other", "Two mates have the same quirk.", "", false, NO, 1, 2},
		{"school_of_life", LIFE, "School of Life", "Something a creature lives through gives them a quirk.", "", false, NO, 1, 1},
		{"lessons_learned", LONG_HAUL, "Lessons Learned", "Ten different quirks learned from life in this world.", "", false, NO, 10, 3},
		{"once_bitten", LIFE, "Once Bitten", "A creature learns to fear something.", "", false, NO, 1, 1},
		{"facing_the_music", CARE, "Facing the Music", "A creature's fear wears off.", "", false, NO, 1, 3},
		{"new_balls_please", LIFE, "New Balls, Please", "A ball-mad creature gets hold of a tennis ball.", "", false, NO, 1, 2},
		{"good_as_gold", CARE, "Good as Gold", "A creature who fetches brings a ball to your hand.", "", false, NO, 1, 3},
		{"whats_mine_is_yours", LIFE, "What's Mine Is Yours", "A generous creature gives away something they like.", "", false, NO, 1, 2},
		{"in_good_hands", CARE, "In Good Hands", "A caretaker brings something to a creature who needs it.", "", false, NO, 1, 2},
		{"break_it_up", LIFE, "Break It Up", "A peacemaker steps in between two who are fighting.", "", false, NO, 1, 3},
		{"walkies", RARE, "Walkies", "A sleepwalker gets where they were going.", "Something that goes for a stroll in the night.", true, NO, 1, 3},
		{"soft_spot", GRENDELS, "A Soft Spot", "A norn's kindness makes a young grendel gentle.", "A small grendel, and somebody kind.", true, NO, 1, 4},
		{"show_and_tell", GRENDELS, "Show and Tell", "A grendel shows off a prize to somebody.", "", false, NO, 1, 2},
		{"custom_character", KITS, "Custom Character", "Give a creature a quirk in the Cryolab.", "", false, NO, 1, 2},
		{"bred_peculiar", KITS, "Bred Peculiar", "Install a breed of your own with a quirk of its own.", "", false, NO, 1, 2},
		// (ClipRecorder.cpp)
		{"caught_on_camera", KITS, "Caught on Camera", "Save a clip of your world with Help > Record a Clip.", "", false, NO, 1, 1},
		// the Breed Builder
		{"test_drive", KITS, "Test Drive", "Try out a breed of your own with Test in Game.", "", false, NO, 1, 1},
		{"one_of_a_kind", KITS, "One of a Kind", "Install a breed you made in the Breed Builder.", "", false, NO, 1, 2},
		{"a_good_egg", KITS, "A Good Egg", "Install a breed whose egg you designed.", "", false, NO, 1, 2},
		{"step_by_step", KITS, "Step by Step", "Finish a breed in the Breed Builder's seven steps.", "", false, NO, 1, 1},
		{"two_peas", KITS, "Two Peas in a Pod", "Duplicate one of your breeds in the Breed Builder.", "", false, NO, 1, 1},
		{"quite_the_menagerie", KITS, "Quite the Menagerie", "Have ten breeds of your own in the Breed Builder.", "", false, NO, 1, 2},
		{"mix_and_match", KITS, "Mix and Match", "Install a breed mixed from three or more of the game's own.", "", false, NO, 1, 2},
		{"odds_and_ends", KITS, "Odds and Ends", "Install a breed with the parts of two kinds of creature.", "", false, NO, 1, 2},
		{"spots_and_stripes", KITS, "Spots and Stripes", "Install a breed of your own with two different patterns.", "", false, NO, 1, 2},
		{"made_to_bounce", KITS, "Made to Bounce", "Install a breed of your own that hops.", "", false, NO, 1, 2},
		{"own_hand", KITS, "By Your Own Hand", "Install a breed you drew yourself.", "", false, NO, 1, 3},
		{"all_round", KITS, "All Round", "Install a breed you drew from the front and the back too.", "", false, NO, 1, 3},
		{"one_of_each", KITS, "One of Each", "Install a breed whose males and females look different.", "", false, NO, 1, 3},
		{"spread_your_wings", KITS, "Spread Your Wings", "Install a breed of your own that opens its wings to fly.", "", false, NO, 1, 3},
		{"in_a_flap", KITS, "In a Flap", "Install a breed of your own whose wings beat as it flies.", "", false, NO, 1, 3},
		{"true_colours", KITS, "True Colours", "Install a breed whose babies or ancients keep their drawn colours.", "", false, NO, 1, 2},
		{"new_and_improved", KITS, "New and Improved", "Bring in a later version of a breed you have.", "", false, NO, 1, 2},
		{"model_sheet", KITS, "Model Sheet", "Save a breed's sprite sheet from the Breed Builder.", "", false, NO, 1, 1},
		{"tracing_paper", KITS, "Tracing Paper", "Save a breed's pictures as PNGs, to draw over.", "", false, NO, 1, 1},
		{"star_pupil", KITS, "Star Pupil", "Read all eight lessons in the Breed Builder.", "", false, NO, 1, 1},
		{"house_rules", KITS, "House Rules", "Install a breed with rules of their own.", "", false, NO, 1, 3},
		{"out_into_the_world", KITS, "Out into the World", "Export a breed of your own to share.", "", false, NO, 1, 2},
		{"new_blood", LONG_HAUL, "New Blood", "Lay an egg of a breed you installed yourself.", "", false, NO, 1, 1},
		{"keeper_of_the_kits", LONG_HAUL, "Keeper of the Kits", "Earn ninety of the others.", "", false, NO, 90, 4},
	};
	return t;
}

const Def* find(const std::string& key) {
	static std::map<std::string, const Def*> byKey;
	if (byKey.empty())
		for (auto& d : table())
			byKey[d.key] = &d;
	auto it = byKey.find(key);
	return it == byKey.end() ? nullptr : it->second;
}

const char* categoryName(int c) {
	static const char* const n[NUM_CATEGORIES] = {"Care", "Breeding", "Life", "Words", "Places", "Ecology", "Kits", "Grendels", "Rare", "Long haul"};
	return c >= 0 && c < NUM_CATEGORIES ? n[c] : "";
}

const char* categoryTitle(int c) {
	static const char* const n[NUM_CATEGORIES] = {"Care and raising", "Breeding and genetics", "Life stages and lifespan", "The mind and words",
		"The world and places", "Ecology", "Kits and science", "Grendels and ettins", "Rare events and secrets", "Long-haul goals"};
	return c >= 0 && c < NUM_CATEGORIES ? n[c] : "";
}

const char* needsWords(Needs n) {
	switch (n) {
		case Needs::STRANGE_LIGHTNING: return "Needs Lightning has strange effects (Preferences, World)";
		case Needs::PERSONALITIES: return "Needs Grendel and ettin personalities (Preferences, World)";
		case Needs::ZEETURES_WEATHER: return "Needs Zeetures weather (Preferences, World)";
		default: return "";
	}
}

bool needsMet(Needs n) {
	switch (n) {
		case Needs::STRANGE_LIGHTNING: return Lightning::strange();
		case Needs::PERSONALITIES: return Kinds::personalities();
		case Needs::ZEETURES_WEATHER: return Weather::on();
		default: return true;
	}
}

// ---- the world's own state ----------------------------------------------------

namespace {

std::map<std::string, Earned> s_earned;
std::map<std::string, int> s_count;
std::map<std::string, std::set<std::string>> s_items;
std::set<std::string> s_struckEggs; // genome names of eggs lightning struck
bool s_haveRecord = false; // the save had our lines
bool s_loaded = false; // afterLoad has run (a C2 world is loaded)
unsigned int s_since = 0;
size_t s_lifeSeen = 0; // life log entries looked at
unsigned int s_nextPoll = 0, s_nextPlaces = 0;
bool s_edenMap = true; // the world is from Eden.sfc (its rooms are the ones named here)
std::vector<std::pair<float, float>> s_creepStart; // where the creeping plants were first seen
std::string s_launcherCarrier; // the creature carrying the Spinnomosa's launcher last
bool s_fromC2 = false; // a world played in Creatures 2, opened here for the first time
bool s_quiet = false; // crediting the records: no notice each
int s_foundNow = 0; // how many the records proved just now
void (*s_kitOpener)(const std::string&) = nullptr;
void (*s_chime)() = nullptr;
std::string s_kitRequest;

bool watching() {
	static bool w = std::getenv("OPENC2E_WATCH_ACHIEVEMENTS") != nullptr;
	return w;
}

std::string oneLine(std::string s) {
	for (char& c : s)
		if (c == '\n' || c == '\r')
			c = ' ';
	return s;
}

std::string nameOf(const std::string& mon) {
	if (mon.empty() || !world.history || !world.history->hasMoniker(mon))
		return mon;
	auto& m = world.history->getMoniker(mon);
	return m.name.empty() ? mon : m.name;
}

// ---- the player's book ----------------------------------------------------------

std::map<std::string, BookEntry> s_book;
bool s_bookRead = false;

std::filesystem::path bookPath() {
	return storageDirectory() / "achievements.txt";
}

void readBook() {
	if (s_bookRead)
		return;
	s_bookRead = true;
	std::ifstream in(bookPath());
	std::string line;
	// key TAB date TAB world
	while (std::getline(in, line)) {
		if (line.empty() || line[0] == '#')
			continue;
		auto a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
		if (b == std::string::npos)
			continue;
		s_book[line.substr(0, a)] = BookEntry{line.substr(a + 1, b - a - 1), line.substr(b + 1)};
	}
}

void writeBook() {
	std::ofstream out(bookPath());
	out << "# Zeetures achievements: the first time each was earned, in any world.\n"
		   "# key, date, world (tab-separated). Each world also keeps its own.\n";
	for (auto& [k, e] : s_book)
		out << k << '\t' << e.date << '\t' << e.world << '\n';
}

static const char* const MONTHS[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};

std::string today() {
	std::time_t t = std::time(nullptr);
	std::tm tm = *std::localtime(&t);
	return fmt::format("{} {} {}", tm.tm_mday, MONTHS[tm.tm_mon], tm.tm_year + 1900);
}

void intoBook(const std::string& key) {
	if (!bookWritable())
		return;
	readBook();
	if (s_book.count(key))
		return;
	s_book[key] = BookEntry{today(), worldName()};
	writeBook();
}

// ---- earning --------------------------------------------------------------------

void award(const std::string& key, const std::string& mon, const std::string& detail);

void checkKeeper() {
	const Def* k = find("keeper_of_the_kits");
	if (!k || s_earned.count(k->key))
		return;
	int n = (int)s_earned.size();
	s_count[k->key] = n;
	if (n >= k->target)
		award(k->key, "", "");
}

void award(const std::string& key, const std::string& mon, const std::string& detail) {
	const Def* d = find(key);
	if (!d || s_earned.count(key) || !world.history || !s_loaded || TestCreatures::is(mon))
		return;
	Earned e;
	e.tick = world.worldtickcount;
	e.alreadyTrue = s_quiet;
	e.moniker = mon;
	e.detail = detail;
	s_earned[key] = e;
	s_count[key] = d->target;
	intoBook(key);
	if (watching())
		fmt::print("* ACHIEVEMENT {}{}: {}{}{}\n", d->name, s_quiet ? " (already true)" : "", key, mon.empty() ? "" : " by " + mon,
			detail.empty() ? "" : " (" + detail + ")");
	if (s_quiet) {
		s_foundNow++;
	} else {
		// a gold notice on the status bar, and a line in the world's
		// history (player text: British)
		lifeLogEntry n;
		n.kind = lifeLogEntry::achievement;
		n.tick = world.worldtickcount;
		n.name = d->name;
		n.child = key;
		n.moniker = mon;
		std::string who = mon.empty() ? "" : nameOf(mon);
		n.cause = std::string(d->description);
		if (!who.empty() || !detail.empty())
			n.cause += fmt::format(" ({}{}{})", who, !who.empty() && !detail.empty() ? ": " : "", detail);
		if (!mon.empty() && world.history->hasMoniker(mon))
			n.genus = world.history->getMoniker(mon).genus ? world.history->getMoniker(mon).genus : 1;
		world.history->lifelog.push_back(n);
		world.history->notices.push_back(n);
		s_lifeSeen = world.history->lifelog.size();
		if (s_chime)
			s_chime();
	}
	checkKeeper();
}

// one more toward key's target (earned at it)
void count(const std::string& key, const std::string& mon, int to = -1) {
	const Def* d = find(key);
	if (!d || s_earned.count(key) || TestCreatures::is(mon))
		return;
	int& c = s_count[key];
	c = to >= 0 ? std::max(c, to) : c + 1;
	if (watching() && to < 0)
		fmt::print("* ACHIEVEMENT count {}: {} of {}\n", key, c, d->target);
	if (c >= d->target)
		award(key, mon, "");
}

bool hatchedHere(const std::string& mon) {
	return !mon.empty() && world.history->hasMoniker(mon) && world.history->getMoniker(mon).bornknown;
}

// ---- reading the records ---------------------------------------------------------

std::string breedOf(const std::string& mon) {
	// the breed of the head (its appearance gene's species and slot)
	if (!world.history->hasMoniker(mon))
		return "";
	auto g = world.history->getMoniker(mon).genome.lock();
	if (!g)
		g = world.history->goneGenome(mon);
	if (!g)
		return "";
	for (auto& gp : g->genes)
		if (auto* a = dynamic_cast<creatureAppearanceGene*>(gp.get()))
			if (a->part == 0)
				return std::to_string((int)a->species) + "/" + std::to_string((int)a->variant);
	return "";
}

unsigned int pregnancyTick(const std::string& mother, unsigned int before) {
	unsigned int best = 0;
	for (auto& e : world.history->lifelog)
		if (e.kind == lifeLogEntry::pregnancy && e.moniker == mother && e.tick <= before)
			best = std::max(best, e.tick);
	return best;
}

void lookAtLife(const lifeLogEntry& e) {
	const std::string& mon = e.moniker;
	switch (e.kind) {
		case lifeLogEntry::birth: {
			award("first_light", mon, "");
			if (e.genus == 2)
				award("something_stirs", mon, "");
			if (e.genus == 3)
				award("the_gadgeteer", mon, "");
			if (!world.history->hasMoniker(mon))
				break;
			monikerData& m = world.history->getMoniker(mon);
			if (!m.mother.empty() && !m.father.empty() && hatchedHere(m.mother) && hatchedHere(m.father))
				award("second_generation", mon, "");
			{
				// (the parents' species: 1 norn, with geats; 2 grendel; 3 ettin; 0 not known)
				auto speciesOf = [](const std::string& who) {
					const int g = !who.empty() && world.history->hasMoniker(who) ? (int)world.history->getMoniker(who).genus : 0;
					return g == 4 ? 1 : g;
				};
				const int a = speciesOf(m.mother), b = speciesOf(m.father);
				const bool crossed = a && b && a != b;
				if ((e.genus == 2 || e.genus == 3) && !m.mother.empty() && !m.metamorph && !m.spliced && !crossed)
					award("lair_born", mon, "");
				if (crossed && !m.metamorph && !m.spliced) {
					award("star_crossed", mon, "");
					noteItem("melting_pot", a + b == 3 ? "norn and grendel" : a + b == 4 ? "norn and ettin" : "ettin and grendel", mon);
				}
			}
			if (m.spliced && !m.mother.empty() && !m.father.empty() && m.mother != m.father)
				award("two_into_one", mon, "");
			if (m.metamorph)
				award("mirror_image", mon, "");
			if (!m.father.empty() && !m.spliced && !m.metamorph && world.history->hasMoniker(m.father)) {
				monikerData& f = world.history->getMoniker(m.father);
				unsigned int conceived = pregnancyTick(m.mother, e.tick);
				if (f.died && conceived && f.diedtick < conceived)
					award("gone_not_forgotten", mon, "");
			}
			if (!m.mother.empty() && !m.father.empty() && m.mother != m.father) {
				std::string a = breedOf(m.mother), b = breedOf(m.father);
				if (!a.empty() && !b.empty() && a != b)
					award("mixed_heritage", mon, "");
			}
			// (an egg's baby is known by its genome's name, the moniker it hatches with)
			if (s_struckEggs.count(mon)) {
				award("born_different", mon, "");
				if (!s_quiet)
					s_struckEggs.erase(mon);
			}
			break;
		}
		case lifeLogEntry::death:
			if (e.oldage)
				award("good_innings", mon, "");
			if (e.ageknown && e.age >= 40u * 5u * 3600u)
				award("old_as_the_hills", mon, "");
			break;
		case lifeLogEntry::pregnancy: award("birds_and_bees", mon, ""); break;
		case lifeLogEntry::cameRound: award(e.cause == "revived" ? "not_today" : "coming_round", mon, ""); break;
		case lifeLogEntry::recovered: award("on_the_mend", mon, ""); break;
		case lifeLogEntry::together: award("gone_together", mon, ""); break;
		case lifeLogEntry::ancestor: award("bell_remembers", mon, ""); break;
		case lifeLogEntry::milestone: award("lab_wakes", "", ""); break;
		case lifeLogEntry::cryolab:
			if (e.cause.rfind("Came out of the cryo cabinet", 0) == 0)
				award("cold_feet", mon, "");
			else if (e.cause.rfind("Hatched with what their line passes down", 0) == 0)
				award("hand_me_down", mon, "");
			else if (e.cause.find(" mind with a kiss") != std::string::npos)
				award("one_mind", mon, "");
			break;
		default: break;
	}
}

void lookAtStory(const std::string& mon, const storyEntry& e) {
	switch (e.kind) {
		case storyEntry::stage: {
			int s = atoi(e.detail.c_str());
			if (s >= 1)
				award("finding_feet", mon, "");
			if (s >= 2)
				award("awkward_age", mon, "");
			if (s >= 4)
				award("prime_of_life", mon, "");
			if (s >= 5)
				award("grey_whiskers", mon, "");
			if (s >= 6 && hatchedHere(mon))
				award("whole_journey", mon, "");
			break;
		}
		case storyEntry::firstWord: award("first_word", mon, e.detail); break;
		case storyEntry::allWords: award("kiss_for_knowledge", mon, ""); break;
		case storyEntry::befriended: {
			if (!world.history->hasMoniker(e.other))
				break;
			int a = world.history->getMoniker(mon).genus, b = world.history->getMoniker(e.other).genus;
			if ((a == 2 && b == 1) || (a == 1 && b == 2))
				award("unlikely_friends", a == 2 ? mon : e.other, "");
			else if (a != b && (a == 3 || b == 3) && a > 0 && b > 0)
				award("odd_couple", a == 3 ? mon : e.other, "");
			break;
		}
		case storyEntry::childhoodFriends: award("thick_as_thieves", mon, ""); break;
		case storyEntry::photo: award("say_cheese", mon, ""); break;
		case storyEntry::fed:
		case storyEntry::rehydrated: award("square_meal", mon, ""); break;
		case storyEntry::poisonGone:
			if (e.detail == "140")
				award("heavy_going", mon, "");
			break;
		case storyEntry::struck:
			award("bolt_from_the_blue", mon, "");
			if (e.detail == "came away with a gift")
				award("gifted", mon, "");
			if (e.detail.find("Frankenstein's creature") != std::string::npos)
				award("it_lives", mon, "");
			break;
		case storyEntry::mortalAgain: award("struck_by_love", mon, ""); break;
		default: break;
	}
}

oldCreature* oldOf(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

// what the world is now: counts, records, and who is alive
void lookAtWorld() {
	auto& all = world.history->all();
	unsigned int now = world.worldtickcount;
	std::map<std::string, int> children;
	for (auto& [mon, m] : all)
		for (const std::string* p : {&m.mother, &m.father})
			if (!p->empty() && !(p == &m.father && m.father == m.mother))
				children[*p]++;
	std::map<std::string, int> depthMemo;
	std::function<int(const std::string&, int)> depth = [&](const std::string& mon, int guard) -> int {
		if (mon.empty() || guard > 40 || !world.history->hasMoniker(mon))
			return 0;
		if (auto it = depthMemo.find(mon); it != depthMemo.end())
			return it->second;
		monikerData& m = world.history->getMoniker(mon);
		int d = 1 + std::max(depth(m.mother, guard + 1), depth(m.father, guard + 1));
		return depthMemo[mon] = d;
	};
	int babies = 0, norns = 0, fondOfHand = 0;
	bool bulbous = false, boney = false, grouchy = false;
	for (auto& [mon, m] : all) {
		if (m.genus < 1 || m.genus > 3)
			continue;
		if (children[mon] >= 10)
			award("proud_parent", mon, "");
		if (!m.epitaph.empty())
			award("remembered", mon, "");
		if (m.registered)
			award("making_it_official", mon, "");
		if (!m.photos.empty())
			award("say_cheese", mon, "");
		if (m.died && m.bornknown && m.diedtick > m.borntick && m.diedtick - m.borntick >= 40u * 5u * 3600u)
			award("old_as_the_hills", mon, "");
		Agent* body = m.owner.get();
		if (m.died || !body || body->isDying())
			continue;
		// the living
		int d = depth(mon, 0) - 1;
		if (d >= 5)
			award("family_tree", mon, "");
		if (d >= 20)
			award("dynasty", mon, "");
		if (m.bornknown && now > m.borntick && now - m.borntick >= 40u * 5u * 3600u)
			award("old_as_the_hills", mon, "");
		oldCreature* c = oldOf(body);
		if (!c)
			continue;
		if (m.genus == 1)
			norns++;
		int stage = (int)c->getStage();
		if (stage == 0)
			babies++;
		if (s_quiet) { // (what the stories hold is read from them; this only for worlds from before them)
			if (stage >= 1)
				award("finding_feet", mon, "");
			if (stage >= 2)
				award("awkward_age", mon, "");
			if (stage >= 4)
				award("prime_of_life", mon, "");
			if (stage >= 5)
				award("grey_whiskers", mon, "");
			if (stage >= 6 && m.bornknown)
				award("whole_journey", mon, "");
		}
		int w = wordsKnown(c);
		bool stone = std::any_of(m.story.begin(), m.story.end(), [](const storyEntry& s) { return s.kind == storyEntry::allWords; });
		if (w >= 12)
			award("chatterbox", mon, "");
		if (w >= 40)
			award("silver_tongue", mon, "");
		if (w >= 70 && !stone)
			award("walking_dictionary", mon, "");
		int f = 0;
		for (auto& [o, b] : c->bonds)
			f += b.friend_ ? 1 : 0;
		if (f >= 10)
			award("popular", mon, "");
		fondOfHand += c->handBond.affinity > 0.2f ? 1 : 0; // ("fond", as the Relationships page has it)
		if (m.genus == 2) {
			if (Kinds::isC1(c)) {
				grouchy = true, award("grumpy_guts", mon, "");
				if (stage >= 5)
					award("grumpy_old_grendel", mon, "");
			} else if (Kinds::isBoney(c))
				boney = true, award("bare_bones", mon, "");
			else
				bulbous = true;
		}
	}
	if (babies >= 10)
		award("the_nursery", "", "");
	if (fondOfHand >= 10)
		award("crowd_pleaser", "", "");
	if (bulbous && boney && grouchy)
		award("the_full_set", "", "");
	int limit = populationLimit();
	if (limit > 0 && norns >= limit)
		award("full_house", "", "");
	// the calendar (a new world is in year 0): each season lived in
	{
		static const char* const seasons[] = {"spring", "summer", "autumn", "winter"};
		noteItem("year_goes_by", seasons[world.season % 4]);
	}
	if (world.year >= 1) {
		award("second_spring", "", "");
		award("year_goes_by", "", "");
	}
	if (world.year >= 9)
		award("old_hands", "", "");
	// the census
	long hatched = std::count_if(world.history->lifelog.begin(), world.history->lifelog.end(), [](const lifeLogEntry& e) { return e.kind == lifeLogEntry::birth; });
	auto& cn = world.history->censusNow();
	hatched = std::max(hatched, cn.hatched);
	count("hundred_hatchings", "", (int)std::min(hatched, 1000L));
	count("thousand_lives", "", (int)std::min(hatched, 1000L));
	if (cn.imported > 0 && cn.exported > 0)
		award("pen_pal", "", "");
	if (Experiments::earned())
		award("lab_wakes", "", "");
}

// where creatures are, every two seconds: the places of Eden's map, the
// launcher's journey, the creeping plants, the glowing at night, hoards
void lookAtPlaces() {
	if (!world.map)
		return;
	bool night = world.timeofday == 4;
	std::map<std::pair<int, int>, int> nearHoard; // (counted below)
	auto hoards = Kinds::hoards();
	std::vector<int> hoardCount(hoards.size(), 0);
	bool creepSeen = !s_creepStart.empty();
	std::vector<std::pair<float, float>> creepers;
	for (auto& a : world.agents) {
		if (!a || a->isDying())
			continue;
		float cx = a->x + a->getWidth() / 2.0f, cy = a->y + a->getHeight() / 2.0f;
		if (a->family == 4) {
			if (!s_edenMap)
				continue;
			auto r = world.map->roomAt(cx, a->y + a->getHeight() - 2.0f);
			int id = r ? (int)r->id : -1;
			const char* what = id == 20 ? "behind_the_water" : id == 213 ? "hot_foot" : id >= 310 && id <= 312 ? "top_of_the_temple" : nullptr;
			if (what)
				award(what, world.history->findMoniker(AgentRef(a.get())), "");
			continue;
		}
		if (a->family != 2)
			continue;
		// the Spinnomosa's seed launcher (2 9 1), carried by a creature from
		// its hiding place to the desert
		if (a->genus == 9 && a->species == 1 && s_edenMap) {
			Agent* by = a->carriedby.get();
			if (by && by->family == 4)
				s_launcherCarrier = world.history->findMoniker(AgentRef(by));
			else if (by)
				s_launcherCarrier.clear(); // (the hand: not the creatures' doing)
			if (!s_launcherCarrier.empty() && cx >= 4930 && cx <= 6192 && cy >= 380 && cy <= 560)
				award("the_long_haul", s_launcherCarrier, "");
		}
		// the creeping plants (2 4 5)
		if (a->genus == 4 && a->species == 5)
			creepers.push_back({cx, cy});
		// gadgets and toys by an ettin's hoard
		if (!hoards.empty()) {
			int cat = world.findCategory(a->family, a->genus, a->species);
			if (cat == 9 || cat == 13)
				for (size_t h = 0; h < hoards.size(); h++)
					if (std::fabs(cx - hoards[h].second.first) < 60 && std::fabs(a->y + a->getHeight() - hoards[h].second.second) < 40)
						hoardCount[h]++;
		}
	}
	(void)nearHoard;
	for (size_t h = 0; h < hoards.size(); h++)
		if (hoardCount[h] >= 10)
			award("the_hoard", hoards[h].first, "");
	if (!creepSeen) {
		s_creepStart = creepers;
	} else {
		for (auto& [x, y] : creepers) {
			float nearest = 1e9f;
			for (auto& [sx, sy] : s_creepStart)
				nearest = std::min(nearest, std::hypot(x - sx, y - sy));
			if (nearest > 500)
				award("restless_roots", "", "");
		}
	}
	if (night)
		for (auto& [agent, brightness] : Lightning::glowing())
			if (agent && brightness > 0.2f)
				award("night_light", world.history->findMoniker(AgentRef(agent)), "");
}

bool developerSwitches() {
	// (any of these: a test run, not play)
	static const char* const names[] = {"OPENC2E_FAST", "OPENC2E_DIRECTOR", "OPENC2E_TEST_CREATE_WORLD", "OPENC2E_POPULATION_LIMIT"};
	for (const char* n : names)
		if (std::getenv(n))
			return true;
	for (char** e = environ; e && *e; e++)
		if (std::string(*e).rfind("OPENC2E_TEST_", 0) == 0)
			return true;
	return false;
}

} // namespace

// ---- the world's own: the public side --------------------------------------------

void reset() {
	s_earned.clear();
	s_count.clear();
	s_items.clear();
	s_struckEggs.clear();
	s_haveRecord = false;
	s_loaded = false;
	s_since = 0;
	s_lifeSeen = 0;
	s_nextPoll = 0;
	s_nextPlaces = 0;
	s_quiet = false;
	s_foundNow = 0;
	s_creepStart.clear();
	s_launcherCarrier.clear();
}

bool readLine(const std::string& key, std::istringstream& l) {
	auto rest = [&] {
		std::string r;
		std::getline(l, r);
		if (!r.empty() && r[0] == ' ')
			r.erase(0, 1);
		return r;
	};
	if (key == "achievement-since") {
		l >> s_since;
		s_haveRecord = true;
	} else if (key == "achievement-earned") {
		// key tick already moniker(- for none) detail...
		std::string k, mon;
		Earned e;
		int already = 0;
		if (l >> k >> e.tick >> already >> mon) {
			e.alreadyTrue = already != 0;
			e.moniker = mon == "-" ? "" : mon;
			e.detail = rest();
			s_earned[k] = e;
		}
	} else if (key == "achievement-count") {
		std::string k;
		int n = 0;
		if (l >> k >> n)
			s_count[k] = n;
	} else if (key == "achievement-item") {
		std::string k;
		if (l >> k)
			s_items[k].insert(rest());
	} else if (key == "achievement-creep") {
		float x = 0, y = 0;
		if (l >> x >> y)
			s_creepStart.push_back({x, y});
	} else if (key == "achievement-struck-egg") {
		std::string g;
		if (l >> g)
			s_struckEggs.insert(g);
	} else
		return false;
	return true;
}

void save(std::ostream& out) {
	if (!s_loaded && !s_haveRecord) // (no C2 world: nothing of ours)
		return;
	out << "achievement-since " << s_since << "\n";
	for (auto& [k, e] : s_earned)
		out << fmt::format("achievement-earned {} {} {} {} {}\n", k, e.tick, e.alreadyTrue ? 1 : 0, e.moniker.empty() ? "-" : e.moniker, oneLine(e.detail));
	for (auto& [k, n] : s_count)
		if (!s_earned.count(k) && n > 0)
			out << "achievement-count " << k << " " << n << "\n";
	for (auto& [k, set] : s_items)
		if (!s_earned.count(k))
			for (auto& i : set)
				out << "achievement-item " << k << " " << oneLine(i) << "\n";
	for (auto& g : s_struckEggs)
		out << "achievement-struck-egg " << g << "\n";
	if (!s_earned.count("restless_roots"))
		for (auto& [x, y] : s_creepStart)
			out << fmt::format("achievement-creep {:.0f} {:.0f}\n", x, y);
}

void setFromCreatures2(bool yes) {
	s_fromC2 = yes;
}

void setEdenMap(bool yes) {
	s_edenMap = yes;
}

void afterLoad() {
	if (engine.version != 2 || !world.history)
		return;
	s_loaded = true;
	struct WelcomeBack {
		~WelcomeBack() {
			if (s_fromC2)
				award("welcome_back", "", "");
			s_fromC2 = false;
		}
	} welcome;
	readBook();
	world.history->censusNow();
	if (s_haveRecord) {
		// (its life log was looked at up to the save)
		s_lifeSeen = world.history->lifelog.size();
		return;
	}
	// new to achievements: credit what its records prove (quietly), then
	// one notice for them all
	s_since = world.worldtickcount;
	s_quiet = true;
	s_foundNow = 0;
	for (size_t i = 0; i < world.history->lifelog.size(); i++)
		lookAtLife(world.history->lifelog[i]);
	for (auto& [mon, m] : world.history->all())
		for (auto& e : m.story)
			lookAtStory(mon, e);
	lookAtWorld();
	s_quiet = false;
	s_lifeSeen = world.history->lifelog.size();
	if (s_foundNow > 0) {
		lifeLogEntry n;
		n.kind = lifeLogEntry::achievement;
		n.tick = world.worldtickcount;
		n.name = fmt::format("{} found", s_foundNow);
		n.cause = fmt::format("{} achievement{} found already true in this world's records.", s_foundNow, s_foundNow == 1 ? "" : "s");
		world.history->lifelog.push_back(n);
		world.history->notices.push_back(n);
		s_lifeSeen = world.history->lifelog.size();
		if (s_chime)
			s_chime();
	}
	if (watching())
		fmt::print("* ACHIEVEMENTS: tracking begins at tick {}; {} already true\n", s_since, s_foundNow);
	checkKeeper();
}

void tick() {
	if (!s_loaded || !world.history || world.history->quiet)
		return;
	// developer aid: OPENC2E_TEST_ACHIEVEMENT=key[,key...] at world tick 30
	if (static const char* t = std::getenv("OPENC2E_TEST_ACHIEVEMENT"); t && world.tickcount == 30) {
		std::stringstream ss(t);
		std::string k;
		while (std::getline(ss, k, ','))
			award(k, world.selectedcreature ? world.history->findMoniker(AgentRef(world.selectedcreature)) : "", "a test");
	}
	// what was logged since
	auto& log = world.history->lifelog;
	if (s_lifeSeen > log.size())
		s_lifeSeen = log.size();
	while (s_lifeSeen < log.size()) {
		size_t i = s_lifeSeen++;
		if (log[i].kind != lifeLogEntry::achievement)
			lookAtLife(log[i]);
	}
	if (world.tickcount >= s_nextPlaces) {
		s_nextPlaces = world.tickcount + 20;
		lookAtPlaces();
	}
	// what the world is now, once a minute
	if (world.tickcount >= s_nextPoll) {
		s_nextPoll = world.tickcount + 600;
		lookAtWorld();
	}
}

const Earned* earned(const std::string& key) {
	auto it = s_earned.find(key);
	return it == s_earned.end() ? nullptr : &it->second;
}

int progress(const std::string& key) {
	if (s_earned.count(key))
		if (const Def* d = find(key))
			return d->target;
	auto it = s_count.find(key);
	return it == s_count.end() ? 0 : it->second;
}

int earnedCount() {
	return (int)s_earned.size();
}

int alreadyTrueCount() {
	return (int)std::count_if(s_earned.begin(), s_earned.end(), [](auto& p) { return p.second.alreadyTrue; });
}

int secretsHidden() {
	int n = 0;
	for (auto& d : table())
		if (d.secret && !s_earned.count(d.key))
			n++;
	return n;
}

bool tracking() {
	return s_loaded;
}

unsigned int since() {
	return s_since;
}

// ---- what happens ------------------------------------------------------------------

void note(const std::string& key, const std::string& mon, const std::string& detail) {
	if (!s_loaded || (world.history && world.history->quiet))
		return;
	const Def* d = find(key);
	if (!d) {
		if (watching())
			fmt::print("* ACHIEVEMENT: no such key {}\n", key);
		return;
	}
	if (d->target > 1)
		count(key, mon);
	else
		award(key, mon, detail);
}

void noteItem(const std::string& key, const std::string& item, const std::string& mon) {
	if (!s_loaded || item.empty())
		return;
	const Def* d = find(key);
	if (!d || s_earned.count(key) || TestCreatures::is(mon))
		return;
	auto& set = s_items[key];
	if (!set.insert(item).second)
		return;
	if (watching())
		fmt::print("* ACHIEVEMENT {}: {} ({} of {})\n", key, item, set.size(), d->target);
	count(key, mon, (int)set.size());
}

void noteStory(const std::string& mon, const storyEntry& e) {
	// (nothing the Breed Builder's test creatures do, or have done to them, counts)
	if (!s_loaded || !world.history || world.history->quiet || TestCreatures::is(mon) || TestCreatures::is(e.other))
		return;
	lookAtStory(mon, e);
}

void ate(Agent* food, Agent* eater) {
	if (!s_loaded || !food || !eater)
		return;
	std::string mon = world.history->findMoniker(AgentRef(eater));
	// held in the hand, or just dropped onto an unconscious one by it
	if (food->carriedby && food->carriedby.get() == (Agent*)world.hand())
		award("hand_to_mouth", mon, "");
	if (auto* sk = dynamic_cast<SkeletalCreature*>(eater); sk && sk->stretchedOut() && sk->livesUnderWater())
		award("catch_of_the_day", mon, "");
	if (food->genus == 25 && food->species == 149)
		award("bad_apple", mon, "");
	if (food->genus == 25 && food->species == 210) // (the desert bloom's barrel cactus: its fruit is the cactus's)
		award("prickly_treat", mon, "");
	if (food->genus == 12 && food->species >= 201 && food->species <= 203) {
		static const char* const names[] = {"cough syrup", "fever drops", "a painkiller"};
		noteItem("well_stocked", names[food->species - 201], mon);
	}
}

void noteStruckEgg(const std::string& genomeName) {
	if (!genomeName.empty())
		s_struckEggs.insert(genomeName);
}

// ---- the book -----------------------------------------------------------------------

int dateOrder(const std::string& date) {
	std::istringstream l(date);
	int day = 0, year = 0;
	std::string month;
	if (!(l >> day >> month >> year))
		return 0;
	for (int m = 0; m < 12; m++)
		if (month == MONTHS[m])
			return year * 10000 + (m + 1) * 100 + day;
	return 0;
}

const std::map<std::string, BookEntry>& book() {
	readBook();
	return s_book;
}

bool bookWritable() {
	static bool w = !developerSwitches();
	return w;
}

// ---- the interface -------------------------------------------------------------------

std::string worldName() {
	return engine.currentworld.empty() ? std::string("this world") : engine.currentworld;
}

void setKitOpener(void (*open)(const std::string&)) {
	s_kitOpener = open;
}

void openKitAt(const std::string& key) {
	s_kitRequest = key;
	if (s_kitOpener)
		s_kitOpener(key);
}

std::string takeKitRequest() {
	std::string k = s_kitRequest;
	s_kitRequest.clear();
	return k;
}

void setChime(void (*chime)()) {
	s_chime = chime;
}

} // namespace Achievements
