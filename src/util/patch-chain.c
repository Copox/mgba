/* Copyright (c) 2026 Patchtool contributors
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include <mgba-util/patch/chain.h>

#include <mgba-util/crc32.h>
#include <mgba-util/patch.h>
#include <mgba-util/sha1.h>
#include <mgba-util/vfs.h>

#include <stdlib.h>
#include <string.h>

enum {
	IPS_HEADER_SIZE = 5,
	IPS_EOF_SIZE = 3
};

static void _resultClear(struct mPatchChainResult* result) {
	result->error = mPATCH_CHAIN_OK;
	result->failedIndex = (size_t) -1;
	result->image = NULL;
	result->size = 0;
}

void mPatchChainResultDeinit(struct mPatchChainResult* result) {
	if (!result) {
		return;
	}
	free(result->image);
	_resultClear(result);
}

enum mPatchChainFormat mPatchChainIdentify(const void* data, size_t size) {
	if (!data || size < 8) {
		return mPATCH_CHAIN_UNKNOWN;
	}
	const uint8_t* bytes = data;
	if (memcmp(bytes, "BPS1", 4) == 0) {
		return mPATCH_CHAIN_BPS;
	}
	if (memcmp(bytes, "UPS1", 4) == 0) {
		return mPATCH_CHAIN_UPS;
	}
	if (memcmp(bytes, "PATCH", IPS_HEADER_SIZE) == 0 &&
	    memcmp(&bytes[size - IPS_EOF_SIZE], "EOF", IPS_EOF_SIZE) == 0) {
		return mPATCH_CHAIN_IPS;
	}
	return mPATCH_CHAIN_UNKNOWN;
}

const char* mPatchChainFormatName(enum mPatchChainFormat format) {
	switch (format) {
	case mPATCH_CHAIN_IPS:
		return "IPS";
	case mPATCH_CHAIN_UPS:
		return "UPS";
	case mPATCH_CHAIN_BPS:
		return "BPS";
	case mPATCH_CHAIN_NONE:
		return "NONE";
	default:
		return "UNKNOWN";
	}
}

enum mPatchChainFormat mPatchChainFormatFromName(const char* name) {
	if (!name) {
		return mPATCH_CHAIN_UNKNOWN;
	}
	if (strcmp(name, "IPS") == 0) {
		return mPATCH_CHAIN_IPS;
	}
	if (strcmp(name, "UPS") == 0) {
		return mPATCH_CHAIN_UPS;
	}
	if (strcmp(name, "BPS") == 0) {
		return mPATCH_CHAIN_BPS;
	}
	if (strcmp(name, "NONE") == 0) {
		return mPATCH_CHAIN_NONE;
	}
	return mPATCH_CHAIN_UNKNOWN;
}

const char* mPatchChainErrorName(enum mPatchChainError error) {
	switch (error) {
	case mPATCH_CHAIN_OK:
		return "OK";
	case mPATCH_CHAIN_INVALID_ARGUMENT:
		return "invalid arguments";
	case mPATCH_CHAIN_UNSUPPORTED_FORMAT:
		return "unsupported patch format";
	case mPATCH_CHAIN_FORMAT_MISMATCH:
		return "patch format does not match the list";
	case mPATCH_CHAIN_INVALID_PATCH:
		return "invalid patch file";
	case mPATCH_CHAIN_INPUT_MISMATCH:
		return "patch input does not match the original ROM";
	case mPATCH_CHAIN_OUTPUT_MISMATCH:
		return "patch output checksum does not match";
	case mPATCH_CHAIN_SHRINK_UNSUPPORTED:
		return "ROM shrinking patches are not supported";
	case mPATCH_CHAIN_TOO_LARGE:
		return "patched ROM exceeds the platform limit";
	case mPATCH_CHAIN_OUT_OF_MEMORY:
		return "out of memory";
	}
	return "unknown error";
}

void mPatchChainDigest(enum mPatchChainFormat format, const struct mPatchChainInput* patches,
	size_t patchCount, uint8_t digest[mPATCH_CHAIN_SHA1_SIZE]) {
	struct SHA1Context context;
	sha1Init(&context);
	uint8_t prefix[4] = { 'M', 'P', 'C', '1' };
	sha1Update(&context, prefix, sizeof(prefix));
	uint32_t formatValue = (uint32_t) format;
	uint32_t countValue = patchCount;
	uint8_t encoded[8];
	STORE_32LE(formatValue, 0, encoded);
	STORE_32LE(countValue, 4, encoded);
	sha1Update(&context, encoded, sizeof(encoded));
	for (size_t i = 0; i < patchCount; ++i) {
		uint64_t sizeValue = patches[i].size;
		uint8_t sizeBytes[8];
		STORE_64LE(sizeValue, 0, sizeBytes);
		sha1Update(&context, sizeBytes, sizeof(sizeBytes));
		sha1Update(&context, patches[i].data, patches[i].size);
	}
	sha1Finalize(digest, &context);
}

static uint16_t _read16(const uint8_t* data) {
	return (uint16_t) ((data[0] << 8) | data[1]);
}

static uint32_t _read24(const uint8_t* data) {
	return ((uint32_t) data[0] << 16) | ((uint32_t) data[1] << 8) | data[2];
}

static bool _resize(uint8_t** image, size_t* size, size_t newSize) {
	if (newSize == *size) {
		return true;
	}
	uint8_t* grown = realloc(*image, newSize);
	if (!grown) {
		return false;
	}
	if (newSize > *size) {
		memset(grown + *size, 0, newSize - *size);
	}
	*image = grown;
	*size = newSize;
	return true;
}

static enum mPatchChainError _applyIPS(const uint8_t* patch, size_t patchSize, uint8_t** image,
	size_t* imageSize, size_t maxSize) {
	if (patchSize < IPS_HEADER_SIZE + IPS_EOF_SIZE ||
	    memcmp(patch, "PATCH", IPS_HEADER_SIZE) != 0 ||
	    memcmp(patch + patchSize - IPS_EOF_SIZE, "EOF", IPS_EOF_SIZE) != 0) {
		return mPATCH_CHAIN_INVALID_PATCH;
	}
	size_t pos = IPS_HEADER_SIZE;
	size_t limit = patchSize - IPS_EOF_SIZE;
	while (pos < limit) {
		if (pos + 3 > limit) {
			return mPATCH_CHAIN_INVALID_PATCH;
		}
		uint32_t offset = _read24(patch + pos);
		pos += 3;
		if (pos + 2 > limit) {
			return mPATCH_CHAIN_INVALID_PATCH;
		}
		uint16_t length = _read16(patch + pos);
		pos += 2;
		size_t end;
		if (length) {
			if (pos + length > limit) {
				return mPATCH_CHAIN_INVALID_PATCH;
			}
			end = (size_t) offset + length;
			if (end > maxSize) {
				return mPATCH_CHAIN_TOO_LARGE;
			}
			if (end > *imageSize && !_resize(image, imageSize, end)) {
				return mPATCH_CHAIN_OUT_OF_MEMORY;
			}
			memcpy(*image + offset, patch + pos, length);
			pos += length;
		} else {
			if (pos + 3 > limit) {
				return mPATCH_CHAIN_INVALID_PATCH;
			}
			uint16_t rleLength = _read16(patch + pos);
			uint8_t value = patch[pos + 2];
			pos += 3;
			if (!rleLength) {
				return mPATCH_CHAIN_INVALID_PATCH;
			}
			end = (size_t) offset + rleLength;
			if (end > maxSize) {
				return mPATCH_CHAIN_TOO_LARGE;
			}
			if (end > *imageSize && !_resize(image, imageSize, end)) {
				return mPATCH_CHAIN_OUT_OF_MEMORY;
			}
			memset(*image + offset, value, rleLength);
		}
	}
	return pos == limit ? mPATCH_CHAIN_OK : mPATCH_CHAIN_INVALID_PATCH;
}

static bool _readExpectedInputCRC(const uint8_t* patch, size_t size, uint32_t* crc) {
	if (size < 16) {
		return false;
	}
	memcpy(crc, patch + size - 12, sizeof(*crc));
	return true;
}

static enum mPatchChainError _evaluatePatch(const struct mPatchChainInput* input,
	enum mPatchChainFormat format, const uint8_t* base, size_t baseSize, size_t maxSize,
	uint8_t** target, size_t* targetSize) {
	struct VFile* vf = VFileFromConstMemory(input->data, input->size);
	if (!vf) {
		return mPATCH_CHAIN_OUT_OF_MEMORY;
	}
	struct Patch patch;
	if (!loadPatch(vf, &patch)) {
		vf->close(vf);
		return mPATCH_CHAIN_INVALID_PATCH;
	}
	if (format != mPATCH_CHAIN_IPS) {
		uint32_t expectedInput;
		if (!_readExpectedInputCRC(input->data, input->size, &expectedInput)) {
			vf->close(vf);
			return mPATCH_CHAIN_INVALID_PATCH;
		}
		if (doCrc32(base, baseSize) != expectedInput) {
			vf->close(vf);
			return mPATCH_CHAIN_INPUT_MISMATCH;
		}
	}
	size_t outputSize = patch.outputSize(&patch, baseSize);
	if (!outputSize) {
		vf->close(vf);
		return mPATCH_CHAIN_INPUT_MISMATCH;
	}
	if (outputSize < baseSize) {
		vf->close(vf);
		return mPATCH_CHAIN_SHRINK_UNSUPPORTED;
	}
	if (outputSize > maxSize) {
		vf->close(vf);
		return mPATCH_CHAIN_TOO_LARGE;
	}
	uint8_t* out = malloc(outputSize);
	if (!out) {
		vf->close(vf);
		return mPATCH_CHAIN_OUT_OF_MEMORY;
	}
	if (!patch.applyPatch(&patch, base, baseSize, out, outputSize)) {
		free(out);
		vf->close(vf);
		return mPATCH_CHAIN_OUTPUT_MISMATCH;
	}
	vf->close(vf);
	*target = out;
	*targetSize = outputSize;
	return mPATCH_CHAIN_OK;
}

bool mPatchChainBuild(const void* base, size_t baseSize, enum mPatchChainFormat format,
	const struct mPatchChainInput* patches, size_t patchCount, size_t maxSize,
	struct mPatchChainResult* result) {
	if (!result) {
		return false;
	}
	_resultClear(result);
	if (!base || !baseSize || baseSize > maxSize || !maxSize || patchCount > maxSize) {
		result->error = mPATCH_CHAIN_INVALID_ARGUMENT;
		return false;
	}
	if (format != mPATCH_CHAIN_IPS && format != mPATCH_CHAIN_UPS && format != mPATCH_CHAIN_BPS) {
		result->error = mPATCH_CHAIN_UNSUPPORTED_FORMAT;
		return false;
	}
	if (patchCount && !patches) {
		result->error = mPATCH_CHAIN_INVALID_ARGUMENT;
		return false;
	}
	uint8_t* image = malloc(baseSize);
	if (!image) {
		result->error = mPATCH_CHAIN_OUT_OF_MEMORY;
		return false;
	}
	const uint8_t* baseBytes = base;
	memcpy(image, base, baseSize);
	size_t imageSize = baseSize;

	for (size_t i = 0; i < patchCount; ++i) {
		if (!patches[i].data || !patches[i].size) {
			result->error = mPATCH_CHAIN_INVALID_ARGUMENT;
			result->failedIndex = i;
			goto fail;
		}
		enum mPatchChainFormat detected = mPatchChainIdentify(patches[i].data, patches[i].size);
		if (detected != format) {
			result->error = detected == mPATCH_CHAIN_UNKNOWN ? mPATCH_CHAIN_INVALID_PATCH : mPATCH_CHAIN_FORMAT_MISMATCH;
			result->failedIndex = i;
			goto fail;
		}
		if (format == mPATCH_CHAIN_IPS) {
			result->error = _applyIPS(patches[i].data, patches[i].size, &image, &imageSize, maxSize);
			if (result->error != mPATCH_CHAIN_OK) {
				result->failedIndex = i;
				goto fail;
			}
			continue;
		}

		uint8_t* target = NULL;
		size_t targetSize = 0;
		result->error = _evaluatePatch(&patches[i], format, base, baseSize, maxSize, &target, &targetSize);
		if (result->error != mPATCH_CHAIN_OK) {
			result->failedIndex = i;
			goto fail;
		}
		if (targetSize > imageSize) {
			if (!_resize(&image, &imageSize, targetSize)) {
				free(target);
				result->error = mPATCH_CHAIN_OUT_OF_MEMORY;
				result->failedIndex = i;
				goto fail;
			}
		}
		for (size_t j = 0; j < targetSize; ++j) {
			if (j >= baseSize || target[j] != baseBytes[j]) {
				image[j] = target[j];
			}
		}
		free(target);
	}

	result->image = image;
	result->size = imageSize;
	result->failedIndex = (size_t) -1;
	return true;

fail:
	free(image);
	return false;
}
