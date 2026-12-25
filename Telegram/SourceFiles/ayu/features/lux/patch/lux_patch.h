// This file is part of LuxGram. Licensed under GNU GPL v. 2 or later.
//
// Small updates: a new version is made of the installed one and of a file that only has what is different.
// The phone and the computer use the same code, tools/patch/make_patch.cpp makes the files.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace LuxPatch {

struct Span {
	const uint8_t *data = nullptr;
	uint64_t size = 0;
};

// All of them are "false" when they failed, write and going stop the work with "false".
using Write = std::function<bool(int file, const uint8_t *data, size_t size)>;
using Going = std::function<bool(uint64_t ready, uint64_t whole)>;

// What the files of the new version are to be is checked by the one who calls.
[[nodiscard]] bool Apply(const std::vector<Span> &old, Span patch, const Write &write, const Going &going);

// The sizes of the files, to be known before the work begins.
[[nodiscard]] bool Sizes(Span patch, std::vector<uint64_t> &old, std::vector<uint64_t> &fresh);

} // namespace LuxPatch
