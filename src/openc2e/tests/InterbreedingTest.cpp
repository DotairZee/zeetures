// Which kinds may have young together (Interbreeding.h): every setting in
// Preferences > World, for every pair of kinds; and how their genes cross.
#include "common/io/SpanReader.h"
#include "fileformats/genomeFile.h"
#include "openc2e/creatures/Breeding.h"
#include "openc2e/creatures/Interbreeding.h"

#include <gtest/gtest.h>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

using namespace Interbreeding;

TEST(Interbreeding, EachKindAlwaysBreedsWithItsOwn) {
	for (int s = 0; s < SETTING_COUNT; s++)
		for (int g = 0; g <= 3; g++)
			EXPECT_TRUE(allowed(s, g, g)) << s << " " << g;
}

TEST(Interbreeding, TheSettingsPairWhatTheySay) {
	const int norn = 0, grendel = 1, ettin = 2;
	struct {
		int setting;
		bool ng, ne, ge;
	} rows[] = {{NONE, false, false, false}, {ALL, true, true, true}, {NORNS_GRENDELS, true, false, false},
		{NORNS_ETTINS, false, true, false}, {ETTINS_GRENDELS, false, false, true}};
	for (auto& r : rows) {
		EXPECT_EQ(allowed(r.setting, norn, grendel), r.ng) << r.setting;
		EXPECT_EQ(allowed(r.setting, grendel, norn), r.ng) << r.setting;
		EXPECT_EQ(allowed(r.setting, norn, ettin), r.ne) << r.setting;
		EXPECT_EQ(allowed(r.setting, ettin, norn), r.ne) << r.setting;
		EXPECT_EQ(allowed(r.setting, grendel, ettin), r.ge) << r.setting;
		EXPECT_EQ(allowed(r.setting, ettin, grendel), r.ge) << r.setting;
	}
}

TEST(Interbreeding, GeatsGoWithNorns) {
	EXPECT_TRUE(allowed(NORNS_GRENDELS, 3, 1));
	EXPECT_FALSE(allowed(NORNS_GRENDELS, 3, 2));
	EXPECT_FALSE(allowed(NORNS_GRENDELS, 3, 0)); // (still two kinds)
	EXPECT_TRUE(allowed(ALL, 3, 0));
	EXPECT_FALSE(allowed(ALL, -1, 0));
	EXPECT_FALSE(allowed(ALL, 0, 4));
}

TEST(Interbreeding, ThePartnersUnderEachSetting) {
	EXPECT_EQ(partners(1, NONE), 0b0010u);
	EXPECT_EQ(partners(0, NORNS_ETTINS), 0b0101u);
	EXPECT_EQ(partners(1, NORNS_ETTINS), 0b0010u);
	EXPECT_EQ(partners(2, NORNS_ETTINS), 0b1101u);
}

TEST(Interbreeding, TheSettingsWordsReadBack) {
	for (int s = 0; s < SETTING_COUNT; s++)
		EXPECT_EQ(settingFromKey(settingKey(s)), s);
	EXPECT_EQ(settingFromKey("cats"), -1);
	EXPECT_EQ(std::string(settingName(99)), settingName(NONE));
}

// ---- organs that only work together (Breeding.cpp organsThatGoTogether) ----
namespace {
struct Dna {
	std::vector<uint8_t> b{'d', 'n', 'a', '2'};
	// (no flags and no weighting: nothing changes by chance)
	Dna& gene(uint8_t type, uint8_t subtype, uint8_t id, std::vector<uint8_t> data) {
		for (char c : std::string("gene"))
			b.push_back((uint8_t)c);
		for (uint8_t v : {type, subtype, id, (uint8_t)0, (uint8_t)0, (uint8_t)0, (uint8_t)0})
			b.push_back(v);
		b.insert(b.end(), data.begin(), data.end());
		return *this;
	}
	Dna& organ(uint8_t id) { return gene(3, 0, id, {6, 255, 1, 1, 16}); }
	Dna& emitter(uint8_t id, uint8_t chem) { return gene(1, 1, id, {0, 9, 16, chem, 0, 2, 232, 0}); }
	Dna& reaction(uint8_t id, uint8_t in1, uint8_t in2, uint8_t out) { return gene(1, 2, id, {1, in1, 1, in2, 1, out, 1, 0, 40}); }
	genomeFile read() {
		std::vector<uint8_t> all = b;
		for (char c : std::string("gend"))
			all.push_back((uint8_t)c);
		genomeFile g;
		SpanReader r(std::span<const uint8_t>(all.data(), all.size()));
		r >> g;
		return g;
	}
};
// does the genome give out this chemical, and does any reaction want it?
std::pair<bool, bool> givesAndWants(const genomeFile& g, int chem) {
	bool gives = false, wants = false;
	for (auto& gn : g.genes) {
		if (auto* e = dynamic_cast<bioEmitterGene*>(gn.get()))
			gives = gives || e->chemical == chem;
		if (auto* r = dynamic_cast<bioReactionGene*>(gn.get()))
			for (int k = 0; k < 2; k++)
				wants = wants || r->reactant[k] == chem;
	}
	return {gives, wants};
}
} // namespace

TEST(Interbreeding, OrgansThatShareAMessengerComeFromOneParent) {
	// one kind stores sugar on a messenger (179) from another organ, a long
	// way off along the genome; the other kind stores it without
	Dna a, b;
	a.organ(1).reaction(1, 70, 179, 69);
	b.organ(1).reaction(1, 70, 0, 69);
	for (int i = 0; i < 120; i++) {
		a.organ((uint8_t)(20 + i)).reaction((uint8_t)(20 + i), 10, 0, 11);
		b.organ((uint8_t)(20 + i)).reaction((uint8_t)(20 + i), 10, 0, 12);
	}
	a.organ(2).emitter(1, 179);
	b.organ(2).emitter(1, 5);
	int with = 0, mixed = 0;
	const int N = 300;
	for (int n = 0; n < N; n++) {
		genomeFile mum = (n % 2 ? a : b).read(), dad = (n % 2 ? b : a).read();
		auto child = crossGenomes(mum, dad, "MUM1", "DAD1");
		ASSERT_EQ(child->genes.size(), mum.genes.size());
		auto [gives, wants] = givesAndWants(*child, 179);
		EXPECT_EQ(gives, wants);
		with += gives;
		// (the organs between still come from both)
		int elevens = 0;
		for (auto& gn : child->genes)
			if (auto* r = dynamic_cast<bioReactionGene*>(gn.get()))
				elevens += r->reactant[2] == 11;
		mixed += elevens > 0 && elevens < 120;
	}
	EXPECT_GT(with, N / 4);
	EXPECT_LT(with, 3 * N / 4);
	EXPECT_GT(mixed, N / 2);
}
