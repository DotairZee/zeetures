#pragma once

class genomeFile;

// Whether a genome breaks a chemical down: one of its reaction genes, expressed
// and for this sex, takes it in, and its half-lives do not clear the chemical
// at once (half-life 0). A Kai norn's Tummy digests Milk (194) that
// way; other creatures have no such reaction, and the chemical, which has no
// half-life, would stay in them for good (the Baby's Milk vendor asks
// through the C2 command DIGE, additions/milk-vendor.cos). In AgentHelpers.cpp.
bool genomeDigests(const genomeFile& g, int chemical, bool female);
