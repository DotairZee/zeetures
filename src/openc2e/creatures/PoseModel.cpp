// The Breed Builder's posed body. See PoseModel.h.

#include "PoseModel.h"

#include "FlyPoses.h"
#include "Map.h"
#include "MetaRoom.h"
#include "SkeletalCreature.h"
#include "World.h"
#include "imageManager.h"

#include <algorithm>

// (family 0: nothing that looks for creatures could take it for one; it is
// never given to the world, so nothing does)
class PoseModel::Body : public SkeletalCreature {
  public:
	Body()
		: SkeletalCreature(0) {
		posedirection = 0;
		width = height = adjustx = adjusty = 0;
		oldfootx = oldfooty = lastgoodfootx = lastgoodfooty = 0;
		downfoot_left = true;
		std::fill(pose, pose + 17, 0u);
		std::fill(partx, partx + 17, 0);
		std::fill(party, party + 17, 0);
	}
	void take(const std::array<Part, 14>& parts) {
		for (int i = 0; i < 14; i++) {
			images[i] = imageManager::fromFrames("posed", parts[i].frames);
			att[i] = attFile();
			att[i].nolines = (unsigned int)std::min<size_t>(10, parts[i].joints.size());
			for (unsigned int l = 0; l < att[i].nolines; l++) {
				auto& line = parts[i].joints[l];
				const size_t n = std::min<size_t>(6, line.size());
				att[i].noattachments[l] = (unsigned int)n * 2;
				for (size_t k = 0; k < n; k++) {
					att[i].attachments[l][k * 2] = (unsigned int)std::max(0, line[k].first);
					att[i].attachments[l][k * 2 + 1] = (unsigned int)std::max(0, line[k].second);
				}
			}
		}
		swimFramesMade = false;
		std::fill(pose, pose + 17, 0u);
		calculated = false;
	}
	void home() { // (each pose from the same place: it never wanders)
		x = y = 0;
		calculated = false;
	}
	void flyTo(int which) {
		home();
		air.poseKey = -1;
		setFlyPose(which, true, 0);
	}
	std::vector<Drawn> show() {
		std::vector<Drawn> out;
		unsigned int buf[17];
		const unsigned int* order = drawOrder(buf);
		for (int j = 0; j < 17; j++) {
			const int i = (int)order[j];
			if (i >= 14 || !images[i])
				continue;
			const unsigned int f = pictureFrame(i, pose[i]);
			if (f >= images[i]->numframes())
				continue;
			const int px = partx[i] + adjustx, py = party[i] + adjusty;
			out.push_back({i, f, &images[i]->getImageForFrame(f), px, py, px + (int)att[i].attachments[pose[i]][0], py + (int)att[i].attachments[pose[i]][1]});
		}
		return out;
	}
};

PoseModel::PoseModel() = default;
PoseModel::~PoseModel() = default;

bool PoseModel::setParts(const std::array<Part, 14>& parts) {
	body.reset();
	if (!world.map || !world.map->getFallbackMetaroom())
		return false;
	for (auto& p : parts)
		if (p.frames.size() < 10 || p.joints.size() < 10)
			return false;
	body = std::make_unique<Body>();
	body->take(parts);
	return true;
}

std::vector<PoseModel::Drawn> PoseModel::drawn() {
	return body ? body->show() : std::vector<Drawn>();
}

std::vector<PoseModel::Drawn> PoseModel::swim(bool surface, int frame, float pitch, int climb) {
	if (body) {
		body->home();
		body->setSwimPose(surface, frame, pitch, true, climb);
	}
	return drawn();
}

std::vector<PoseModel::Drawn> PoseModel::fly(int pose) {
	if (body)
		body->flyTo(pose);
	return drawn();
}

int PoseModel::cycleLength(bool surface) {
	return SkeletalCreature::swimCycleLength(surface);
}
