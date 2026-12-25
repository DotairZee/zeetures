/*
 *  PoseTurn.h
 *  openc2e (Zeetures)
 *
 *  Body part pictures by the way they face, and a part turned round with its
 *  creature. A pose may leave a part as it is ('X'): many of the C2 norns'
 *  poses do for the tail, nearly all the grendels', and every one of the
 *  ettins'. When such a pose also turned the creature, the tail kept its
 *  picture for the old way, and stuck out in front of the body until a pose
 *  that set it (owner, 2026-12-25).
 *
 *  C1 and C2 have four angles facing east (0-3) and west (4-7), and one
 *  picture facing out (8) and one facing in (9); C3 and DS have four angles
 *  each way (0-15). The ways are posedirection's: 0 east, 1 west, 2 out, 3 in.
 */

#ifndef _POSETURN_H
#define _POSETURN_H

namespace PoseTurn {

// C2's turned swim pictures start here, in eights, each eight in the order of
// the pictures they were turned from (Swimming.cpp)
constexpr unsigned int FIRST_SWIM = 16;

inline unsigned int upright(unsigned int picture) {
	return picture < FIRST_SWIM ? picture : (picture - FIRST_SWIM) % 8;
}

// which way a picture faces
inline unsigned int facing(unsigned int picture, bool oneFrontAndBack) {
	picture = upright(picture);
	return oneFrontAndBack && picture >= 8 ? picture - 6 : picture / 4;
}

// The picture for the same angle, facing another way. C1 and C2's front and
// back pictures have no angle: `angle` is taken (level, if not known).
inline unsigned int turned(unsigned int picture, unsigned int way, bool oneFrontAndBack, unsigned int angle = 1) {
	picture = upright(picture);
	if (oneFrontAndBack && way > 1)
		return 6 + way;
	return (oneFrontAndBack && picture >= 8 ? angle : picture % 4) + way * 4;
}

// The picture for a part a pose leaves as it is, the creature having faced
// `before` and now facing `now`: its own if it faces that way, otherwise
// turned. A part looking out of the screen while the rest of the creature
// did not (a pose's '4') is looking at the viewer, and goes on doing so.
// `angle` is the one it last had from the side.
inline unsigned int left(unsigned int picture, unsigned int before, unsigned int now, bool oneFrontAndBack, unsigned int angle = 1) {
	const unsigned int way = facing(picture, oneFrontAndBack);
	if (way == now || (way == 2 && before != 2))
		return picture;
	return turned(picture, now, oneFrontAndBack, angle);
}

} // namespace PoseTurn

#endif
