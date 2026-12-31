/* Copyright (c) 2026 Patchtool contributors
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#ifndef PATCH_CHAIN_H
#define PATCH_CHAIN_H

#include <mgba-util/common.h>

CXX_GUARD_START

enum mPatchChainFormat {
	mPATCH_CHAIN_NONE = 0,
	mPATCH_CHAIN_IPS,
	mPATCH_CHAIN_UPS,
	mPATCH_CHAIN_BPS,
	mPATCH_CHAIN_UNKNOWN
};

enum mPatchChainError {
	mPATCH_CHAIN_OK = 0,
	mPATCH_CHAIN_INVALID_ARGUMENT,
	mPATCH_CHAIN_UNSUPPORTED_FORMAT,
	mPATCH_CHAIN_FORMAT_MISMATCH,
	mPATCH_CHAIN_INVALID_PATCH,
	mPATCH_CHAIN_INPUT_MISMATCH,
	mPATCH_CHAIN_OUTPUT_MISMATCH,
	mPATCH_CHAIN_SHRINK_UNSUPPORTED,
	mPATCH_CHAIN_TOO_LARGE,
	mPATCH_CHAIN_OUT_OF_MEMORY
};

struct mPatchChainInput {
	const void* data;
	size_t size;
};

struct mPatchChainResult {
	enum mPatchChainError error;
	size_t failedIndex;
	uint8_t* image;
	size_t size;
};

enum {
	mPATCH_CHAIN_SHA1_SIZE = 20
};

enum mPatchChainFormat mPatchChainIdentify(const void* data, size_t size);
const char* mPatchChainFormatName(enum mPatchChainFormat format);
enum mPatchChainFormat mPatchChainFormatFromName(const char* name);
void mPatchChainDigest(enum mPatchChainFormat format, const struct mPatchChainInput* patches,
	size_t patchCount, uint8_t digest[mPATCH_CHAIN_SHA1_SIZE]);

/*
 * Build a complete ROM image without touching emulator state.
 *
 * Every patch is validated and evaluated against base independently. Only the
 * changes relative to base are then overlaid in list order. Later patches win
 * on overlapping bytes. The returned image is owned by the caller and must be
 * released with mPatchChainResultDeinit().
 */
bool mPatchChainBuild(const void* base, size_t baseSize, enum mPatchChainFormat format,
	const struct mPatchChainInput* patches, size_t patchCount, size_t maxSize,
	struct mPatchChainResult* result);
void mPatchChainResultDeinit(struct mPatchChainResult* result);
const char* mPatchChainErrorName(enum mPatchChainError error);

CXX_GUARD_END

#endif
