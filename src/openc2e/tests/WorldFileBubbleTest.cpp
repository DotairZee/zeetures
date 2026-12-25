#include "common/io/SpanReader.h"
#include "openc2e/Engine.h"
#include "openc2e/SFCFile.h"

#include <functional>
#include <gtest/gtest.h>
#include <map>
#include <stdint.h>
#include <string>
#include <vector>

// A Creatures 2 world file saved while someone was speaking holds the speech
// bubble as an object. It has to be read exactly, or everything after it is
// read wrongly, and it is not brought into the world. The files here are made
// up, written to the layout SFCFile reads.
namespace {

class MadeUpWorld {
  public:
	std::vector<uint8_t> bytes;

	void u8(uint8_t v) { bytes.push_back(v); }
	void u16(uint16_t v) {
		u8(v & 0xff);
		u8(v >> 8);
	}
	void u32(uint32_t v) {
		u16(v & 0xffff);
		u16(v >> 16);
	}
	void raw(const std::string& s) { bytes.insert(bytes.end(), s.begin(), s.end()); }
	void fill(size_t n, uint8_t v = 0) { bytes.insert(bytes.end(), n, v); }
	// text in a field of a fixed length, what follows its end left over
	void field(const std::string& s, size_t n) {
		raw(s);
		u8(0);
		fill(n - s.size() - 1, 'x');
	}

	// begins a record; returns the number later references to it use
	uint16_t begin(const std::string& name) {
		auto it = classes.find(name);
		if (it == classes.end()) {
			u16(0xffff);
			u16(2);
			u16(name.size());
			raw(name);
			classes[name] = ++last;
		} else
			u16(0x8000 | it->second);
		return ++last;
	}

	void gallery() {
		begin("CGallery");
		u32(0); // pictures
		raw("test");
		u32(0);
		u32(0);
	}

	uint16_t simpleObject(const std::string& name, uint32_t unid) {
		uint16_t me = begin(name);
		u8(1); // genus
		u8(2); // family
		u16(0);
		u16(3); // species
		u32(unid);
		u8(0);
		u16(0); // attributes
		u16(0);
		fill(16); // its limits
		u16(0); // carried by nothing
		u8(0);
		gallery();
		u32(0); // timer
		u32(0);
		u16(0); // points to nothing
		u32(0); // no sound
		fill(400); // variables
		fill(1 + 7 * 4); // size, range and physics
		u16(0); // no room
		fill(4 + 1 + 1);
		u32(0); // no scripts
		begin("Entity");
		gallery();
		fill(2 + 3 * 4 + 1);
		fill(4 + 3 + 1);
		u16(0); // no handles, no points
		u16(0);
		return me;
	}

	// the bubble's own part: how long it has left, who said it, the words
	void bubbleEnd(const std::string& text, uint32_t speaker) {
		u8(5);
		u32(speaker);
		field(text, 37);
		u32(1);
		fill(6);
	}

	void start(uint32_t objects) {
		begin("MapData");
		u32(1); // Creatures 2
		fill(12);
		gallery();
		u32(0); // no rooms
		fill(600); // the empty slots for them
		u32(objects);
	}

	void finish(uint32_t macros = 0, const std::function<void()>& writeMacros = [] {}) {
		u32(0); // scenery
		u32(0); // scripts
		u32(1234); // the view
		u32(567);
		u16(0); // nobody selected
		fill(6 * 5); // favorite places
		u16(0); // no typed text
		u32(macros);
		writeMacros();
	}

  private:
	std::map<std::string, uint16_t> classes;
	uint16_t last = 0;
};

class WorldFileBubbleTest : public ::testing::Test {
  protected:
	std::string gametype;
	void SetUp() override {
		gametype = engine.gametype;
		engine.gametype = "c2";
	}
	void TearDown() override { engine.gametype = gametype; }

	static void read(SFCFile& sfc, const MadeUpWorld& w) {
		SpanReader in(w.bytes);
		sfc.read(&in);
	}
	// what follows the objects is where it should be
	static void expectReadToTheEnd(const SFCFile& sfc) {
		EXPECT_EQ(sfc.scrollx, 1234u);
		EXPECT_EQ(sfc.scrolly, 567u);
		EXPECT_TRUE(sfc.tail.empty());
	}
};

TEST_F(WorldFileBubbleTest, BubbleIsReadAndNotBroughtIn) {
	MadeUpWorld w;
	w.start(3);
	w.simpleObject("SimpleObject", 100);
	w.simpleObject("Bubble", 101);
	w.bubbleEnd("made up words", 0x20064); // (its low half could pass for a reference)
	w.simpleObject("SimpleObject", 102);
	w.finish();

	SFCFile sfc;
	read(sfc, w);
	expectReadToTheEnd(sfc);
	ASSERT_EQ(sfc.objects.size(), 3u); // (it keeps its place: saves count by it)
	auto* bubble = dynamic_cast<SFCBubble*>(sfc.objects[1]);
	ASSERT_TRUE(bubble);
	EXPECT_EQ(bubble->text, "made up words");
	EXPECT_EQ(bubble->creator, 0x20064u);
	EXPECT_EQ(sfc.objects[2]->unid, 102u);

	bubble->copyToWorld();
	EXPECT_EQ(bubble->copiedAgent(), nullptr);
}

TEST_F(WorldFileBubbleTest, SeveralBubblesAndTheLongestText) {
	MadeUpWorld w;
	const std::string longest(36, 'w');
	w.start(3);
	w.simpleObject("Bubble", 101);
	w.bubbleEnd(longest, 7);
	w.simpleObject("Bubble", 102);
	w.bubbleEnd("", 7);
	w.simpleObject("SimpleObject", 103);
	w.finish();

	SFCFile sfc;
	read(sfc, w);
	expectReadToTheEnd(sfc);
	ASSERT_EQ(sfc.objects.size(), 3u);
	EXPECT_EQ(dynamic_cast<SFCBubble*>(sfc.objects[0])->text, longest);
	EXPECT_EQ(dynamic_cast<SFCBubble*>(sfc.objects[1])->text, "");
	EXPECT_EQ(sfc.objects[2]->unid, 103u);
}

TEST_F(WorldFileBubbleTest, HandHoldingItsBubble) {
	MadeUpWorld w;
	w.start(2);
	w.simpleObject("PointerTool", 100);
	w.u32(2);
	w.u32(2);
	uint16_t bubble = w.simpleObject("Bubble", 101);
	w.bubbleEnd("typed words", 100);
	w.u32(0);
	w.field("typed words", 37);
	w.u16(bubble);
	w.finish();

	SFCFile sfc;
	read(sfc, w);
	expectReadToTheEnd(sfc);
	ASSERT_EQ(sfc.objects.size(), 2u);
	ASSERT_TRUE(dynamic_cast<SFCBubble*>(sfc.objects[1]));
	EXPECT_EQ(dynamic_cast<SFCBubble*>(sfc.objects[1])->text, "typed words");
}

TEST_F(WorldFileBubbleTest, HandWithoutABubble) {
	MadeUpWorld w;
	w.start(1);
	w.simpleObject("PointerTool", 100);
	w.u32(2);
	w.u32(2);
	w.fill(6);
	w.field("", 37);
	w.finish();

	SFCFile sfc;
	read(sfc, w);
	expectReadToTheEnd(sfc);
}

TEST_F(WorldFileBubbleTest, RunningScriptOfABubbleIsLeftOut) {
	MadeUpWorld w;
	w.start(1);
	uint16_t bubble = w.simpleObject("Bubble", 101);
	w.bubbleEnd("hm", 100);
	w.finish(1, [&] {
		w.begin("Macro");
		w.fill(12);
		w.u8(4);
		w.raw("endm");
		w.fill(8 + 480);
		w.u16(bubble);
		w.fill(6); // no other references
		w.fill(18 + 16);
	});

	SFCFile sfc;
	read(sfc, w);
	expectReadToTheEnd(sfc);
	ASSERT_EQ(sfc.macros.size(), 1u);
	sfc.macros[0]->activate(); // (nothing to run it on)
}

TEST_F(WorldFileBubbleTest, UnknownRecordIsAnError) {
	MadeUpWorld w;
	w.start(1);
	w.begin("Mystery");
	SFCFile sfc;
	EXPECT_THROW(read(sfc, w), std::exception);
}

} // namespace
