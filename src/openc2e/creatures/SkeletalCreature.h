/*
 *  SkeletalCreature.h
 *  openc2e
 *
 *  Created by Alyssa Milburn on Thu 10 Mar 2005.
 *  Copyright (c) 2005-2006 Alyssa Milburn. All rights reserved.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Lesser General Public License for more details.
 *
 */

#pragma once

#include "Pigment.h"
#include "HandSwing.h"
#include "CreatureMind.h" // FlightPerch
#include "BreedTraits.h" // FlightPictures
#include "SwimPhysics.h"

#include "AnimatablePart.h"
#include "CreatureAgent.h"
#include "common/Color.h"
#include "fileformats/attFile.h"
#include "fileformats/genomeFile.h"

#include <cassert>
#include <memory>
#include <vector>

class creaturesImage;

class SkeletalCreature : public Agent, public CreatureAgent {
  public:
	bool mouthUnderWater() const override;

  protected:
	class SkeletonPart* skeleton;

	unsigned int ticks; // TODO: unnecessary?

	unsigned int posedirection;
	unsigned int pose[17];
	unsigned int sideAngle[17] = {}; // each part's angle (0-3) when last posed: C1 and C2's front and back pictures have none (PoseTurn.h)
	unsigned int facialexpression;
	unsigned int pregnancy;
	bool eyesclosed;
	// blinking: drawn with the eyes shut for a moment every few seconds
	// (only the head picture; the eyes-closed state for sleep is apart)
	int blinkwait = 40, blinkticks = 0;

	bool calculated;
	int oldfootx, oldfooty;
	int lastgoodfootx, lastgoodfooty; // TODO: sucky code
	// walks pushed back by a wall (C2): how many so far, and the way it was
	// walking the last time (10 west, 11 east), for the mind
	unsigned int walledCount = 0;
	int walledDir = 0;
	// ticks in a row with its foot in no room (rescueLost)
	unsigned int lostTicks = 0;
	bool rescueLost(int footpart);
	int fallStuck = 0; // ticks falling without moving (part of its box in rock): eased sideways
	// Falls of its own (owner, 2026-11-13: creatures should learn not to walk
	// off ledges): a fall it walked into, not one from the hand, a vehicle or
	// a script, hurts on landing by the height fallen (dry landings only)
	bool fallTracking = false, fallOwn = false;
	float fallTopY = 0;
	unsigned int lastHeldTick = 0, lastScriptMoveTick = 0;
	// (checkHeld: how long a held creature has gone unmoved by any script)
	unsigned int heldStillTicks = 0;
	void checkHeld();
	unsigned int lastCarriedTick = 0; // (carried, by the hand or another: not riding a vehicle)
	void landed(float height);
	bool downfoot_left;
	std::shared_ptr<class Room> downfootroom;

	creatureAppearanceGene* appearancegenes[6];
	std::map<unsigned int, creaturePoseGene*> posegenes;
	std::map<unsigned int, creatureGaitGene*> gaitgenes;

	std::shared_ptr<creaturesImage> images[17];
	float partk[17] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}; // each part's growth scale (stage growth)
	std::vector<std::string> drawnLooks; // (looksDrawn)
	// for recolour: each part's picture, and the looks and the head's steps,
	// as skeletonInit had them before colourByEvents
	std::array<std::shared_ptr<class creaturesImage>, 17> beforeWeather;
	std::vector<std::string> earlyLooks;
	size_t headStepsBefore = 0;
	unsigned breedFilesDrawn = 0;
	void colourByEvents(int i, char x);
	void mutePart(int i, float grey, float lift);
	void tingePart(int i, int r, int g, int b, float amount);
	void drewLook(const char* what);
	bool oldWithoutArt = false; // old, and its breed has no old-age pictures (a lighter grey; skeletonInit)
	std::shared_ptr<creaturesImage> headSource; // (headSourceSprite)
	struct HeadStep {
		bool tinge; // a tinge (amount a toward colour b, c, d), else muted (grey a, lift b)
		float a, b, c, d;
		Pigment::Tint pigment = {}; // or, when there is any, its pigment genes
		bool snow = false; // or an albino's snow-white coat
	};
	Pigment::Tint pigment; // its pigment genes' tint, as last drawn (tintDrawn)
	std::vector<HeadStep> headSteps; // the colour steps on the head's picture, in order
	int greenEyesFrom = -1; // a hive queen's green eyes (HiveQueen.h): the first step that colours them, -1 for none
	attFile att[17];
	// starfreckle (Starfreckle.h): its strength (0, 0.5, 1), each part's glow
	// picture and the eyes', the surge now (0-1), its achievement noted, and
	// whether this drawing notes the glow
	float freckleK = 0, freckleSurge = 0;
	std::shared_ptr<creaturesImage> freckleGlow[17], freckleEyes;
	bool freckleSurgeNoted = false, freckleDrawing = false;
	void noteFreckles(int part, unsigned int frame, int px, int py);
	void noteFreckleHalo(int xoffset, int yoffset);

	int width, height, adjustx, adjusty;
	int drawnwidth = 50, drawnheight = 100;
	int partx[17], party[17];

	// Smooth movement (SmoothMovement.cpp): drawn between poses. C2 only, and
	// drawing only: pose[], partx[] and the rest are the creature's as before.
	struct Glide {
		bool have = false; // `to` and `dir` are its latest pose
		bool pending = false; // between begin and end of a pose change
		float from[14] = {}; // each part's pose as drawn when the change began
		unsigned int to[14] = {}, dir = 0;
		float start = 0, length = 0; // in world ticks (length 0: not gliding)
		unsigned int changed = 0; // the tick of the latest change
		int foot = 11; // the foot that stood on the ground
		float footx = 0, footy = 0; // and where it was drawn
		bool settled = true; // off is known
		float offx = 0, offy = 0; // how far that foot was drawn from where it is now
		float evenFrom = 0, evenTo = 0; // how far across it is drawn to even out its walk
		float originx = 0, originy = 0; // the creature's x and y as drawn when the change began
	} glide;
	// its walk's cycle: how far to draw the body, at each pose, from where
	// the pose puts it, for an even speed
	struct WalkCycle {
		creatureGaitGene* gene = nullptr;
		unsigned int dir = 0;
		int size = 0;
		bool usable = false; // built from the poses (not for a gait it cannot read, or facing in or out)
		float even[8] = {};
		int stance[8] = {}; // the foot to keep planted from each pose to the next: 11 left, 12 right, 0 the lower
		float step[8] = {}; // how far the body moves (east +) from each pose to the next
		float lowerStep[8] = {}; // ... forward, were the lower foot planted
		float otherStep[8] = {}; // ... forward, were the higher foot planted
		float heights[8] = {}; // how far apart the feet are in height at each pose
	} walkCycle;
	WalkCycle walkCycleOf(creatureGaitGene* gene, unsigned int dir, bool stanceFix) const;
	bool readWalkCycle(); // walkCycle, built for the current gait and facing; false if it cannot be
	int gaitStep = -1; // the step of the gait whose pose is being set (gaitTick), else -1
	float evenWalk();
	float evenNow() const;
	void glideBegin(); // the pose has changed, the skeleton has not yet
	void glideEnd(); // the skeleton is the new pose's
	void glideSettle(); // the change's other effects (the foot snapped to its floor) are done
	float glideShare() const; // how far through it is, 0-1 (1: not gliding)
	void attachmentBetween(int part, int id, float p, float& ox, float& oy) const;
	float turnBetween(int part, float p, int& frame) const;
	bool drawnSkeleton(float poses[14], float jx[14], float jy[14], float& bx, float& by) const;
	// wet: drawn with the soaked tint, as render's own drawing is (drawPart)
	bool renderGliding(class RenderTarget* renderer, int xoffset, int yoffset, bool wet);
	// one part's picture, with the soaked tint when wet. Both ways of
	// drawing a creature use it: drawn without it, a creature under water
	// lost its tint whenever smooth movement eased a pose change (Caitlin,
	// 2026-12-18).
	void drawPart(class RenderTarget* renderer, const std::shared_ptr<creaturesImage>& image, unsigned int frame, int px, int py, const struct RenderOptions& opts, bool wet);

	std::string dataString(unsigned int _stage, bool sprite, unsigned int dataspecies, unsigned int databreed);

	// C2 swimming (Swimming.cpp): each part's pictures turned in quarters
	// (from swimBase; the body's after each pregnancy's set), and what
	// each part could show in a swim pose: its pose, the way its joint line
	// points (degrees: 0 east, 90 down), whether it is a picture as drawn,
	// and the picture it is turned from
	bool swimFramesMade = false;
	unsigned int swimBase[14] = {}, swimSets[14] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
	float swimSoleTurn[14][8] = {}; // (a foot: from its joints' axis to its sole, heel to toes, by picture)
	struct SwimChoice {
		unsigned int row;
		float axis;
		bool native;
		unsigned int src;
		bool eighth = false; // (a foot turned by an odd eighth: under water only)
		bool flight = false; // (the body's, with its wings open: in the air only)
	};
	std::vector<SwimChoice> swimChoices[14];
	void makeSwimFrames();
	// A breed made in Zeetures can have ten more pictures of its body, shown
	// only while it flies on wings on its body (BreedTraits::FlightPictures).
	// They are the body's frames from flightAt (0: it has none), and rows
	// FLIGHT_ROW on of its joints, in the order of the usual ten.
	static constexpr unsigned int FLIGHT_ROW = 40;
	unsigned int flightAt = 0;
	static bool flightRow(int part, unsigned int row) { return part == 0 && row >= FLIGHT_ROW && row < FLIGHT_ROW + 10; }
	void addFlightPictures(const std::vector<BreedTraits::FlightPictures>& positions, int beat);
	// Its wings beat if there are more positions of them: ten more pictures
	// each, after the first ten. Only the picture drawn changes, put so that
	// its joints are where the first position's are; the pose, the bounds,
	// and all that hangs from the body go by the first alone.
	unsigned int wingPositions = 0; // (with the first; 0: no such pictures)
	int beatSpeed = 1; // (BreedTraits::Traits::wingBeat)
	std::vector<std::array<int, 2>> wingShift; // for each picture, from where the first position's would be
	bool isFlightFrame(unsigned int frame) const { return flightAt && frame >= flightAt && frame < flightAt + 10 * wingPositions; }
	// the picture for a row of a part at that time (ticks), and how far it is
	// moved: pictureFrame's, but for wings that beat
	unsigned int beatingFrame(int part, unsigned int row, double ticks, int& dx, int& dy) const;
	double wingTicks() const; // now, as it is drawn
	// how far the picture drawn reaches past its bounds, with its wings open
	int flightReach() const;
	unsigned int swimPick(int part, float deg, bool east, int lock, int notch, float elbow = -1, float slack = 10, bool eighths = false) const;
	bool footByLeg(int foot, bool east, float& want) const; // (a foot under water, by its knee)
	bool swimDemoTick(); // developer aid (OPENC2E_SWIM_DEMO)
	bool swimTick(); // physicsTick, while it swims: true when it moved it
	void stopSwimming(const char* why, float floorY = -1, float standX = 0); // standing (on that floor at that x, or where it is)
	struct WaterColumn {
		float surface = 0, bed = 0;
		float gap = 0; // how far the surface painted lies under the water room's top (PaintedWater.h): the banks and ledges are looked for from the top
		bool open = false; // air above the surface (not a ceiling): only there does it float and paddle (under a ceiling it dives: diveTick)
		std::shared_ptr<Room> room; // the water room at (x, y)
	};
	static bool waterColumn(float x, float y, WaterColumn& c);
	bool swimPassable(float fromX, float toX, float y, float surface) const;
	float ledgeAt(float x, const WaterColumn& c, float reach) const; // a floor to climb out onto at x, or -1
	SwimPhysics::Skill& swimSkill(); // its own (oldCreature's), or a skilled one's
	void swimLearnTick(float moved, bool under); // learning while it swims, and others' from watching
	void swimLearnExit(float x, float y); // its way out (and its watchers')
	static bool groundAt(float x, float y);
	void lookForWayOut(const WaterColumn& here);
	// diving (phase 2): the way through the water from (x, y) to air (gx < 0)
	// or to (gx, gy): the points to pass (doorways, then the end), and its
	// length; false if there is none
	bool swimRoute(float x, float y, float gx, float gy, std::vector<std::pair<float, float>>& points, float& length) const;
	bool swimmableFrom(const std::shared_ptr<Room>& here, float x, float y) const;
	// C2 flight (Flying.cpp): the ways through the air from a point, by room
	// (Flying.cpp's list of dry rooms): how far, through which doorway, up
	// how much on the way
	struct FlightField {
		bool made = false;
		unsigned int tick = 0, generation = 0;
		float x = 0, y = 0;
		std::vector<float> dist, px, py, up;
		std::vector<int> prev;
	};
	mutable FlightField flightWays;
	const FlightField& flightField(float x, float y) const;
	void setFlyPose(int which, bool east, int ticks);
	void stopFlying(const char* why, bool landed);
	void comeDown(const char* why);
	bool airFits(float nx, float ny) const;
	void flyLearnTick();
	void placeFlier();
	bool flyTick(); // physicsTick, while it flies: true when it moved it
	bool renderFlying(class RenderTarget* renderer, int xoffset, int yoffset, bool wet);
	// a flier's parts `t` of the way (0-1) from the pose it was in to the one
	// it is in, the middle of its body at (ox, oy), in the order they are
	// drawn: each part's picture, turned by `step` TURN_STEPs about its joint,
	// which is at (cx, cy) in the picture and goes to (sx, sy)
	struct PartBetween {
		int part = 0;
		unsigned int row = 0;
		int step = 0, sx = 0, sy = 0, cx = 0, cy = 0;
	};
  public:
	static constexpr float TURN_STEP = 5.0f * 3.14159265f / 180.0f; // turned pictures are made 5 degrees apart

  protected:
	void flyingBetween(float t, float ox, float oy, std::vector<PartBetween>& out) const;
	// C2 hopping (Hopping.h, Hops.cpp): the hop it is making instead of a
	// walk's steps, and how far above where it is it is drawn
	struct Hop {
		bool on = false, inAir = false, east = true, leftLeads = true;
		bool go = false; // (as of the last tick that asked) it means to walk, and may
		int kind = 0, stage = 0, ticks = 0, wait = 0; // the pose on the ground or in the air it is in, for how long
		int at = 0, airTicks = 1, idle = 0;
		float length = 0, high = 0, credit = 0;
		unsigned int posed[14] = {}, bumps = 0;
		float liftFrom = 0, liftTo = 0, liftBend = 0; // over the tick after liftAt
		unsigned int liftAt = 0;
		bool styleKnown = false; // (hopStyle)
		int style = 0;
		float power = 1;
		unsigned int styleAt = 0;
	} hop;
	int hopStyle();
	void hopAhead(bool east, float want, float& clear, bool& drop) const;
	void setHopPose(int which);
	float hopHeight(int which) const;
	bool hopStart();
	bool hopTick();
	void hopEnd(const char* why);
	void hopStand();
	bool diveTick(const WaterColumn& c, bool awake, float floatLine); // one tick under water: false when it is back at the surface
	// the picture frame drawn for a part in a pose (pregnancy, eyes, face,
	// a turned picture)
	unsigned int pictureFrame(int part, unsigned int p) const;
	// the parts in the order they are drawn
	const unsigned int* drawOrder(unsigned int buf[17]) const;

	unsigned int gaiti = 0; // (was left unset: a fresh or loaded creature read its gait gene past its 8 poses once)
	float paceCredit = 0; // C2: walking pace by life stage (stagePace)
	int approachUnid = -1, approachTurns = 0; // approaching: what, and how often it has turned back for it lately
	unsigned int approachTurnedAt = 0;
  public:
	static float stagePace(int stage);
	// how much a part's pictures, found at `foundstage`, are scaled to show
	// that breed at `stage` (its growth, and a young one's proportions)
	static float growthOf(char part, int species, bool female, int breed, int foundstage, int stage);
	// C2: what its walking pace is made of now, each a factor of the usual
	// pace (1: no change): its life stage, its Energy trait, Cryolab and
	// lightning traits (Quick-footed, Dazed, Giant), its health (dazed, its
	// brain's age) and the weather (a heatwave, a windstorm). walkSteps
	// walks at total(); the Health Kit's Body tab shows each.
	struct Pace {
		float age = 1, energy = 1, traits = 1, health = 1, weather = 1;
		float inherited = 1; // (Inbreeding.h)
		float coat = 1; // (CoatEffects.h)
		float total() const { return age * energy * traits * health * weather * inherited * coat; }
	};
	Pace paceNow();
	// how big it is drawn, whatever its pose: its body's and head's pictures'
	// average frame size, each by its growth scale (its life stage; Giant or
	// Tiny in it). The Health Kit's Body tab compares creatures by it.
	float drawnSize() const;

  protected:
	float nextStepIn = 0; // while a walk's step is taken: ticks until its next (0: not a step)
	bool walkSteps(float share);
	// C2: a walk's stride, the feet's distance apart as its weight goes onto
	// the front one (0: none seen yet), and whether the next step would put
	// that foot past the end of its floor over a drop (walkOffIsDropWall)
	float walkStride = 0;
	unsigned int dropEdgeTick = 0; // (the last tick it stopped so: OPENC2E_WATCH_ROOMS says when it begins)
	int dropEdgeBumpTick = -1000; // (the last bump it counted for the mind)
	bool dropEdgeStop();
	void watchWalk(const char* when); // developer aid (OPENC2E_WATCH_WALK)

  public:
	void reportGaits(); // developer aid (OPENC2E_REPORT_GAITS)

  protected:
	void stepTiredness();
	creatureGaitGene* gaitgene;

	std::pair<int, int> getCarryPoint();
	bool carriedFront = false; // as last sorted for drawing

	void physicsTick();
	void snapDownFoot();

	void gaitTick();

	void processGenes();

	creatureAppearanceGene* appearanceGeneForPart(char p);
	std::shared_ptr<creaturesImage> tintBodySprite(std::shared_ptr<creaturesImage>);

	Agent* getAgent() { return this; }

  public:
	SkeletalCreature(unsigned char _family);
	virtual ~SkeletalCreature();

	void render(RenderTarget* renderer, int xoffset, int yoffset);
	// smooth movement: on or off (off in C1 and C3, and at a creature frame
	// rate of 5, the game's own)
	static bool smoothMovement();
	static void setSmoothMovement(bool on);
	// View > Creature Frame Rate: 5, 10, 15, 20, 30 or 60 a second (saved)
	static int creatureFrameRate();
	static void setCreatureFrameRate(int rate);
	// drawn steps per world tick (0: every frame drawn), and the part of this
	// tick to draw creatures at, stepped to match (may be a little below 0)
	static float glideSteps();
	static void setGlideSteps(float steps);
	static float drawnTickFraction();
	// how far it is drawn now from where it is: its corner (what floats on
	// it), its head, the thing it carries; false: where it is
	bool drawnShift(float& dx, float& dy) const;
	bool drawnHeadShift(float& dx, float& dy) const;
	bool drawnCarryShift(float& dx, float& dy) const;
	// its neck as drawn, in the world, for a camera that follows it
	bool drawnNeck(float& nx, float& ny) const;
	virtual int handleClick(float, float);
	int partUnder(float wx, float wy); // the body part drawn at a world point, or -1
	static bool bodyOrLeg(int part); // the body, a thigh, shin or foot (spank, push)

	void skeletonInit();
	// its colors alone again: damp, frosted, or lit (see SkeletalCreature.cpp)
	void recolour();
	// A creature brought back at an age it reached before (a saved
	// world) grows up again from a baby, for its genes; its pictures were
	// found, mended, and colored at every age on the way, and thrown away:
	// most of a crowded world's loading (performance, 2026-12-24). Set
	// before finishInit, they wait for bodyNow, at the age it stops at.
	// Until then it has no pictures: nothing may draw, tick, or measure it.
	bool bodyWaits = false;
	void bodyNow();
	// developer aid (the director's "freckle" cue): starfreckle's surge held
	// at f (0-1), or left to its feelings again (-1)
	void holdFreckleSurge(float f) { freckleHold = f; }
	float freckleSurgeNow() const { return freckleSurge; }
	float freckleHold = -1;
	void recalculateSkeleton();
	// the appearance gene expressed for a body part (0 head, 1 body, 2 legs,
	// 3 arms, 4 tail), or null
	creatureAppearanceGene* appearanceGene(int part) { return part >= 0 && part < 6 ? appearancegenes[part] : nullptr; }

	unsigned int getPose(unsigned int i) { return pose[i]; }
	// C2: posed swimming (Swimming.cpp): the surface's dog paddle or the
	// stroke under water (frame: its step of the cycle; pitch: degrees,
	// nose down +, the stroke turned to it), facing east or west. The
	// middle of the body stays where it was. swimEnd: a pose set after it
	// is an ordinary one again.
	struct Swim {
		bool on = false, surface = false;
		int frame = 0;
		float pitch = 0;
	} swim;
	void setSwimPose(bool surface, int frame, float pitch, bool east, int climbPose = 0); // (climbPose: one of the climbing-out poses, Swimming.cpp)
	bool climbTick(); // one tick of climbing out (water.climb >= 0)
	void startClimb(float ledge, float front, float dir, float surface); // climbing out onto the floor at `ledge` from the water's edge at `front`
	bool amphibianHopOut();
	bool amphibianHopIn(); // an amphibian walking the bed against a wall with a ledge above the water: hopping out
	int climbShotFrame = 0, climbShotsLeft = 0; // (developer aid: OPENC2E_SHOT_CLIMBS)
	unsigned int hopWalledSeen = 0, hopInAgain = 0; // (walledCount when amphibianHopOut last looked)
	bool walksTheBed(); // a creature that breathes water: walking the bed this while, not swimming
	// a fish's tail drawn as the legs (owner, 2026-12-16: "MerNorns should
	// never walk on the seabed--they should always swim ... for any creature
	// that has the MerNorn lower half", crossbreeds too): it always swims,
	// never walks the bed, and has legs on land (landLegsTick)
	bool hasTail() const { return tailLegs; }
	void landLegsTick(); // one with a land form (an adult MerNorn): legs out of the water, its tail in it
	int landLegs = -1; // (-1 none; 0 its tail; 1 legs)
	// whether its own leg pictures draw a fish's tail (tailInLegs, read at
	// skeletonInit from the pictures its genes give it, not the land legs)
	bool tailLegs = false;
	unsigned int landLegsFor = 0; // ticks the other form has been called for
	bool grewLegs = false; // has grown legs on land (Achievements: ebb_and_flow)
	bool hatchedInWater = false; // a baby that breathes only air, hatched in it and not yet on land (Achievements: in_at_the_deep_end)
	unsigned int bedSpellUntil = 0;
	bool bedWalking = false;
	// C2 swimming, phase 1 (Swimming.cpp, SwimPhysics.h): in deep water it
	// floats, its head above the surface, and paddles (to the nearest way
	// out unless its mind has it going for something), climbs out onto a
	// ledge within reach, and stands where the water is shallow. Moved by
	// the middle of its body (x, y), not by its feet.
	struct Water {
		bool on = false;
		float x = 0, y = 0, vx = 0, vy = 0;
		bool east = true;
		unsigned int since = 0; // the tick it went in
		unsigned int afloat = 0; // ticks in the water this time (it tires: SwimPhysics::ridesLow)
		unsigned int watchedAt = 0; // the tick others last learned from watching it
		// what its mind would have it do (set by tick: the walk's way, -1
		// west, 1 east, 0 none; and whether that is toward something)
		int wish = 0;
		bool wishApproach = false;
		// the nearest way out, looked for every few ticks: its way (0: none
		// found) and x
		int outWay = 0;
		float outX = 0;
		bool outWest = false, outEast = false; // a way out noticed on that side (crossing on purpose)
		unsigned int outLooked = 0;
		// climbing out: ticks done of `climbTicks`, from and to (the middle
		// of its body), and the floor and x it stands on at the end
		int climb = -1;
		float fromX = 0, fromY = 0, toX = 0, toY = 0, floorY = 0, standX = 0;
		// how (owner, 2026-12-15: the glide was "smooth and weird"): 0 the
		// glide, 1 hopping out (amphibians: after `riseTicks` kicking up to
		// the surface from the bed), 2 hauling out (grab, pull, knee; a weak
		// swimmer may slip back); not trying again before `climbAgain`
		int climbStyle = 0, riseTicks = 0;
		bool slips = false;
		unsigned int climbAgain = 0;
		// under water (diving, phase 2): its pitch (degrees, nose down +),
		// whether it is making for air (its breath says so: until it has
		// breathed again), and ticks under this time
		bool under = false;
		float pitch = 0;
		bool toAir = false;
		unsigned int underTicks = 0;
		// what it last dived for (its UNID, for the watch), what its mind
		// last went for under water and when (the mind's wish comes and goes
		// from tick to tick), and when it last reckoned the way to air
		int diveFor = -1;
		AgentRef wanted;
		unsigned int wantedAt = 0;
		unsigned int airLooked = 0;
		float airStraight = 0, airWay = 0;
		bool fromTop = false; // has been at the surface this swim (Achievements: full_fathom_five)
		bool noAir = false; // no way through the water to air, when last looked
		// the middle of its body when this tick began (gliding between ticks)
		float tickX = 0, tickY = 0;
		// one at home under water (livesUnderWater): the depth it keeps to, a
		// share of the way from the surface to the bed (0: at the surface),
		// about what x, and until when; whether its mind was sending it somewhere last tick
		float keeps = -1, keepsX = 0;
		unsigned int keepsUntil = 0;
		bool sent = false;
	} water;
	// a creature whose genome breathes water: it stays under, rests on the
	// bed, and goes in under ceilings (not one lent it by the lightning,
	// which passes)
	bool livesUnderWater();
	bool leftInWater(Agent* vehicle); // ... and in it now, and not making for that vehicle
	// the water rooms it could swim to from where it is, each with a place
	// in it (for its mind: MindPerception::waterRooms)
	void swimmableRooms(std::vector<WaterRoomNear>& out);
	std::vector<WaterRoomNear> waterRoomsKnown;
	unsigned int waterRoomsLooked = 0;
	static bool underSurface(float x, float y); // in a water room, and not in the air painted at the top of one
	bool swimming() const { return water.on; }
	// where the middle of a swimmer's body is
	std::pair<float, float> swimmingAt() const { return {water.x, water.y}; }
	// (taken out of the rock: its swim would put it back)
	void endSwim(const char* why) { stopSwimming(why); }
	// C2 flight (Flying.cpp): moved by the middle of its body, from floor to
	// floor: it crouches, climbs to topY, hovers (not on body wings),
	// travels by `points` (the doorways to pass) to over its landing, comes
	// down and lands
	struct Air {
		bool on = false;
		enum Phase { CROUCHING, CLIMBING, HOVERING, TRAVELLING, DESCENDING, LANDING } phase = CROUCHING;
		int style = 0; // Flight::Style
		float power = 1; // 0.5 one copy of the gene, 1 two
		float x = 0, y = 0, vx = 0, vy = 0, tickX = 0, tickY = 0;
		bool east = true;
		float stand = 0; // from the middle of its body to the soles of its feet
		float fromX = 0, fromY = 0, goalX = 0, goalY = 0, topY = 0, floorY = 0; // (fromY, goalY, floorY: floors)
		std::vector<std::pair<float, float>> points;
		size_t at = 0;
		unsigned int since = 0, beatFrom = 0;
		int count = 0, stuck = 0;
		float best = 1e9f;
		bool tired = false, replanned = false, homeward = false;
		// the weather (FlightWeather.h): shaking the water off, ticks left;
		// circling up on warm air, about where and from how high; how much of
		// its strength it had; the most of each kind of weather met; how far
		// it has flown into a hard wind; whether it set off from the open with
		// a storm coming; hit by lightning; gone down early out of a storm
		int shaking = 0;
		bool circling = false;
		float circleX = 0, circleFrom = 0, strengthAt = 1, upwind = 0;
		std::array<float, 5> met{};
		bool stormBehind = false, struck = false, cautious = false, underRainbow = false;
		// its pose: the parts' pictures it is easing from, since when and for
		// how many ticks; wings for arms are never eased
		unsigned int from[14] = {}, posed[14] = {}, posedAt = 0;
		int poseKey = -1, poseTicks = 0;
		bool wingsSnap = false;
		bool slow = true; // along slowly, and so upright (FlightPhysics::slowly)
	} air;
	bool flying() const { return air.on; }
	bool hopping() const { return hop.on; }
	float hopLift() const; // px above where it is that it is drawn, in a hop
	struct FlightWay {
		std::vector<std::pair<float, float>> points;
		float floorX = 0, floorY = 0, length = 0, up = 0, effort = 0;
	};
	bool canFly(const char** why = nullptr) const;
	bool flightWay(float gx, float gy, FlightWay& way) const; // to the floor under (gx, gy)
	void flightPerches(std::vector<FlightPerch>& out) const;
	void showFlight(float fromX, float fromY, float toX, float toY); // (to those watching)
	bool takeOff(float gx, float gy, const char* why, bool homeward = false);
	void struckInFlight(); // (lightning found it in the air: Weather.cpp)
	unsigned int carriedTick() const { return lastCarriedTick; } // (last carried, by the hand or another)
	bool swimPosed() const { return swim.on; } // (drawn in a swim pose: swimming, or the swim demo)
	// deep water at (x, y) (or a little below): its surface, and whether
	// there is air above it (for the mind: what lies in the water)
	static bool deepWaterAt(float x, float y, float& surface, bool& open);
	// phase 3, looks (Swimming.cpp): where the water's surface is at it (-1:
	// not in water), worked out each tick; how far it is drawn from where it
	// is, gliding between ticks while it swims; and its ripples and splashes
	float waterLine = -1;
	// the soaked tint: a light blue-green all over, from swimming or going
	// under until dry again (soakTint), eased in over a few ticks and, out
	// of the water, fading with Weather's wetness (tintShown 0-1). It was
	// drawn below the surface line only, whose changes made a creature
	// flash; owner, 2026-12-18: "there's no reason for creatures to have
	// some body parts "wet" (i.e., tinted) vs. others not", and of four
	// looks tried, a lighter blue-green all over.
	float tintShown = 0;
	bool soakTint = false;
	void updateWaterLine();
	void watchWaterLine(float before); // (OPENC2E_WATCH_TINT)
	bool swimGlide(int& gx, int& gy) const;
	struct SwimFx {
		struct Ripple {
			float x, y, size, born; // born: game seconds (SwimFx::now)
		};
		struct Drop {
			float x, y, vx, vy, born; // px, px a second (up -)
		};
		std::vector<Ripple> ripples;
		std::vector<Drop> drops;
		unsigned int lastRipple = 0;
	} swimFx;
	static float fxNow();
	void swimRipple(float x, float y, float size);
	void swimSplash(float x, float y, float strength);
	void renderSwimFx(class RenderTarget* renderer, float ox, float oy, bool drops);
	void swimSound(const char* name);
	static void underWaterTint(float depth, struct RenderOptions& o, float amount = 1.0f); // (0 at the surface, 1 deep; amount 0 none, 1 full)
	void swimEnd();
	static int swimCycleLength(bool surface);
	// the middle of its body (between its neck and hips), in the world
	bool bodyMiddle(float& mx, float& my) const;
	// everything posing changes, to put a creature back exactly as it was
	// after posing it for a picture (portraits)
	struct PoseMemo {
		unsigned int pose[17], sideAngle[17], posedirection, facialexpression;
		bool eyesclosed, calculated, downfoot_left;
		int blinkticks, oldfootx, oldfooty, lastgoodfootx, lastgoodfooty;
		int width, height, adjustx, adjusty, partx[17], party[17];
		float x, y;
		Glide glide;
	};
	PoseMemo memoPose() const;
	void restorePose(const PoseMemo& m);
	// poses for a picture without moving: the feet are not kept in place
	void poseInPlace(const std::string& s) {
		calculated = false;
		setPose(s);
	}
	void setPose(unsigned int p);
	void setPose(std::string s);
	void setPoseGene(unsigned int p);
	void setGaitGene(unsigned int g);

	void tick();

	unsigned int getPregnancy() { return pregnancy; }
	void setPregnancy(unsigned int p) {
		assert(p < 4);
		pregnancy = p;
	}
	bool getEyesClosed() { return eyesclosed; }
	void setEyesClosed(bool e) { eyesclosed = e; }
	// (developer aid: a face held for a still picture, no blinking)
	void holdFace(unsigned int e, bool shut) {
		facialexpression = e;
		eyesclosed = shut;
		blinkticks = 0;
	}
	unsigned int getFacialExpression() { return facialexpression; }
	// a C1 norn's head, with every feeling drawn (madeart/c1_faces.cpp)
	bool c1Faces = false;
	void setFacialExpression(unsigned int f) {
		assert(f < 6);
		facialexpression = f;
	}
	// under water its box is its picture's: stretched out, the standing box
	// (50 wide, down to its lower foot) had its middle as much as 110 px from
	// its body's, so it did not know it had come to where it swam (2026-12-26)
	bool stretchedOut() const { return water.on && swim.on && !swim.surface && !air.on; }
	unsigned int getSkelWidth() { return stretchedOut() ? drawnwidth : width; }
	// how wide its picture is in this pose, from its x (its box is a fixed
	// 50 wide; a big grendel is drawn much wider)
	int drawnWidth() const { return drawnwidth; }
	// developer aid: its parts' pictures, frames and growth scales
	std::string describeParts();
	// walks pushed back by a wall so far, and the way of the last (10 west, 11 east)
	unsigned int wallBumps() const { return walledCount; }
	int wallBumpDir() const { return walledDir; }
	unsigned int scriptMoveTick() const { return lastScriptMoveTick; }
	float tickstartx = 0, tickstarty = 0; // where it was when this tick began (smooth drawing of scripted moves)
	unsigned int getSkelHeight() { return stretchedOut() ? drawnheight : height; }

	int attachmentX(unsigned int part, unsigned int id);
	// the middle of the top of the head picture, in world coordinates (for
	// the halo); false when there is no head picture
	bool headTop(float& hx, float& hy);
	// how far below the picture's top the head itself begins, facing as it does now
	int headSpare() const;
	// where a breath bubble's picture (bubs, 32 x 48) goes, in the world
	// (owner, 2026-11-11): 3 px outside the head's visible edge on the side
	// it faces (right facing right or toward the viewer, left facing left
	// or away), level with its snout tip; looking up, as high as the mouth
	// point or a share of the head's height from its top if higher
	bool bubbleSpot(float& bx, float& by);
	// its mouth, in the world, and the way it faces: 1 right, -1 left, 0 toward
	// the viewer; false facing away, or with no head picture
	bool mouthSpot(float& mx, float& my, int& way);
	// its head's pictures (part a, slot 1; frame 8 faces the viewer), for a thought
	// bubble's picture of it
	std::shared_ptr<creaturesImage> headSprite() { return images[1]; }
	// the head's pictures as found for its breed, age and sex (before the
	// growth scaling and the colour steps headSprite has: newborn vivid,
	// old and senile greys, wet, lightning, frost), and one colour taken
	// through those colour steps, as the head is drawn (Creature's View:
	// the eye is read from the first, its colours shown as the second)
	std::shared_ptr<creaturesImage> headSourceSprite() { return headSource ? headSource : images[1]; }
	Color headDrawnColour(Color c, bool eyes = false) const; // (`eyes`: as its eyes are coloured, if those were laid on later)
	bool greenEyed() const { return greenEyesFrom >= 0; }
	// the tint of its pigment genes it was last drawn with (Pigment.h; the
	// Health Kit's Body page)
	const Pigment::Tint& tintDrawn() const { return pigment; }
	// what changes its look besides its breeds' pictures, as skeletonInit
	// last drew it (the Health Kit's Colour section; owner, 2026-12-18:
	// "the Colour section should include anything that changes the
	// appearance of the creature"): for the player, "Soaked: darker until
	// they dry". Read from what was drawn, not from the state, so a look
	// left on by mistake shows here too. The inherited colour morphs are
	// listed apart (Heredity::shownNames), and the soaked tint is drawn as
	// it goes (tintedAllOver).
	const std::vector<std::string>& looksDrawn() const { return drawnLooks; }
	bool tintedAllOver() const { return tintShown > 0 && soakTint; }
	// the push hand: slide along the ground for a few ticks (dir 1 east,
	// -1 west), fast at first, easing off; walls and floors as for walking
	void shove(int dir) {
		shovedir = dir;
		shoveticks = 10;
	}
	int shovedir = 0, shoveticks = 0;
	int attachmentY(unsigned int part, unsigned int id);
	bool isLeftFootDown() { return downfoot_left; }
	bool carriesInFront() const override;
	// for the creature's senses: the room its down foot stands in (null while
	// falling, carried or riding) and the foot's x, wrapped into the map of a
	// wrapping world
	std::shared_ptr<class Room> footRoom() const { return downfootroom; }
	// a script moved it (MVTO, MVBY): its foot room is found afresh where it
	// now stands, not judged as a step from the room it stood in
	void scriptMoved();
	// C2: a script holds it (FRZN 1, or MOVS 4: carried): it does not walk
	// or fall, and stays where the script puts it (Caitlin, playtesting,
	// 2026-12-11)
	bool heldByScript() const;
	void glideCarried(float dx, float dy); // moved along by a vehicle: where the drawing stands goes too
	// its latest fall of its own: how far, how much it hurt (0-1), where it
	// stepped off (its middle and feet then) and when (0: none yet)
	struct Fall {
		float height = 0, hurt = 0, fromX = 0, fromY = 0;
		unsigned int tick = 0;
	} lastFall;
	// the way its body faces now, in DIRN's terms (0 away, 1 toward the
	// viewer, 2 right, 3 left), from its current pose
	unsigned int facing() const { static const unsigned int dirn[4] = {2, 3, 1, 0}; return posedirection < 4 ? dirn[posedirection] : 2; }
	float footX();
	// C2: its head follows the hand (headFollowsHand): angled up or down
	// toward it each tick while the hand is near and in front, back to the
	// pose's own angle when it goes
	void lookAtHand();
	unsigned int poseHead = 0; // the head's pose as the pose itself set it
	// Holding hands (HandHolding.h). Led: it walks `way` (-1 west, 1 east, 0:
	// it stands, facing east or west) at that share of its pace, whatever
	// its mind would do.
	void setLed(bool on, int way = 0, bool east = true, float pace = 1);
	// ... or, hand in hand, it takes no step of its own, only these with the
	// one it walks with: the pose `step` of its walk `gait`, drawn taking
	// `every` ticks, its neck coming to `neckTo` in the world
	void ledInHand(bool east);
	void directWalk(int way); // (developer aid: it walks that way, whatever its mind would do; 0: it is let be)
	bool directed() const { return led.directed; }
	void stepWith(unsigned int gait, int step, float every, float neckTo);
	// Leading: it slows for the other (and does not hop)
	void setLeading(bool on, float share = 1);
	// Its walk's steps, counted, and the pose of its walk the last one took;
	// every how many ticks they come
	unsigned int walkStepsTaken() const { return stepsTaken; }
	int walkPose() const { return poseShown; }
	unsigned int walkGait() const;
	// Where its neck is across, once its latest step is drawn
	float neckX() const;
	float neckDrawnX() const; // ... and as it is drawn now
	float stepDrawnTicks() const { return glide.length; } // how long its latest step is drawn taking (0: at once)
	// An arm in one of its own sixteen angles (upper * 4 + forearm), the far
	// one or the near one; and where its hands would be then, in the world
	// (withStep: shown with its next step, which is about to come)
	void setArm(bool on, bool farOne = false, int angles = 0, bool withStep = false);
	void tuckFarArm(bool on); // (HandSwing::tucked; with or without the near one held)
	bool armHands(bool farOne, HandSwing::Hand hands[HandSwing::ARMS]) const; // (forward: x in the world)
	// ... and in each step of one of its walks (its forward, as HandSwing has it)
	bool handsInWalk(unsigned int gait, bool east, bool farOne, HandSwing::Walk& walk) const;
	// Dancing (Dancing.h): held still but for these: a pose, drawn taking
	// `over` ticks, the middle of its feet coming to `at` across; and a leap
	void setDancing(bool on);
	void danceTo(const std::string& pose, float over, float at);
	void leap(float height, int ticks);
	float feetMiddle();
	void shutEyes(int ticks) { blinkticks = std::max(blinkticks, ticks); } // (as in a blink)
	bool facesEast() const { return posedirection == 0; }
	bool facesSide() const { return posedirection < 2; }
	bool middleOfBody(float& mx, float& my) const { return bodyMiddle(mx, my); }
	// a step or two that way: a fall of more than `hurts` px, or water it
	// could not manage
	bool hazardAhead(bool east, float hurts);
	// on its way somewhere within the last few ticks (its own mind's walk or
	// approach), and what it approached then (null: nothing)
	bool goingNow() const;
	Agent* goingTo() const;

  protected:
	struct Led {
		bool on = false, east = true, stood = false, stoodEast = true, inHand = false, directed = false;
		int way = 0;
		float pace = 1;
		bool leading = false;
		float held = 1; // (leading: the share of its pace)
	} led;
	struct Dance {
		bool on = false, stepping = false;
		float leap = 0; // px at the top
		unsigned int leapAt = 0;
		int air = 0; // ticks
	} dance;
	struct Reach {
		bool on = false, posed = false, farOne = false;
		int angles = 0;
		int tuck = -1; // the far arm's angles, out of the way (-1: as its pose has it)
		unsigned int own[4] = {}, set[4] = {}; // the arms' poses (REACH_PARTS): its own, and as holding
	} reach;
	unsigned int stepsTaken = 0;
	int poseShown = 0;
	int goingTick = -1000;
	AgentRef goingAfter;
	bool armsOnly = false; // (recalculateSkeleton: the same step, the arms changed)
	void ledTick();
	bool reachRestore(); // its arms as its pose has them (true: they changed)
	void reachNow();
	void glideArms(); // the arms' new angles, in the middle of a step as drawn
	int armPart(bool farOne, bool east) const { return farOne == east ? 4 : 5; } // (the left and right humerus)
	bool turnBody(unsigned int want); // every part turned to face that way (posedirection 0 or 1), angles kept

  public:
	// nursing (Nursing.h): a baby suckling faces its nurser (east or west)
	// and its head bobs between two of its own angles; off, the pose's own
	// head comes back
	void setSuckling(bool on, bool east, bool bob = true); // (bob false: only turned to face, as a nurser is)
	bool isSuckling() const { return suckling; }
	// the picture's width as last drawn (the agent's box is 50 px wide from
	// x; the picture starts at x and can be far wider)
	int pictureWidth() const { return drawnwidth; }
	void suckleTick();
	bool suckling = false, suckleEast = false, suckleBob = true;
	bool headOnHand = false; // the head turned to the hand now
	std::string headState() const; // (developer aid: why the head is or is not on the hand)
	// the foot's height (the foot on the ground), in world terms
	float footY() { return y + attachmentY(downfoot_left ? 11 : 12, 1); }

	CompoundPart* part(unsigned int id);
	void setZOrder(unsigned int plane);

	void finishInit();
	void creatureAged();

	std::string getFaceSpriteName();
	unsigned int getFaceSpriteFrame();
};

class SkeletonPart : public AnimatablePart {
	friend class SkeletalCreature;

  protected:
	SkeletonPart(SkeletalCreature* p);

  public:
	void tick();
	void partRender(class RenderTarget* renderer, int xoffset, int yoffset);
	unsigned int getWidth() { return ((SkeletalCreature*)parent)->getSkelWidth(); }
	unsigned int getHeight() { return ((SkeletalCreature*)parent)->getSkelHeight(); }
	void setPose(unsigned int p);
	void setFrameNo(unsigned int f);
};

// C2: whether a breed is drawn at one age only and openc2e grows its one
// set of pictures to fit each life stage (OPENC2E_STAGE_SCALE; grendels and
// ettins, norns with =norns). The Hatchery credits that work.
bool BreedGrownForEveryStage(int species, int breed);
bool StageGrowthForEveryBreed();

// Preferences > Creatures: "Newborns have more vibrant colors" (owner,
// 2026-12-12; on unless "newborn-vivid" is 0 in settings.txt). Setting it
// draws every baby again.
bool NewbornsVivid();
// what the game does to a creature's colors for its age (ImageUtils::Mute:
// a share of grey, below 0 more vivid, and a lift): newborns more vivid, the
// senile greyed. Nothing where its breed (by its head; null: none of its own)
// keeps the colors it was drawn in. True if there is anything to do.
namespace BreedTraits {
struct Traits;
}
bool AgeTint(int stage, const BreedTraits::Traits* breed, float& grey, float& lift);
// creatures drawn in their pigment genes' colours (Pigment.h): Preferences >
// Display (owner, 2026-12-22: "make tinting an option in the Preferences");
// the player's own, on by default ("creature-tint 0" in settings.txt)
bool CreaturesTinted();
void SetCreaturesTinted(bool on); // (every creature drawn again)
void SetNewbornsVivid(bool on);
int BreedOneSetLooksAge(int species, int breed);

/* vim: set noet: */

// Heads follow the hand (owner, 2026-11-26; as in C2; Preferences >
// Creatures): HEAD_ALWAYS whenever the hand is near and in front (the
// default), HEAD_WHEN_LOOKING only while a creature is looking at the hand
// (attending to it, or waved at; Caitlin, 2026-12-09: "Add option where
// norns' heads will only follow the cursor when viewing the hand"), or
// HEAD_NEVER. OPENC2E_HEAD_FOLLOWS_HAND=0/1/2 (developer aid: never,
// always, when looking).
enum HeadFollows { HEAD_NEVER = 0, HEAD_ALWAYS = 1, HEAD_WHEN_LOOKING = 2 };
int headFollowsHand();
void setHeadFollowsHand(int mode);
