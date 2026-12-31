// Damaged or hostile files: each must be refused with an exception (or read
// as far as it goes), never write or read past the memory made for it. Found
// in the security review of 2026-12-31; best run with AddressSanitizer.
#include "common/endianlove.h"
#include "common/io/SpanReader.h"
#include "fileformats/PrayFileReader.h"
#include "fileformats/blkImage.h"
#include "fileformats/bmpImage.h"
#include "fileformats/c16Image.h"
#include "fileformats/c1cobfile.h"
#include "fileformats/c2cobfile.h"
#include "fileformats/catalogueFile.h"
#include "fileformats/cfgFile.h"
#include "fileformats/mngparser.h"
#include "fileformats/pngImage.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <string>

namespace {

struct Bytes {
	std::vector<uint8_t> d;
	Bytes& u8(unsigned int v) {
		d.push_back(static_cast<uint8_t>(v));
		return *this;
	}
	Bytes& u16(unsigned int v) { return u8(v & 255).u8(v >> 8 & 255); }
	Bytes& u32(uint32_t v) { return u16(v & 0xffff).u16(v >> 16); }
	Bytes& be32(uint32_t v) { return u8(v >> 24).u8(v >> 16 & 255).u8(v >> 8 & 255).u8(v & 255); }
	Bytes& text(const std::string& s) {
		d.insert(d.end(), s.begin(), s.end());
		return *this;
	}
	Bytes& fill(size_t n, uint8_t v = 0) {
		d.insert(d.end(), n, v);
		return *this;
	}
};

Bytes bmp(uint32_t w, uint32_t h, unsigned int bits, unsigned int compression, uint32_t size, uint32_t colors) {
	Bytes b;
	b.text("BM").fill(12).u32(40).u32(w).u32(h).u16(1).u16(bits).u32(compression).u32(size).u32(0).u32(0).u32(colors).u32(0);
	return b;
}

Image readBmp(const Bytes& b) {
	SpanReader r(b.d);
	return ReadBmpFile(r);
}

Bytes cob2(const std::string& name, uint32_t says, size_t holds) {
	Bytes b;
	b.text("cob2").text("file").u32(static_cast<uint32_t>(10 + name.size() + 1 + holds));
	b.u16(0).u32(0).u32(says).text(name).u8(0).fill(holds, 'x');
	return b;
}

} // namespace

TEST(damaged, c1_cob_picture) {
	Bytes b;
	b.u16(1).u16(1).u32(1).u32(1).u32(1).u16(0).u16(0).u32(0).u32(0x10000).u32(0x10000).u16(0).fill(70000);
	SpanReader r(b.d);
	EXPECT_ANY_THROW(read_c1cobfile(r));
}

TEST(damaged, c16_run_past_the_picture) {
	Bytes b;
	b.u32(3).u16(1).u32(14).u16(1).u16(1).u16(1000 << 1 | 1).fill(2000).u16(0).u16(0);
	SpanReader r(b.d);
	EXPECT_ANY_THROW(ReadC16File(r));
	Bytes good;
	good.u32(3).u16(1).u32(14).u16(2).u16(1).u16(2 << 1 | 1).u16(7).u16(9).u16(0).u16(0);
	SpanReader g(good.d);
	EXPECT_EQ(ReadC16File(g).size(), 1u);
}

TEST(damaged, bmp) {
	// lines past the last, in both packed kinds
	Bytes b = bmp(4, 1, 4, 2, 40, 16);
	b.fill(64);
	for (int i = 0; i < 18; i++)
		b.u8(0).u8(0);
	b.u8(4).u8(0x11).u8(0).u8(1);
	EXPECT_NO_THROW(readBmp(b));
	b = bmp(4, 1, 8, 1, 6, 2);
	b.fill(8).u8(0).u8(200).fill(4);
	EXPECT_ANY_THROW(readBmp(b)); // (says 200 pixels follow)
	b = bmp(4, 1, 4, 2, 2, 2);
	b.fill(8).u8(4).u8(0x11);
	EXPECT_ANY_THROW(readBmp(b)); // (never ends)
	EXPECT_ANY_THROW(readBmp(bmp(0x10000, 0x10000, 8, 0, 0, 2).fill(8)));
	b = bmp(2, 1, 8, 0, 0, 2);
	b.fill(8).fill(4, 0xff);
	EXPECT_EQ(readBmp(b).palette.size(), 256u); // (a pixel names a color it does not have)
	// an odd width, four bits a pixel
	b = bmp(3, 2, 4, 0, 0, 16);
	b.fill(64).u8(0x12).u8(0x30).u16(0).u8(0x45).u8(0x60).u16(0);
	Image odd = readBmp(b);
	EXPECT_EQ(std::vector<uint8_t>(odd.data.begin(), odd.data.end()), (std::vector<uint8_t>{4, 5, 6, 1, 2, 3}));
}

TEST(damaged, blk) {
	Bytes b;
	b.u32(1).u16(512).u16(1).u16(512);
	for (uint32_t i = 0; i < 512; i++)
		b.u32(0).u16(128).u16(128);
	b.fill(40000);
	SpanReader r(b.d);
	EXPECT_ANY_THROW(ReadBlkFile(r));
}

TEST(damaged, png) {
	Bytes b;
	b.text("\x89PNG\r\n\x1a\n").be32(2).text("IHDR").u16(0).be32(0);
	SpanReader r(b.d);
	EXPECT_ANY_THROW(ReadPngFile(r));
	Bytes big;
	big.text("\x89PNG\r\n\x1a\n").be32(13).text("IHDR").be32(4294760058u).be32(1073793636u).u8(8).u8(6).u8(0).u8(0).u8(0).be32(0);
	SpanReader rb(big.d);
	EXPECT_ANY_THROW(ReadPngFile(rb));
}

TEST(damaged, c2_cob_file_longer_than_its_block) {
	const auto p = std::filesystem::temp_directory_path() / "zeetures-damaged-test.cob";
	auto open = [&](const Bytes& b) {
		std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char*>(b.d.data()), static_cast<std::streamsize>(b.d.size()));
		c2cobfile cob(p);
		cobFileBlock f(cob.blocks.at(0));
		return f.filesize;
	};
	EXPECT_EQ(open(cob2("a.s16", 20, 20)), 20u);
	EXPECT_ANY_THROW(open(cob2("a.s16", 5000, 20)));
	EXPECT_ANY_THROW(open(cob2("a.s16", 0xffffffff, 20)));
	std::filesystem::remove(p);
}

TEST(damaged, pray_sizes) {
	Bytes b;
	b.text("PRAY").text("FILE").text("x").fill(127).u32(4).u32(0xfffffff0u).u32(1).fill(4);
	SpanReader r(b.d);
	PrayFileReader pray(r);
	EXPECT_ANY_THROW(pray.getBlockRawData(0));
	Bytes t;
	t.text("PRAY").text("AGNT").text("x").fill(127).u32(8).u32(8).u32(0).u32(1).u32(0xfffffff0u);
	SpanReader rt(t.d);
	PrayFileReader tags(rt);
	EXPECT_ANY_THROW(tags.getBlockTags(0));
}

TEST(damaged, text_that_never_ends) {
	for (std::string s : {"TAG \"never", "TAG \"never\\", "\"", "\"\\"}) {
		SpanReader r{StringView(s)};
		EXPECT_ANY_THROW(readCatalogueFile(r)) << s;
		SpanReader c{StringView(s)};
		EXPECT_ANY_THROW(readcfgfile(c)) << s;
	}
}

TEST(damaged, mng_nested) {
	std::string s = "Track(a) { AleotoricLayer(b) { Update { x = ";
	for (int i = 0; i < 200000; i++)
		s += "Add(";
	EXPECT_ANY_THROW(mngparse(s));
}
