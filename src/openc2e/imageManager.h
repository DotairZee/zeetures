/*
 *  imageManager.h
 *  openc2e
 *
 *  Created by Alyssa Milburn on Sat May 22 2004.
 *  Copyright (c) 2004-2008 Alyssa Milburn. All rights reserved.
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

#ifndef _IMAGEMANAGER_H
#define _IMAGEMANAGER_H

#include "common/creaturesImage.h"

#include <map>
#include <stdint.h>
#include <memory>
#include <string>

class imageManager {
  protected:
	friend class Openc2eTestHelper;
	std::map<std::string, std::weak_ptr<creaturesImage> > images;
	unsigned breedFilesSeen = 0; // (BreedSlots.h: body-part pictures are forgotten when breed files change)
	void addImage(std::shared_ptr<creaturesImage>);
	shared_array<Color> default_palette;

  public:
	void loadDefaultPalette();
	shared_array<Color> getDefaultPalette();
	std::shared_ptr<creaturesImage> getImage(const std::string& name, bool quietIfMissing = false); // quiet: a search that tries names in turn
	std::shared_ptr<creaturesImage> getBackground(const std::string& name, unsigned int metaroom_width, unsigned int metaroom_height);
	std::shared_ptr<creaturesImage> getCharsetDta(imageformat format, uint32_t bgcolor,
		uint32_t textcolor, uint32_t aliascolor);
	std::shared_ptr<creaturesImage> stipple(const std::shared_ptr<creaturesImage>& image);
	// every picture scaled by k (cached by the image itself and k)
	// a creature's part with every picture the engine may ask for (C2: 120 for
	// a head, 10 for any other part): a breed pack's part a few short has the
	// missing ones filled from those it has, or it is returned as it is
	std::shared_ptr<creaturesImage> withEveryPose(const std::shared_ptr<creaturesImage>& image, bool head);
	// the first `n` pictures of one and the first `m` of another, as one (cached)
	static std::shared_ptr<creaturesImage> joined(const std::shared_ptr<creaturesImage>& a, size_t n, const std::shared_ptr<creaturesImage>& b, size_t m);
	std::shared_ptr<creaturesImage> scaled(const std::shared_ptr<creaturesImage>& image, float k);
	// a face with the see-through specks in it filled (ImageUtils::FillSpecks), cached
	std::shared_ptr<creaturesImage> specksFilled(const std::shared_ptr<creaturesImage>& image);
	// a snow-white coat (ImageUtils::Snow), one shading for all its frames, cached
	std::shared_ptr<creaturesImage> snowed(const std::shared_ptr<creaturesImage>& image, int eyes); // (eyes: ImageUtils::SnowEyes)
	// muted toward grey and lightened (ImageUtils::Mute), cached
	std::shared_ptr<creaturesImage> muted(const std::shared_ptr<creaturesImage>& image, float grey, float lift);
	// moved toward a colour, keeping lightness and see-through parts (ImageUtils::Tinge)
	std::shared_ptr<creaturesImage> tinged(const std::shared_ptr<creaturesImage>& image, int r, int g, int b, float amount);
	// a creature's pigment genes over it (ImageUtils::Pigment), cached
	std::shared_ptr<creaturesImage> pigmented(const std::shared_ptr<creaturesImage>& image, int r, int g, int b, int turn, int swap);
	// the jaguar print over it (ImageUtils::Rosettes), cached
	std::shared_ptr<creaturesImage> rosetted(const std::shared_ptr<creaturesImage>& image, float opacity, uint32_t seed);
	// the monochrome coat (ImageUtils::Monochrome), one shading for all its
	// frames (their middle lightness together), cached
	std::shared_ptr<creaturesImage> monochrome(const std::shared_ptr<creaturesImage>& image, int r, int g, int b, float value, float belly, bool keepSkin, bool keepEyes);
	// Lichtenberg figures over it (ImageUtils::Lichtenberg), cached
	std::shared_ptr<creaturesImage> lichtenberg(const std::shared_ptr<creaturesImage>& image, uint32_t seed, Color core, Color edge);
	// a picture made of the given frames (openc2e: our own art drawn as a
	// game picture, e.g. thought bubbles' symbols)
	static std::shared_ptr<creaturesImage> fromFrames(const std::string& name, std::vector<Image> frames);
	std::shared_ptr<creaturesImage> tint(const std::shared_ptr<creaturesImage>& image,
		unsigned char r, unsigned char g, unsigned char b,
		unsigned char rotation, unsigned char swap);
};

#endif
/* vim: set noet: */
