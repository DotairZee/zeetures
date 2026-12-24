#pragma once

// (shared by the tests that make objects: imageManager lets this class add
// pictures)
#include "common/creaturesImage.h"
#include "openc2e/World.h"
#include "openc2e/imageManager.h"

#include <memory>
#include <stdint.h>
#include <vector>

class Openc2eTestHelper {
  public:
	static std::shared_ptr<creaturesImage> addBlnkSprite() {
		shared_array<uint8_t> pureblack(2 * 41 * 18);
		std::vector<Image> images(2);
		for (size_t i = 0; i < images.size(); ++i) {
			images[i].width = 41;
			images[i].height = 18;
			images[i].format = if_rgb565;
			images[i].data = pureblack;
		}

		std::shared_ptr<creaturesImage> img(new creaturesImage("blnk"));
		img->images = images;

		world.gallery->addImage(img);
		return img;
	}
};
