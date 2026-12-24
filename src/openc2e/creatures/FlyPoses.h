#pragma once

// The names of the flight poses (their angles are in Flying.cpp).
namespace FlyPoses {

enum PoseName {
	CROUCH,
	HANG, HANG_FWD, HANG_BACK, FLARE, // wings on the body
	HOVER, HOVER2, LEAN, SUPER, BRAKE, // wingless
	BEAT_UP, BEAT_MID, BEAT_DOWN, // wings for arms: upright
	ROW_FWD, ROW_MID, ROW_BACK, ROW_UNDER, // and level
	DRIFT1, DRIFT2, DRIFT3, DRIFT4, // wingless, slowly along
	STROKE_UP, STROKE_MID, STROKE_DOWN, // wings for arms, slowly along
	POSES
};

} // namespace FlyPoses
