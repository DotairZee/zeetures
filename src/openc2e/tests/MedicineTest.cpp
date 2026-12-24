// Zeetures's medicines (creatures/Medicine.h): each medicine chemical takes
// its own symptom away and nothing else, faster the more there is; it fades
// by itself only where the genome gives its slot no half-life; and a dose
// outlasts what an illness makes, so the symptom stays down while it lasts.

#include "openc2e/creatures/Medicine.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <vector>

namespace {
struct Blood {
	std::vector<unsigned char> chem = std::vector<unsigned char>(256, 0);
	std::vector<unsigned char> halflives = std::vector<unsigned char>(256, 0);
};
} // namespace

TEST(Medicine, EachTakesItsOwnSymptom) {
	const int pairs[3][3] = {{Medicine::COUGH_SUPPRESSANT, 233, 64}, {Medicine::FEVER_REDUCER, 235, 64}, {Medicine::PAIN_RELIEVER, 1, 24}};
	for (auto& p : pairs) {
		Blood b;
		b.chem[233] = b.chem[235] = b.chem[1] = b.chem[232] = b.chem[243] = 100;
		b.chem[p[0]] = 150;
		Medicine::step(b.chem.data(), b.halflives.data(), 1);
		for (int c : {233, 235, 1})
			EXPECT_EQ(b.chem[c], c == p[1] ? 100 - (1 + 150 / p[2]) : 100) << "medicine " << p[0] << " chemical " << c;
		EXPECT_EQ(b.chem[232], 100); // sneezing: no medicine for it
		EXPECT_EQ(b.chem[243], 100); // the antibody: untouched
	}
}

TEST(Medicine, FadesOnlyWhereTheGenomeGivesNoHalfLife) {
	Blood b;
	b.chem[Medicine::COUGH_SUPPRESSANT] = 150;
	for (unsigned int s = 0; s < 60; s++)
		Medicine::step(b.chem.data(), b.halflives.data(), s);
	EXPECT_EQ(b.chem[Medicine::COUGH_SUPPRESSANT], 140); // 1 every 6 steps
	EXPECT_TRUE(Medicine::fadesItself(Medicine::COUGH_SUPPRESSANT, b.halflives.data()));
	b.halflives[Medicine::COUGH_SUPPRESSANT] = 64; // a genome that uses the slot
	EXPECT_FALSE(Medicine::fadesItself(Medicine::COUGH_SUPPRESSANT, b.halflives.data()));
	for (unsigned int s = 0; s < 60; s++)
		Medicine::step(b.chem.data(), b.halflives.data(), s);
	EXPECT_EQ(b.chem[Medicine::COUGH_SUPPRESSANT], 140); // left to the genome's half-life
	EXPECT_FALSE(Medicine::fadesItself(70, nullptr)); // not a medicine
}

TEST(Medicine, ADoseOutlastsWhatAnIllnessMakes) {
	// an illness adds 16 of its symptom every 50 ticks (25 steps); a dose of
	// 150 keeps it under the cough's threshold (42) until it is gone
	Blood b;
	b.chem[Medicine::COUGH_SUPPRESSANT] = 150;
	unsigned int s = 0;
	for (; b.chem[Medicine::COUGH_SUPPRESSANT] > 0; s++) {
		if (s % 25 == 0)
			b.chem[233] = (unsigned char)std::min(255, b.chem[233] + 16);
		Medicine::step(b.chem.data(), b.halflives.data(), s);
		ASSERT_LT(b.chem[233], 42) << "step " << s;
	}
	EXPECT_NEAR(s * 2, 1800, 12); // about three minutes of play
}

TEST(Medicine, DosesTopUpNeverPastTheMost) {
	Blood b;
	b.chem[Medicine::PAIN_RELIEVER] = 250; // two painkillers at once
	Medicine::step(b.chem.data(), b.halflives.data(), 1);
	EXPECT_EQ(b.chem[Medicine::PAIN_RELIEVER], Medicine::mostInBlood);
}
