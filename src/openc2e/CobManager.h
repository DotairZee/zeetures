#pragma once

#include "common/Image.h"

#include <filesystem>
#include <array>
#include <string>
#include <vector>

class CobManager {
  public:
	struct CobFileInfo {
		CobFileInfo(std::string name_, std::filesystem::path filename_)
			: name(name_), filename(filename_) {}
		std::string name;
		std::filesystem::path filename;
		bool is_removable = false;
		// for the Agent Injector (C2): the COB's description; the category of
		// the first classified object its install script makes (helpers in
		// genus 1 are passed over; -1: none) and that classifier; when the
		// file was added (its modification time); whether it is in the
		// player's own data folder (imported) rather than the game's
		std::string description;
		int category = -1;
		int family = 0, genus = 0, species = 0;
		long long added = 0;
		bool imported = false;
		// one Zeetures ships (zeetures-art/objects): it goes into the hand
		bool zeetures = false;
		// one of those, whose objects the hand can carry: always into the hand
		bool toHand = false;
	};

	std::vector<CobFileInfo> objects;

	void update();
	// a list of agent names, one per line (# starts a comment), as in the
	// Additions folder's builtin-cobs.txt and hidden-cobs.txt; empty if none
	static std::vector<std::string> readNameList(const std::filesystem::path& file);
	// adds a name to such a list (after a comment line, if given), or takes
	// it out (with the comment written for it, if that is just above);
	// false if the file could not be written
	static bool addToNameList(const std::filesystem::path& file, const std::string& name, const std::string& comment);
	static bool removeFromNameList(const std::filesystem::path& file, const std::string& name);
	// C2 (owner, 2026-11-13): the lists the Agent Injector keeps. Built into
	// every world: the Additions folder's builtin-cobs.txt. Uninstalled:
	// uninstalled-cobs.txt in the user data folder (left out of the
	// injector; the COB files themselves are kept).
	static std::filesystem::path builtinListFile();
	// names Zeetures later adds to its built-in list reach a player who has
	// a list of their own, once (CobManager.cpp); run before the list is read
	static void mergeShippedBuiltins();
	static std::filesystem::path uninstalledListFile();
	// C2 (owner, 2026-12-16, a standing rule): a COB that Zeetures has its
	// own version of is replaced by that version wherever it is found: not
	// offered in the Agent Injector, swapped in the player's built-in list,
	// and in a world that has its objects, those go and Zeetures's comes.
	// The pairs are in Zeetures's own replaced-cobs.txt (Additions), never
	// the player's copy: "original | its objects' classifiers | Zeetures's
	// | its objects' classifiers".
	struct Replacement {
		std::string original, ours;
		std::vector<std::array<int, 3>> originalKinds, ourKinds;
	};
	static const std::vector<Replacement>& replacements();
	static bool isReplaced(const std::string& name);
	// one script of a COB, any ENDM before its last made STOP (the old
	// engines ran each script on its own: an ENDM in its middle stopped it)
	static std::string oneScript(const std::string& text);
	static void replaceInBuiltinList();
	static void replaceInWorld();
	// objects from this COB in the world that the player added by hand
	// become like built-in ones: no longer saved with the world (the
	// built-in list makes them anew at each load). Returns how many.
	static int adoptHandAdded(const std::string& name);
	// C2: whether the install script of the COB agent only adds objects
	// (makes some and kills none), so a built-in one would leave another
	// set at each load if what it made were kept
	static bool installOnlyAdds(const CobFileInfo& info);
	// C2: a built-in object placed once in each world, then kept like one
	// added by hand (saved where it is, its scripts with it), rather than
	// made anew at each load: Zeetures's own that only add, as the Doozer and
	// the water fountain, when a player builds one in (2026-12-14: a moved
	// fountain went back to the incubator at each load, and a world with one
	// added by hand got a second). Places it now if this world has none yet;
	// true if it is one.
	static bool placeOncePerWorld(const CobFileInfo& info);
	Image getPicture(const CobFileInfo& info);
	// byHand: added from the Agent Injector, so the objects it makes are
	// saved with the world and its scripts installed again at each load
	void inject(const CobFileInfo& info, bool byHand = false);
	// runs its removal script; a note for the player if that failed (empty if not)
	std::string remove(const CobFileInfo& info, bool byHand = false);
	// when each object was last added from the Agent Injector (seconds since
	// 1970), kept in injector-used.txt in the user data folder
	static long long lastUsed(const std::string& name);
	static void noteUsed(const std::string& name);
	// a world load: the scripts of the C2 agent of that name (and any image
	// or sound it needs), without its install script; false if no COB has it
	static bool reinstallScripts(const std::string& agentname, std::string& error);
};