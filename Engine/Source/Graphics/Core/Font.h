#pragma once

#include <cstdint>
#include <memory>

#include "Graphics/Util/stb_truetype.h"

struct FontData
{
	const uint32_t mSize = 40;
	const uint32_t mAtlasWidth = 1024;
	const uint32_t mAtlasHeight = 1024;
	const uint32_t mFontOverSampleX = 1;
	const uint32_t mFontOverSampleY = 1;
	const uint32_t mFirstChar = ' ';
	const uint32_t mCharCount = '~' - ' ' + 1;
	std::unique_ptr<stbtt_packedchar[]> mCharInfo;
};
