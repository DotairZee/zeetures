/*
 *  imageManager.cpp
 *  openc2e
 *
 *  Created by Alyssa Milburn on Sun Jun 06 2004.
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

#include "imageManager.h"
#include "common/Ascii.h"
#include "common/devenv.h"

#include "creatures/BreedSlots.h"
#include "madeart/MadeArt.h"
#include <cmath>
#include <iterator>
#include <map>
#include <tuple>

#include "Engine.h"
#include "PathResolver.h"
#include "World.h"
#include "common/Exception.h"
#include "common/backend/Backend.h"
#include "fileformats/ImageUtils.h"
#include "fileformats/hedfile.h"
#include "fileformats/paletteFile.h"

#include <array>
#include <filesystem>
#include <fmt/format.h>
#include <memory>
#include <set>

using namespace std::filesystem;

static std::shared_ptr<creaturesImage> tryOpenImage(std::string fname) {
	path realfile(findImageFile(fname));
	std::string basename = realfile.filename().stem().string();

	if (exists(realfile)) {
		// A breed pack's body part that can't be read (an empty file: the
		// Rad Norns' n05r.s16) counts as missing, so the creature takes its
		// younger picture; its error stopped the game as a creature grew old
		if (engine.version == 2 && isBreedFileStem(to_ascii_lowercase(basename))) {
			auto img = std::make_shared<creaturesImage>(basename);
			try {
				img->images = ImageUtils::ReadImage(realfile);
			} catch (const std::exception& e) {
				static std::set<std::string> told;
				if (told.insert(realfile.string()).second)
					fmt::print(stderr, "warning: body part {} can't be read ({}); passed over\n", realfile.string(), e.what());
				return {};
			}
			return img->images.empty() ? nullptr : img;
		}
		auto img = std::make_shared<creaturesImage>(basename);
		img->images = ImageUtils::ReadImage(realfile);
		return img;
	}
	return {};
}

std::shared_ptr<creaturesImage> tryOpenBackground(std::string fname) {
	path realfile(findBackgroundFile(fname));
	std::string basename = realfile.filename().stem().string();

	if (exists(realfile)) {
		auto img = std::make_shared<creaturesImage>(basename);
		img->images = ImageUtils::ReadImage(realfile);
		return img;
	}
	return {};
}

void imageManager::loadDefaultPalette() {
	if (engine.gametype == "c1") {
		fmt::print("* Loading palette.dta...\n");
		// TODO: case-sensitivity for the lose
		path palpath(findMainDirectoryFile("Palettes/palette.dta"));
		if (exists(palpath) && !is_directory(palpath)) {
			default_palette = ReadPaletteFile(palpath);
		} else {
			throw Exception("Couldn't find C1 palette data!");
		}
	}
}

shared_array<Color> imageManager::getDefaultPalette() {
	return default_palette;
}

/*
 * Add an image to the gallery. Useful mainly for testing situations.
 */
void imageManager::addImage(std::shared_ptr<creaturesImage> image) {
	if (!image) {
		throw Exception("Can't add null image");
	}
	if (image->getName() == "") {
		throw Exception("Can't add image with no name");
	}
	std::map<std::string, std::weak_ptr<creaturesImage> >::iterator i = images.find(image->getName());
	if (i != images.end() && i->second.lock()) {
		throw Exception(fmt::format("Can't add image '{}' which already exists", image->getName()));
	}

	images[image->getName()] = image;
}

std::shared_ptr<creaturesImage> imageManager::getBackground(const std::string& name, unsigned int metaroom_width, unsigned int metaroom_height) {
	if (name.empty())
		return std::shared_ptr<creaturesImage>(); // empty sprites definitely don't exist

	// TODO: cache backgrounds
	std::shared_ptr<creaturesImage> img;
	if (engine.version == 1) {
		img = tryOpenImage(name + ".spr");
		// TODO: do any C1 metarooms have non-standard sizes?
		if (metaroom_width != 8352 || metaroom_height != 1200) {
			throw Exception(fmt::format("Expected Creatures 1 metaroom size to be 5x5 but got {}x{}", metaroom_width, metaroom_height));
		}
		if (img) {
			for (auto& i : img->images) {
				if (i.format == if_index8 && !i.palette) {
					i.palette = default_palette;
				}
			}
			if (img->images.size() != 464) {
				throw Exception(fmt::format("'{}.spr' is not a valid Creatures 1 background, expected 464 frames but got {}", name, img->images.size()));
			}
			for (const auto& frame : img->images) {
				if (frame.width != 144 || frame.height != 150) {
					throw Exception(fmt::format("'{}.spr' is not a valid Creatures 1 background, expected frame size to be 144x150 but got {}x{}", name, frame.width, frame.height));
				}
			}
			img->images = {ImageUtils::StitchBackground(img->images)};
		}
	} else if (engine.version == 2) {
		img = tryOpenImage(name + ".s16");
		// TODO: do any C2 metarooms have non-standard sizes?
		if (metaroom_width != 8352 || metaroom_height != 2400) {
			throw Exception(fmt::format("Expected Creatures 1 metaroom size to be 5x5 but got {}x{}", metaroom_width, metaroom_height));
		}
		if (img) {
			if (img->images.size() != 928) {
				throw Exception(fmt::format("'{}.s16' is not a valid Creatures 2 background, expected 928 frames but got {}", name, img->images.size()));
			}
			for (const auto& frame : img->images) {
				if (frame.width != 144 || frame.height != 150) {
					throw Exception(fmt::format("'{}.s16' is not a valid Creatures 2 background, expected frame size to be 144x150 but got {}x{}", name, frame.width, frame.height));
				}
			}
			img->images = {ImageUtils::StitchBackground(img->images)};
		}
	} else if (engine.bmprenderer) {
		img = tryOpenBackground(name + ".bmp");
	} else if (engine.version == 3) {
		img = tryOpenBackground(name + ".blk");
	} else {
		throw Exception("Don't know how to load backgrounds for current engine type");
	}
	if (!img) {
		fmt::print(stderr, "imageGallery couldn't find the background '{}'\n", name);
	}
	if (img) {
		assert(img->images.size() == 1);
		if (img->width(0) < metaroom_width || img->height(0) < metaroom_height) {
			// Sea-Monkeys triggers this, because of course it does
			fmt::print(stderr, "warning: background '{}' has size {}x{} but metaroom is size {}x{}\n", name, img->width(0), img->height(0), metaroom_width, metaroom_height);
		}
	}
	return img;
}

/*
 * Retrieve an image for rendering use. To retrieve a sprite, pass the name without
 * extension. To retrieve a background, pass the full filename (ie, with .blk).
 */
std::shared_ptr<creaturesImage> imageManager::getImage(const std::string& name, bool quietIfMissing) {
	if (name.empty())
		return std::shared_ptr<creaturesImage>(); // empty sprites definitely don't exist

	// breed files changed (a breed installed, removed or moved): body-part
	// pictures are read again, so a creature hatched in a slot another
	// breed left wears the new breed's, not the old one a living creature
	// still holds (those keep theirs)
	if (breedFilesChangedSince(breedFilesSeen))
		for (auto it = images.begin(); it != images.end();)
			it = isBreedFileStem(it->first) ? images.erase(it) : std::next(it);

	// step one: see if the image is already in the gallery
	std::map<std::string, std::weak_ptr<creaturesImage> >::iterator i = images.find(name);
	if (i != images.end() && i->second.lock()) {
		return i->second.lock();
	}

	// step two: try opening it in .c16 form first, then try .s16 form
	std::shared_ptr<creaturesImage> img;
	if (engine.version == 1) {
		img = tryOpenImage(name + ".spr");
	} else if (engine.version == 2) {
		// openc2e: a PNG sprite (with real transparency) comes first, so an
		// add-on's own art can use it; the game's sprites are all .s16
		// Zeetures: a game sprite remade from the game's own (madeart/:
		// wfal, the waterfall without its rock) comes before the game's
		if (MadeArt::replacesGame(name))
			img = MadeArt::make(name);
		if (!img) {
			img = tryOpenImage(name + ".png");
			// a PNG with fewer pictures than the game's own sprite of that
			// name cannot stand in for it: the scripts ask for pictures it
			// lacks, and C2 shows the last one there is for each. A one-
			// picture eggs.png in a player's Images folder made every
			// Hatchery egg that one big picture (GitHub issue #1)
			if (img) {
				if (auto game = tryOpenImage(name + ".s16"); game && game->numframes() > img->numframes()) {
					fmt::print(stderr, "warning: {}.png has {} picture(s), fewer than the game's {}.s16 ({}); using {}.s16\n", name, img->numframes(), name, game->numframes(), name);
					img = game;
				}
			}
		}
		if (!img) {
			img = tryOpenImage(name + ".s16");
			// Zeetures: the Grouchy grendels' faces from the side, and the
			// black their pictures lost
			if (img)
				MadeArt::mendGrendel(name, img->images);
		}
		// Zeetures: a picture made from the game's own (madeart/), when the
		// player has no file of that name
		if (!img)
			img = MadeArt::make(name);
	} else if (engine.bmprenderer) {
		img = tryOpenImage(name + ".bmp");
		if (img) {
			img->images[0].colorkey = Color{0, 0, 0, 255};
			path hedfilename(findImageFile(name + ".hed"));
			if (!hedfilename.empty()) {
				hedfile hed = read_hedfile(hedfilename);
				// TODO: hmm. should block size be per agent/part, instead of per loaded sprite?
				img->setBlockSize(hed.frame_width, hed.frame_height);
				if (img->numframes() != hed.numframes) {
					fmt::print(stderr, "{}: number of frames doesn't match\n", hedfilename.string());
				}
			}
		}
	} else if (engine.version == 3) {
		img = tryOpenImage(name + ".c16");
		if (!img) {
			img = tryOpenImage(name + ".s16");
		}
	} else {
		throw Exception("Don't know how to load sprites for current engine type");
	}

	// developer aid (performance, 2026-12-12): with OPENC2E_WATCH_IMAGE_LOADS,
	// each name loaded (or looked for and missing) more than once is printed
	// at its 2nd, 10th, 100th and 1000th time: a picture nobody keeps is
	// read from disk again each time it is asked for
	if (static const bool watch = devenv("OPENC2E_WATCH_IMAGE_LOADS") != nullptr; watch) {
		static std::map<std::string, int> loads;
		int n = ++loads[name];
		if (n == 2 || n == 10 || n == 100 || n == 1000)
			fmt::print("* IMAGE LOADS {} {} times{}\n", name, n, img ? "" : " (missing)");
	}
	if (img) {
		images[name] = img;
	} else {
		if (!quietIfMissing)
			fmt::print(stderr, "imageGallery couldn't find the sprite '{}'\n", name);
		return std::shared_ptr<creaturesImage>();
	}

	return img;
}

std::shared_ptr<creaturesImage> imageManager::getCharsetDta(imageformat format,
	uint32_t bgcolor,
	uint32_t textcolor,
	uint32_t aliascolor) {
	// TODO: cache this?

	auto filename = findImageFile("EuroCharset.dta");
	if (filename.empty()) {
		filename = findImageFile("CHARSET.DTA");
	}
	if (filename.empty()) {
		return {};
	}

	MultiImage images = ImageUtils::ReadImage(filename);

	switch (format) {
		case if_index8:
			for (auto& image : images) {
				image.palette = default_palette;
				for (size_t j = 0; j < image.data.size(); ++j) {
					if (image.data[j] == 0) {
						image.data[j] = bgcolor;
					} else if (image.data[j] == 1) {
						image.data[j] = textcolor;
					} else {
						// Creatures 1 has some character pixels > 2 that just read colors
						// randomly from memory. Don't do that, just give them the aliascolor.
						image.data[j] = aliascolor;
					}
				}
			}
			break;
		case if_bgr24: {
			shared_array<Color> palette(256);
			palette[0] = Color{
				static_cast<uint8_t>(bgcolor >> 16),
				static_cast<uint8_t>(bgcolor >> 8),
				static_cast<uint8_t>(bgcolor),
				0xff};
			palette[1] = Color{
				static_cast<uint8_t>(textcolor >> 16),
				static_cast<uint8_t>(textcolor >> 8),
				static_cast<uint8_t>(textcolor),
				0xff};
			for (int i = 2; i < 256; i++) {
				palette[i].r = aliascolor >> 16;
				palette[i].g = aliascolor >> 8;
				palette[i].b = aliascolor;
				palette[i].a = 0xff;
			}
			for (auto& image : images) {
				image.palette = palette;
			}
		} break;
		default:
			throw Exception("Unimplemented image format when loading charset.dta");
	}

	auto img = std::make_shared<creaturesImage>(filename.stem().string());
	img->images = images;
	return img;
}

std::shared_ptr<creaturesImage> imageManager::stipple(const std::shared_ptr<creaturesImage>& oldimage) {
	auto img = std::make_shared<creaturesImage>(oldimage->getName());
	img->images.resize(oldimage->images.size());
	for (size_t i = 0; i < img->images.size(); ++i)
		img->images[i] = ImageUtils::Stipple(oldimage->images[i]);
	return img;
}

std::shared_ptr<creaturesImage> imageManager::withEveryPose(const std::shared_ptr<creaturesImage>& oldimage, bool head) {
	const size_t have = oldimage ? oldimage->images.size() : 0, need = head ? 120 : 10;
	if (have == 0 || have >= need)
		return oldimage;
	struct Entry {
		std::weak_ptr<creaturesImage> source, result;
	};
	static std::map<const creaturesImage*, Entry> cache; // (by the picture itself, as scaled below)
	auto& e = cache[oldimage.get()];
	if (e.source.lock() == oldimage)
		if (auto hit = e.result.lock())
			return hit;
	auto img = std::make_shared<creaturesImage>(oldimage->getName());
	for (size_t i = 0; i < need; i++) {
		// another expression, or closed eyes: the same view of the plain
		// face (the Trans Ettins' heads have only that); a view missing
		// altogether: the last there is
		size_t from = i;
		if (from >= have)
			from = i % 10;
		img->images.push_back(oldimage->images[std::min(from, have - 1)]);
	}
	e = Entry{oldimage, img};
	fmt::print("* {} has {} pictures of {}: the rest filled from them\n", oldimage->getName(), have, need);
	return img;
}

std::shared_ptr<creaturesImage> imageManager::joined(const std::shared_ptr<creaturesImage>& a, size_t n, const std::shared_ptr<creaturesImage>& b, size_t m) {
	struct Entry {
		std::weak_ptr<creaturesImage> first, second, result;
	};
	static std::map<std::tuple<const creaturesImage*, size_t, const creaturesImage*, size_t>, Entry> cache;
	auto& e = cache[{a.get(), n, b.get(), m}];
	if (e.first.lock() == a && e.second.lock() == b)
		if (auto hit = e.result.lock())
			return hit;
	auto img = std::make_shared<creaturesImage>(a->getName());
	img->images.assign(a->images.begin(), a->images.begin() + (std::ptrdiff_t)std::min(n, a->images.size()));
	img->images.insert(img->images.end(), b->images.begin(), b->images.begin() + (std::ptrdiff_t)std::min(m, b->images.size()));
	e = Entry{a, b, img};
	return img;
}

std::shared_ptr<creaturesImage> imageManager::scaled(const std::shared_ptr<creaturesImage>& oldimage, float k) {
	// keyed by the source image itself, checked against a weak reference
	// (as muted below): keyed by name, a breed put in a slot another breed
	// left was drawn scaled from the old breed's picture while a creature
	// still held that, and one creature's recoloured land legs ("-landlegs",
	// made for each creature) were given to the next
	struct Entry {
		std::weak_ptr<creaturesImage> source, result;
	};
	static std::map<std::pair<const creaturesImage*, int>, Entry> cache;
	auto key = std::make_pair(oldimage.get(), (int)std::lround(k * 1000));
	if (auto& e = cache[key]; e.source.lock() == oldimage)
		if (auto hit = e.result.lock())
			return hit;
	// (entries whose pictures are gone, dropped now and then)
	if (cache.size() > 4096)
		for (auto it = cache.begin(); it != cache.end();)
			it = it->second.result.expired() ? cache.erase(it) : std::next(it);
	auto img = std::make_shared<creaturesImage>(oldimage->getName());
	img->images.resize(oldimage->images.size());
	for (size_t i = 0; i < img->images.size(); ++i)
		img->images[i] = ImageUtils::Scale(oldimage->images[i], k);
	cache[key] = Entry{oldimage, img};
	return img;
}

// In C1's and C2's pictures pure black is see-through, and the artists' black
// dots in the eyes came out as holes with it: by the pupils of many of the
// game's own norns, up to a few pixels. On a dark face against a dark cave
// they passed for black; on a white norn the cave showed through as dirt
// ("this norn has transparent pixels on their face"; owner, 2026-12-29).
std::shared_ptr<creaturesImage> imageManager::specksFilled(const std::shared_ptr<creaturesImage>& oldimage) {
	struct Entry {
		std::weak_ptr<creaturesImage> source, result;
	};
	static std::map<const creaturesImage*, Entry> cache;
	if (!oldimage)
		return oldimage;
	auto& e = cache[oldimage.get()];
	if (e.source.lock() == oldimage)
		if (auto hit = e.result.lock())
			return hit;
	auto img = std::make_shared<creaturesImage>(oldimage->getName());
	for (auto& im : oldimage->images)
		img->images.push_back(ImageUtils::FillSpecks(im, 8));
	e = Entry{oldimage, img};
	return img;
}

std::shared_ptr<creaturesImage> imageManager::snowed(const std::shared_ptr<creaturesImage>& oldimage, int eyes) {
	struct Entry {
		std::weak_ptr<creaturesImage> source, result;
	};
	static std::map<std::pair<const creaturesImage*, int>, Entry> cache;
	auto key = std::make_pair((const creaturesImage*)oldimage.get(), eyes);
	if (auto& e = cache[key]; e.source.lock() == oldimage)
		if (auto hit = e.result.lock())
			return hit;
	double sum = 0, n = 0;
	for (auto& im : oldimage->images)
		ImageUtils::AddMidLuminance(im, sum, n);
	const float mean = n > 0 ? (float)(sum / n) : 128.0f;
	auto img = std::make_shared<creaturesImage>(oldimage->getName());
	// (a head: ten pictures with a feeling's eyes open, then ten with them
	// shut, and so on)
	const size_t frames = oldimage->images.size();
	for (size_t f = 0; f < frames; f++) {
		std::vector<uint8_t> area;
		if (eyes != ImageUtils::NO_EYES && frames >= 20) {
			const bool shut = f / 10 % 2 == 1;
			const size_t other = shut ? f - 10 : f + 10;
			if (other < frames)
				area = ImageUtils::EyeArea(oldimage->images[f], oldimage->images[other]);
			if (shut && !area.empty())
				area.assign(area.size(), 0); // (nothing of a shut eye to keep)
		}
		img->images.push_back(ImageUtils::Snow(oldimage->images[f], (ImageUtils::SnowEyes)eyes, mean, area.empty() ? nullptr : &area));
	}
	cache[key] = Entry{oldimage, img};
	return img;
}

std::shared_ptr<creaturesImage> imageManager::muted(const std::shared_ptr<creaturesImage>& oldimage, float grey, float lift) {
	// keyed by the source image itself (a scaled one has its source's name),
	// checked against a weak reference so a reused address never matches
	struct Entry {
		std::weak_ptr<creaturesImage> source, result;
	};
	static std::map<std::tuple<const creaturesImage*, int, int>, Entry> cache;
	auto key = std::make_tuple(oldimage.get(), (int)std::lround(grey * 1000), (int)std::lround(lift * 1000));
	if (auto& e = cache[key]; e.source.lock() == oldimage)
		if (auto hit = e.result.lock())
			return hit;
	auto img = std::make_shared<creaturesImage>(oldimage->getName());
	img->images.resize(oldimage->images.size());
	for (size_t i = 0; i < img->images.size(); ++i)
		img->images[i] = ImageUtils::Mute(oldimage->images[i], grey, lift);
	cache[key] = Entry{oldimage, img};
	return img;
}

std::shared_ptr<creaturesImage> imageManager::tinged(const std::shared_ptr<creaturesImage>& oldimage, int r, int g, int b, float amount) {
	struct Entry {
		std::weak_ptr<creaturesImage> source, result;
	};
	static std::map<std::tuple<const creaturesImage*, int, int>, Entry> cache;
	auto key = std::make_tuple(oldimage.get(), (r << 16) | (g << 8) | b, (int)std::lround(amount * 1000));
	if (auto& e = cache[key]; e.source.lock() == oldimage)
		if (auto hit = e.result.lock())
			return hit;
	auto img = std::make_shared<creaturesImage>(oldimage->getName());
	img->images.resize(oldimage->images.size());
	for (size_t i = 0; i < img->images.size(); ++i)
		img->images[i] = ImageUtils::Tinge(oldimage->images[i], r, g, b, amount);
	cache[key] = Entry{oldimage, img};
	return img;
}

std::shared_ptr<creaturesImage> imageManager::pigmented(const std::shared_ptr<creaturesImage>& oldimage, int r, int g, int b, int turn, int swap) {
	struct Entry {
		std::weak_ptr<creaturesImage> source, result;
	};
	static std::map<std::tuple<const creaturesImage*, int, int, int, int, int>, Entry> cache;
	auto key = std::make_tuple(oldimage.get(), r, g, b, turn, swap);
	if (auto it = cache.find(key); it != cache.end() && it->second.source.lock() == oldimage)
		if (auto hit = it->second.result.lock())
			return hit;
	// (every family has tints of its own: those no longer drawn forgotten)
	if (cache.size() >= 4096)
		for (auto it = cache.begin(); it != cache.end();)
			it = it->second.result.expired() ? cache.erase(it) : std::next(it);
	auto img = std::make_shared<creaturesImage>(oldimage->getName());
	img->images.resize(oldimage->images.size());
	for (size_t i = 0; i < img->images.size(); ++i)
		img->images[i] = ImageUtils::Pigment(oldimage->images[i], r, g, b, turn, swap);
	cache[key] = Entry{oldimage, img};
	return img;
}

std::shared_ptr<creaturesImage> imageManager::rosetted(const std::shared_ptr<creaturesImage>& oldimage, float opacity, uint32_t seed) {
	struct Entry {
		std::weak_ptr<creaturesImage> source, result;
	};
	static std::map<std::tuple<const creaturesImage*, uint32_t, int>, Entry> cache;
	auto key = std::make_tuple(oldimage.get(), seed, (int)std::lround(opacity * 1000));
	if (auto& e = cache[key]; e.source.lock() == oldimage)
		if (auto hit = e.result.lock())
			return hit;
	auto img = std::make_shared<creaturesImage>(oldimage->getName());
	img->images.resize(oldimage->images.size());
	for (size_t i = 0; i < img->images.size(); ++i)
		img->images[i] = ImageUtils::Rosettes(oldimage->images[i], opacity, seed); // (the same print in every frame)
	cache[key] = Entry{oldimage, img};
	return img;
}

std::shared_ptr<creaturesImage> imageManager::monochrome(const std::shared_ptr<creaturesImage>& oldimage, int r, int g, int b, float value, float belly, bool keepSkin, bool keepEyes) {
	struct Entry {
		std::weak_ptr<creaturesImage> source, result;
	};
	static std::map<std::tuple<const creaturesImage*, int, int>, Entry> cache;
	const int look = ((int)std::lround(value * 100) << 10) | ((int)std::lround(belly * 100) << 2) | (keepSkin ? 2 : 0) | (keepEyes ? 1 : 0);
	auto key = std::make_tuple(oldimage.get(), (r << 16) | (g << 8) | b, look);
	if (auto& e = cache[key]; e.source.lock() == oldimage)
		if (auto hit = e.result.lock())
			return hit;
	double sum = 0, n = 0;
	for (auto& im : oldimage->images)
		ImageUtils::AddMidLuminance(im, sum, n);
	const float mean = n > 0 ? (float)(sum / n) : 128.0f;
	auto img = std::make_shared<creaturesImage>(oldimage->getName());
	img->images.resize(oldimage->images.size());
	for (size_t i = 0; i < img->images.size(); ++i)
		img->images[i] = ImageUtils::Monochrome(oldimage->images[i], r, g, b, value, belly, keepSkin, keepEyes, mean);
	cache[key] = Entry{oldimage, img};
	return img;
}

std::shared_ptr<creaturesImage> imageManager::lichtenberg(const std::shared_ptr<creaturesImage>& oldimage, uint32_t seed, Color core, Color edge) {
	struct Entry {
		std::weak_ptr<creaturesImage> source, result;
	};
	static std::map<std::tuple<const creaturesImage*, uint32_t, uint64_t>, Entry> cache;
	const uint64_t colours = ((uint64_t)core.r << 40) | ((uint64_t)core.g << 32) | ((uint64_t)core.b << 24) | ((uint64_t)edge.r << 16) | ((uint64_t)edge.g << 8) | edge.b;
	auto key = std::make_tuple(oldimage.get(), seed, colours);
	if (auto& e = cache[key]; e.source.lock() == oldimage)
		if (auto hit = e.result.lock())
			return hit;
	auto img = std::make_shared<creaturesImage>(oldimage->getName());
	img->images.resize(oldimage->images.size());
	for (size_t i = 0; i < img->images.size(); ++i)
		img->images[i] = ImageUtils::Lichtenberg(oldimage->images[i], seed, core.r, core.g, core.b, edge.r, edge.g, edge.b);
	cache[key] = Entry{oldimage, img};
	return img;
}

std::shared_ptr<creaturesImage> imageManager::tint(const std::shared_ptr<creaturesImage>& oldimage,
	unsigned char r, unsigned char g, unsigned char b,
	unsigned char rotation, unsigned char swap) {
	auto img = std::make_shared<creaturesImage>(oldimage->getName());
	img->images.resize(oldimage->images.size());
	for (size_t i = 0; i < img->images.size(); ++i) {
		img->images[i] = ImageUtils::Tint(oldimage->images[i], r, g, b, rotation, swap);
	}
	return img;
}

/* vim: set noet: */

std::shared_ptr<creaturesImage> imageManager::fromFrames(const std::string& name, std::vector<Image> frames) {
	auto img = std::make_shared<creaturesImage>(name);
	img->images = std::move(frames);
	return img;
}
