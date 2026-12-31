#include "CobManager.h"

#include "Additions.h"

#include "Agent.h"
#include "Camera.h"
#include "Engine.h"
#include "MapEdits.h"
#include "PathResolver.h"
#include "World.h"
#include "common/creaturesImage.h"
#include "imageManager.h"
#include "common/Ascii.h"
#include "common/Exception.h"
#include "common/PathUtils.h"
#include "common/Ranges.h"
#include "common/case_insensitive_filesystem.h"
#include "common/io/FileWriter.h"
#include "fileformats/c1cobfile.h"
#include "fileformats/c2cobfile.h"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <optional>
#include <regex>
#include <sstream>
#include <set>
#include <fmt/format.h>

namespace fs = std::filesystem;

std::vector<std::string> CobManager::readNameList(const fs::path& file) {
	std::vector<std::string> names;
	std::ifstream fin(file);
	// a built-in addition's list the player has no copy of (Additions.h)
	std::istringstream builtin;
	if (!fin && file.parent_path() == getUserDataDir() / "Additions")
		builtin.str(Additions::text(file.filename().string()));
	std::istream& in = fin ? static_cast<std::istream&>(fin) : builtin;
	std::string line;
	while (std::getline(in, line)) {
		auto hash = line.find('#');
		if (hash != std::string::npos)
			line = line.substr(0, hash);
		while (!line.empty() && std::isspace((unsigned char)line.back()))
			line.pop_back();
		size_t start = 0;
		while (start < line.size() && std::isspace((unsigned char)line[start]))
			start++;
		if (start < line.size())
			names.push_back(line.substr(start));
	}
	return names;
}

static std::string trimmedName(std::string line) {
	auto hash = line.find('#');
	if (hash != std::string::npos)
		line = line.substr(0, hash);
	while (!line.empty() && std::isspace((unsigned char)line.back()))
		line.pop_back();
	size_t start = 0;
	while (start < line.size() && std::isspace((unsigned char)line[start]))
		start++;
	return line.substr(start);
}

bool CobManager::addToNameList(const fs::path& file, const std::string& name, const std::string& comment) {
	if (file.parent_path() == getUserDataDir() / "Additions")
		Additions::ensureUserCopy(file.filename().string());
	auto names = readNameList(file);
	if (std::find(names.begin(), names.end(), name) != names.end())
		return true;
	std::error_code ec;
	fs::create_directories(file.parent_path(), ec);
	// a newline first if the file doesn't end with one
	bool needNewline = false;
	{
		std::ifstream in(file, std::ios::binary);
		if (in) {
			in.seekg(0, std::ios::end);
			if (in.tellg() > 0) {
				in.seekg(-1, std::ios::end);
				needNewline = in.get() != '\n';
			}
		}
	}
	std::ofstream out(file, std::ios::app | std::ios::binary);
	if (needNewline)
		out << "\n";
	if (!comment.empty())
		out << "# " << comment << "\n";
	out << name << "\n";
	return (bool)out;
}

bool CobManager::removeFromNameList(const fs::path& file, const std::string& name) {
	if (file.parent_path() == getUserDataDir() / "Additions")
		Additions::ensureUserCopy(file.filename().string());
	std::ifstream in(file);
	if (!in)
		return true;
	std::vector<std::string> lines;
	std::string line;
	while (std::getline(in, line))
		lines.push_back(line);
	in.close();
	std::vector<std::string> kept;
	for (auto& l : lines) {
		if (trimmedName(l) == name) {
			// the note written when it was added from the injector goes too
			if (!kept.empty() && kept.back().rfind("# added from the Agent Injector", 0) == 0)
				kept.pop_back();
			continue;
		}
		kept.push_back(l);
	}
	std::ofstream out(file, std::ios::trunc | std::ios::binary);
	for (auto& l : kept)
		out << l << "\n";
	return (bool)out;
}

fs::path CobManager::builtinListFile() {
	return getUserDataDir() / "Additions" / "builtin-cobs.txt";
}

// A player's own builtin-cobs.txt (made the first time they build an object
// in or take one out in the Agent Injector) replaces the built-in list, so
// names Zeetures adds to that list later never reached them (found
// 2026-12-14, building the Doozer in for everyone, since undone).
// Each name the built-in list has is now offered to the player's list once:
// added to it unless they have uninstalled that object, and recorded in
// builtin-cobs-seen.txt, so one they then take out stays out. A list from
// before this record began counts every name built in by then as seen, so
// nothing they took out earlier comes back.
void CobManager::mergeShippedBuiltins() {
	const fs::path mine = builtinListFile();
	std::error_code ec;
	if (engine.version != 2 || !fs::exists(mine, ec))
		return;
	std::vector<std::string> shipped;
	{
		std::istringstream in(Additions::builtinText("builtin-cobs.txt"));
		std::string line;
		while (std::getline(in, line))
			if (auto n = trimmedName(line); !n.empty())
				shipped.push_back(n);
	}
	if (shipped.empty())
		return;
	const fs::path seenFile = mine.parent_path() / "builtin-cobs-seen.txt";
	std::vector<std::string> seen;
	if (fs::exists(seenFile, ec))
		seen = readNameList(seenFile);
	else
		seen = shipped;
	const auto have = readNameList(mine);
	const auto uninstalled = readNameList(uninstalledListFile());
	bool changed = !fs::exists(seenFile, ec);
	for (auto& n : shipped) {
		if (std::find(seen.begin(), seen.end(), n) != seen.end())
			continue;
		seen.push_back(n);
		changed = true;
		if (std::find(have.begin(), have.end(), n) == have.end() && std::find(uninstalled.begin(), uninstalled.end(), n) == uninstalled.end()) {
			addToNameList(mine, n, "built in by Zeetures");
			fmt::print("* Built-in object \"{}\": added to your own builtin-cobs.txt\n", n);
		}
	}
	if (changed) {
		std::ofstream out(seenFile, std::ios::binary);
		out << "# The names in Zeetures's own builtin-cobs.txt already offered to\n"
			<< "# yours (each once, so one you take out stays out).\n";
		for (auto& n : seen)
			out << n << "\n";
	}
}

const std::vector<CobManager::Replacement>& CobManager::replacements() {
	static std::vector<Replacement> list;
	static bool read = false;
	if (read)
		return list;
	read = true;
	auto kinds = [](const std::string& text) {
		std::vector<std::array<int, 3>> out;
		std::istringstream in(text);
		std::string one;
		while (std::getline(in, one, ',')) {
			std::array<int, 3> k{};
			std::istringstream w(one);
			if (w >> k[0] >> k[1] >> k[2])
				out.push_back(k);
		}
		return out;
	};
	std::istringstream in(Additions::builtinText("replaced-cobs.txt"));
	std::string line;
	while (std::getline(in, line)) {
		line = trimmedName(line);
		std::vector<std::string> part;
		size_t at = 0;
		while (true) {
			size_t bar = line.find('|', at);
			part.push_back(trimmedName(line.substr(at, bar == std::string::npos ? std::string::npos : bar - at)));
			if (bar == std::string::npos)
				break;
			at = bar + 1;
		}
		if (part.size() != 4 || part[0].empty() || part[2].empty())
			continue;
		list.push_back({part[0], part[2], kinds(part[1]), kinds(part[3])});
	}
	return list;
}

bool CobManager::isReplaced(const std::string& name) {
	for (auto& r : replacements())
		if (r.original == name)
			return true;
	return false;
}

void CobManager::replaceInBuiltinList() {
	const fs::path mine = builtinListFile();
	std::error_code ec;
	if (engine.version != 2 || !fs::exists(mine, ec))
		return; // (Zeetures's own list never names an original)
	const auto have = readNameList(mine);
	for (auto& r : replacements()) {
		if (std::find(have.begin(), have.end(), r.original) == have.end())
			continue;
		removeFromNameList(mine, r.original);
		addToNameList(mine, r.ours, "built in by Zeetures in place of " + r.original);
		fmt::print("* Built-in object \"{}\": replaced by Zeetures's \"{}\" in your builtin-cobs.txt\n", r.original, r.ours);
	}
}

void CobManager::replaceInWorld() {
	if (engine.version != 2)
		return;
	CobManager cobs;
	bool listed = false;
	for (auto& r : replacements()) {
		auto isKind = [](Agent* a, const std::vector<std::array<int, 3>>& kinds) {
			for (auto& k : kinds)
				if (a->family == k[0] && a->genus == k[1] && a->species == k[2])
					return true;
			return false;
		};
		std::vector<std::shared_ptr<Agent>> old;
		bool haveOurs = false;
		for (auto& a : world.agents) {
			if (!a || a->isDying())
				continue;
			if (a->injectedFrom == r.original || isKind(a.get(), r.originalKinds))
				old.push_back(a);
			else if (a->injectedFrom == r.ours || isKind(a.get(), r.ourKinds))
				haveOurs = true;
		}
		if (old.empty())
			continue;
		// (its own remover is not run: the replacement takes over what it
		// changed, such as the Flood Volcano's rooms, and puts it back
		// properly when it is removed in turn)
		for (auto& a : old)
			a->kill();
		fmt::print("* Replaced \"{}\" in this world ({} of its objects taken away)\n", r.original, old.size());
		if (haveOurs)
			continue;
		if (!listed) {
			cobs.update();
			listed = true;
		}
		auto it = std::find_if(cobs.objects.begin(), cobs.objects.end(), [&](auto& o) { return o.name == r.ours; });
		if (it == cobs.objects.end()) {
			fmt::print("* Replacing \"{}\": no COB for Zeetures's \"{}\"\n", r.original, r.ours);
			continue;
		}
		try {
			cobs.inject(*it, true); // (as if added by hand: saved with the world)
			noteUsed(r.ours);
			fmt::print("* Replaced \"{}\" with Zeetures's \"{}\"\n", r.original, r.ours);
		} catch (std::exception& e) {
			fmt::print("* Replacing \"{}\" with \"{}\" failed: {}\n", r.original, r.ours, e.what());
		}
	}
}

fs::path CobManager::uninstalledListFile() {
	return getUserDataDir() / "uninstalled-cobs.txt";
}

bool CobManager::placeOncePerWorld(const CobFileInfo& info) {
	if (engine.version != 2 || !info.zeetures || !installOnlyAdds(info))
		return false;
	if (world.builtinPlaced.count(info.name))
		return true;
	// (one added by hand before is the one: nothing more)
	const bool have = std::any_of(world.agents.begin(), world.agents.end(), [&](auto& a) { return a && a->injectedFrom == info.name; });
	if (!have) {
		CobManager cobs;
		cobs.inject(info, true);
	}
	world.builtinPlaced.insert(info.name);
	fmt::print("* Built-in object \"{}\" {} (once in each world)\n", info.name, have ? "already here" : "placed");
	return true;
}

int CobManager::adoptHandAdded(const std::string& name) {
	int n = 0;
	for (auto& a : world.agents)
		if (a && a->injectedFrom == name) {
			a->injectedFrom.clear();
			n++;
		}
	auto& list = world.injectedCobs;
	list.erase(std::remove(list.begin(), list.end(), name), list.end());
	world.injectedScripts.erase(name);
	return n;
}

void CobManager::update() {
	objects.clear();

	for (auto cob : findCobFiles("*.cob")) {
		if (engine.version == 1) {
			c1cobfile cobfile;
			try {
				cobfile = read_c1cobfile(cob);
			} catch (std::exception& e) {
				fmt::print("* COB {} passed over: {}\n", cob.string(), e.what());
				continue;
			}
			objects.emplace_back(cobfile.name, cob);
			auto rcb = cob;
			rcb.replace_extension("rcb");
			if (!findCobFile(rcb).empty()) {
				objects.back().is_removable = true;
			}
		} else if (engine.version == 2) {
			// (one unreadable file in the folder is passed over, not the end
			// of the game: a Mac's "._Desert Garden.cob" stopped it)
			std::unique_ptr<c2cobfile> cobfileptr;
			try {
				cobfileptr = std::make_unique<c2cobfile>(cob);
			} catch (std::exception& e) {
				fmt::print("* COB {} passed over: {}\n", cob.string(), e.what());
				continue;
			}
			c2cobfile& cobfile = *cobfileptr;

			for (auto b : cobfile.blocks) {
				if (b->type != "agnt")
					continue;
				std::unique_ptr<cobAgentBlock> agent;
				try {
					agent = std::make_unique<cobAgentBlock>(b);
				} catch (std::exception& e) {
					fmt::print("* An object in COB {} passed over: {}\n", cob.string(), e.what());
					continue;
				}
				cobAgentBlock& a = *agent;
				objects.emplace_back(a.name, cob);
				auto& o = objects.back();
				if (a.removescript.size() > 0) {
					o.is_removable = true;
				}
				o.description = a.description;
				// the first classified object the install script makes
				std::string lower = to_ascii_lowercase(a.installscript);
				for (size_t at = lower.find("setv cls2"); at != std::string::npos; at = lower.find("setv cls2", at + 9)) {
					int f = 0, g = 0, sp = 0;
					if (sscanf(lower.c_str() + at + 9, "%d %d %d", &f, &g, &sp) != 3)
						continue;
					int cat = world.findCategory((unsigned char)f, (unsigned char)g, (unsigned short)sp);
					if (cat < 0)
						continue;
					o.category = cat;
					o.family = f, o.genus = g, o.species = sp;
					break;
				}
				std::error_code ec;
				auto t = fs::last_write_time(cob, ec);
				if (!ec) {
					// (file time to system time by the two clocks' "now":
					// MSVC's file_clock has no to_sys)
					auto sys = std::chrono::system_clock::now() + std::chrono::duration_cast<std::chrono::system_clock::duration>(t - fs::file_time_type::clock::now());
					o.added = std::chrono::duration_cast<std::chrono::seconds>(sys.time_since_epoch()).count();
				}
				std::string userdir = getUserDataDir().lexically_normal().string();
				o.imported = cob.lexically_normal().string().rfind(userdir, 0) == 0;
				o.zeetures = isZeeturesObjectFile(cob);
				// one of Zeetures's own comes to the hand if the hand can
				// carry what it makes (the Doozer, the fountain); one that
				// changes the world (the Flood Volcano) stays where it is,
				// and one with a place of its own (its install puts it at a
				// fixed spot: Baby's Milk beside the incubator) goes there,
				// unless the player ticks "Into the hand" (owner, 2026-12-19)
				if (o.zeetures) {
					size_t at = lower.find("setv attr");
					int attr = 0;
					static const std::regex ownPlace("mvto\\s+-?[0-9]+\\s+-?[0-9]+");
					o.toHand = at != std::string::npos && sscanf(lower.c_str() + at + 9, "%d", &attr) == 1 && (attr & 2) && !std::regex_search(lower, ownPlace);
				}
			}
		}
	}

	std::sort(objects.begin(), objects.end(), [](auto& a, auto& b) { return a.name < b.name; });
}

Image CobManager::getPicture(const CobFileInfo& info) {
	if (engine.version == 1) {
		c1cobfile cobfile = read_c1cobfile(info.filename);

		if (cobfile.picture.width > 0 && cobfile.picture.height > 0) {
			// TODO: don't require casting
			return cobfile.picture;
		}
	} else if (engine.version == 2) {
		c2cobfile cobfile(info.filename);

		for (auto b : cobfile.blocks) {
			if (b->type != "agnt")
				continue;
			cobAgentBlock a(b);
			if (a.name != info.name)
				continue;
			if (a.thumbnail.width > 0 && a.thumbnail.height > 0)
				return a.thumbnail;
			// none of its own (Zeetures's Doozer carries no picture of the
			// game's): the first picture its install script makes, from the
			// game's own sprite ("new: simp dooz 18 0 ...": dooz.s16, frame 0)
			std::istringstream in(to_ascii_lowercase(a.installscript));
			std::string word;
			while (std::getline(in, word, ',')) {
				std::istringstream w(word);
				std::string newc, kind, sprite;
				unsigned int count = 0, first = 0;
				if (!(w >> newc >> kind >> sprite >> count >> first) || newc != "new:")
					continue;
				if (!world.gallery)
					break;
				if (auto img = world.gallery->getImage(sprite, true); img && first < img->numframes())
					return img->getImageForFrame(first);
				break;
			}
			return {};
		}
	}
	return {};
}

// the CAOS for a C2 agent block: its scripts, then (withInstall) its install
// script; images and sounds it needs are written to the user data folder
static std::string c2AgentCaos(const std::filesystem::path& filename, const std::string& name, bool withInstall);
static std::vector<std::string> c2AgentScripts(const std::filesystem::path& filename, const std::string& name);

static fs::path usedFile() {
	return getUserDataDir() / "injector-used.txt";
}

// injector-used.txt: "seconds<TAB>name" lines, the latest for each name last
long long CobManager::lastUsed(const std::string& name) {
	std::ifstream in(usedFile());
	std::string line;
	long long when = 0;
	while (std::getline(in, line)) {
		auto tab = line.find('\t');
		if (tab != std::string::npos && line.substr(tab + 1) == name)
			when = atoll(line.c_str());
	}
	return when;
}

void CobManager::noteUsed(const std::string& name) {
	std::ofstream out(usedFile(), std::ios::app | std::ios::binary);
	out << (long long)std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count() << "\t" << name << "\n";
}

void CobManager::inject(const CobFileInfo& info, bool byHand) {
	std::string idata;
	if (engine.version == 1) {
		c1cobfile cobfile = read_c1cobfile(info.filename);
		for (auto s : cobfile.object_scripts) {
			idata += s + "\n";
		}
		for (auto s : cobfile.install_scripts) {
			idata += "iscr," + s + "\n";
		}
	} else if (engine.version == 2) {
		idata = c2AgentCaos(info.filename, info.name, true);
	}

	// by hand: the objects the install script makes are marked as injected
	// (and so, through NEW:, is anything they make later)
	std::set<Agent*> before;
	if (byHand)
		for (auto& a : world.agents)
			before.insert(a.get());

	// the view stays where it is (a playtester, 2026-12-10: added from the
	// injector or the Doctor shelf, even into the hand, the view went to
	// the incubator): C2 COBs' install scripts end with SYS: CAMT, the view
	// to the new object, which mostly stands by the incubator
	Camera* cam = engine.camera.get();
	const int camx = cam ? (int)cam->getX() : 0, camy = cam ? (int)cam->getY() : 0;
	const AgentRef camTracked = cam ? cam->trackedAgent() : AgentRef();
	// idata += "rscr\n";
	// (room changes its scripts make are the player's, kept with the world:
	// MapEdits.h)
	std::optional<MapEdits::PlayerCobScope> players;
	if (byHand)
		players.emplace();
	std::string result = engine.executeNetwork(idata);
	players.reset();
	if (cam && engine.version == 2 && ((int)cam->getX() != camx || (int)cam->getY() != camy) && !camTracked) {
		fmt::print("* Inject {}: the view kept where it was (its script moved it to {},{})\n", info.name, cam->getX(), cam->getY());
		cam->moveToGlobal(camx, camy, jump);
	}
	if (result.size()) {
		fmt::print("warning: injection returned data (error?): {}\n", result);
	}
	// the project's patches to scripts it just installed (the Anteater's,
	// 2026-11-13), as at a world load
	engine.applyScriptPatches(true);
	if (byHand && engine.version == 2) {
		for (auto& a : world.agents)
			if (a && !before.count(a.get()) && a->injectedFrom.empty())
				a->injectedFrom = info.name;
		if (std::find(world.injectedCobs.begin(), world.injectedCobs.end(), info.name) == world.injectedCobs.end())
			world.injectedCobs.push_back(info.name);
		world.injectedScripts[info.name] = c2AgentScripts(info.filename, info.name);
	}
}

// One script of a COB, with any ENDM before its last made STOP. The old
// engines took each of a COB's scripts on its own, and an ENDM in the middle
// of one stopped it there; the multi-vendors (derk5482, BoBCoB) end each
// case of their dispensing script that way ("...,mvto var1 var0,endm,else,
// doif pose eq 5,..."). Here a COB's scripts are read as one text, where the
// first ENDM ends the script: the rest of it ran as install script, and its
// ENDM stopped that before the vendor was made (a playtester, 2026-12-17:
// "cobs that don't show up in the game").
std::string CobManager::oneScript(const std::string& text) {
	std::vector<size_t> ends;
	int depth = 0; // inside [a string]
	bool quoted = false; // inside "a string"
	for (size_t i = 0; i < text.size(); i++) {
		char c = text[i];
		if (quoted) {
			if (c == '"')
				quoted = false;
			continue;
		}
		if (c == '"' && depth == 0) {
			quoted = true;
			continue;
		}
		if (c == '[')
			depth++;
		else if (c == ']' && depth > 0)
			depth--;
		if (depth || i + 4 > text.size())
			continue;
		auto sep = [](char ch) { return ch == ',' || std::isspace((unsigned char)ch); };
		if ((i == 0 || sep(text[i - 1])) && (i + 4 == text.size() || sep(text[i + 4])) && to_ascii_lowercase(text.substr(i, 4)) == "endm")
			ends.push_back(i);
	}
	if (ends.size() < 2)
		return text;
	std::string out = text;
	for (size_t k = 0; k + 1 < ends.size(); k++)
		out.replace(ends[k], 4, "stop");
	return out;
}

static std::string c2AgentCaos(const std::filesystem::path& filename, const std::string& name, bool withInstall) {
	std::string idata;
	c2cobfile cobfile(filename);
	auto block = find_if(cobfile.blocks, [&](auto& b) {
		return b->type == "agnt" && cobAgentBlock(b).name == name;
	});
	if (!block) {
		throw Exception(fmt::format("Couldn't find agent {}", name));
	}
	cobAgentBlock a(*block);

	// dependencies
	assert(a.deptypes.size() == a.depnames.size());
	for (size_t i = 0; i < a.deptypes.size(); i++) {
		int deptype = a.deptypes[i];
		std::string depname = a.depnames[i];

		fs::path resourcedir;
		if (deptype == 0) {
			if (!findImageFile(depname).empty())
				continue; // TODO: update file if necessary?
		} else if (deptype == 1) {
			if (!findSoundFile(depname).empty())
				continue; // TODO: update file if necessary?
		} else {
			throw Exception("Unknown dependency type " + std::to_string(deptype));
		}

		auto depBlock = find_if(cobfile.blocks, [&](auto& b) {
			return b->type == "file" && cobFileBlock(b).filetype == deptype && cobFileBlock(b).filename == depname;
		});
		if (!depBlock) {
			throw Exception(fmt::format("Couldn't find dependency {} (type {})", depname, deptype));
		}
		cobFileBlock f(*depBlock);

		FileWriter output = [&] {
			if (deptype == 0) {
				return createUserImageFile(depname);
			} else if (deptype == 1) {
				return createUserSoundFile(depname);
			} else {
				throw Exception("Unknown dependency type " + std::to_string(deptype));
			}
		}();

		output.write((char*)f.getFileContents(), f.filesize);
	}

	for (auto s : a.scripts) {
		idata += CobManager::oneScript(s) + "\n";
	}
	if (withInstall)
		idata += "iscr," + CobManager::oneScript(a.installscript) + "\n";
	return idata;
}

bool CobManager::installOnlyAdds(const CobFileInfo& info) {
	if (engine.version != 2)
		return false;
	try {
		c2cobfile cobfile(info.filename);
		auto block = find_if(cobfile.blocks, [&](auto& b) {
			return b->type == "agnt" && cobAgentBlock(b).name == info.name;
		});
		if (!block)
			return false;
		std::string s = cobAgentBlock(*block).installscript;
		std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
		return s.find("new:") != std::string::npos && s.find("kill") == std::string::npos;
	} catch (std::exception&) {
		return false;
	}
}

// the scripts of a C2 COB agent, one per entry (no install script)
static std::vector<std::string> c2AgentScripts(const std::filesystem::path& filename, const std::string& name) {
	c2cobfile cobfile(filename);
	auto block = find_if(cobfile.blocks, [&](auto& b) {
		return b->type == "agnt" && cobAgentBlock(b).name == name;
	});
	if (!block)
		return {};
	cobAgentBlock a(*block);
	return a.scripts;
}

bool CobManager::reinstallScripts(const std::string& agentname, std::string& error) {
	// the copy saved with the world first: the COB file may be gone
	if (auto saved = world.injectedScripts.find(agentname); saved != world.injectedScripts.end() && !saved->second.empty()) {
		std::string idata;
		for (auto& s : saved->second)
			idata += CobManager::oneScript(s) + "\n";
		std::string result = engine.executeNetwork(idata);
		if (!result.empty()) {
			error = result;
			return false;
		}
		return true;
	}
	CobManager cobs;
	cobs.update();
	auto it = std::find_if(cobs.objects.begin(), cobs.objects.end(), [&](auto& o) { return o.name == agentname; });
	if (it == cobs.objects.end()) {
		error = "no COB has it";
		return false;
	}
	try {
		std::string result = engine.executeNetwork(c2AgentCaos(it->filename, agentname, false));
		if (!result.empty()) {
			error = result;
			return false;
		}
		world.injectedScripts[agentname] = c2AgentScripts(it->filename, agentname);
	} catch (std::exception& e) {
		error = e.what();
		return false;
	}
	return true;
}

std::string CobManager::remove(const CobFileInfo& info, bool byHand) {
	std::string rdata;
	if (engine.version == 1) {
		auto rcbpath = findCobFile(with_extension(info.filename.filename(), "rcb"));
		c1cobfile cobfile = read_c1cobfile(rcbpath);
		for (auto s : cobfile.install_scripts) {
			rdata += s + "\n";
		}

	} else if (engine.version == 2) {
		c2cobfile cobfile(info.filename);
		auto block = find_if(cobfile.blocks, [&](auto& b) {
			return b->type == "agnt" && cobAgentBlock(b).name == info.name;
		});
		if (!block) {
			throw Exception(fmt::format("Couldn't find agent {}", info.name));
		}
		cobAgentBlock a(*block);

		rdata = oneScript(a.removescript);
	}

	rdata += "\nrscr\n";
	std::optional<MapEdits::PlayerCobScope> players; // (as for inject)
	if (byHand)
		players.emplace();
	std::string result = engine.executeNetwork(rdata);
	players.reset();
	std::string note;
	if (result.size()) {
		fmt::print("warning: removal returned data (error?): {}\n", result);
		// its own script stopped part way, so the objects added from the
		// injector go anyway: the Flying Saucer's starts with the creature
		// it last beamed up, and with none yet stopped before removing a
		// thing (a playtester's video, 0.77.1, 2026-12-13)
		if (engine.version == 2) {
			int n = 0;
			for (auto& a : world.agents)
				if (a && !a->isDying() && a->injectedFrom == info.name) {
					a->kill();
					n++;
				}
			fmt::print("* Remove {}: its removal script failed; {} object(s) added from the injector removed\n", info.name, n);
			note = n ? fmt::format("{}'s own removal script failed part way, so the ones you added were taken out.", info.name)
					 : fmt::format("{}'s own removal script failed part way, and some may still be in the world.", info.name);
		}
	}
	// removed: its scripts are no longer installed when the world loads
	if (byHand) {
		auto& list = world.injectedCobs;
		list.erase(std::remove(list.begin(), list.end(), info.name), list.end());
	}
	return note;
}