#include "LotusLib/Compression.h"

using namespace LotusLib::Impl;

std::vector<uint8_t>
Compression::decompressWarframePost(CompressionScratch* scratch, const FileNode& entry, std::ifstream& cacheReader)
{
	std::vector<uint8_t> decompressedData(entry.len);
	decompressWarframePost(scratch, entry, cacheReader, decompressedData.data());
	return decompressedData;
}

void
Compression::decompressWarframePost(CompressionScratch* scratch, const FileNode& entry, std::ifstream& cacheReader, uint8_t* outData)
{
	const size_t maxBlockLen = std::min((size_t)getFileLen(cacheReader), (size_t)0x40000);

	int32_t decompPos = 0;
	int32_t compPos = 0;
	cacheReader.seekg(entry.cacheOffset, std::ios_base::beg);

	while (decompPos < entry.len)
	{
		uint8_t* header = scratch->get(8);
		size_t headerRead = readHeader(cacheReader, header, 8, entry.compLen - compPos);
		std::tuple<uint32_t, uint32_t> blockLens = getWarframeBlockLens(header);
		compPos += 8;

		// No block header: the whole entry is one block
		if (std::get<0>(blockLens) == 0 && std::get<1>(blockLens) == 0)
		{
			cacheReader.seekg(-static_cast<std::streamoff>(headerRead), std::ios_base::cur);
			compPos -= 8;
			blockLens = { entry.compLen, entry.len };
		}

		if (decompPos + (int32_t)std::get<1>(blockLens) > entry.len)
			throw DecompressionException("Decompressed past the file length");

		if (std::get<0>(blockLens) > maxBlockLen)
			throw DecompressionException("Tried to read beyond limits, probably not a compressed file");

		uint8_t* block = scratch->get(std::get<0>(blockLens));
		cacheReader.read((char*)block, std::get<0>(blockLens));

		if (block[0] == 0x8C)
			Compression::decompressOodle(block, std::get<0>(blockLens), &outData[decompPos], std::get<1>(blockLens));
		else
			Compression::decompressLz(block, std::get<0>(blockLens), &outData[decompPos], std::get<1>(blockLens));

		compPos += std::get<0>(blockLens);
		decompPos += std::get<1>(blockLens);
	}
}

std::vector<std::pair<uint32_t, uint32_t>>
Compression::getWarframePostBlockLengths(CompressionScratch* scratch, const FileNode& entry, std::ifstream& cacheReader)
{
	cacheReader.seekg(entry.cacheOffset, std::ios_base::beg);

	uint8_t* header = scratch->get(8);
	std::vector<std::pair<uint32_t, uint32_t>> blocks{};
	while (cacheReader.tellg() < (entry.cacheOffset + entry.compLen))
	{
		cacheReader.read((char*)header, 8);
		std::tuple<uint32_t, uint32_t> blockLens = getWarframeBlockLens(header);

		if (std::get<0>(blockLens) == 0 && std::get<1>(blockLens) == 0)
		{
			cacheReader.seekg(-8, std::ios::cur);
			blockLens = { entry.compLen, entry.len };
		}

		blocks.push_back({std::get<0>(blockLens) + 8, std::get<1>(blockLens)});
		cacheReader.seekg(std::get<0>(blockLens), std::ios::cur);
	}

	return blocks;
}

std::vector<uint8_t>
Compression::decompressWarframePre(CompressionScratch* scratch, const FileNode& entry, std::ifstream& cacheReader)
{
	std::vector<uint8_t> data(entry.len);
	decompressWarframePre(scratch, entry, cacheReader, data.data());
	return data;
}

void
Compression::decompressWarframePre(CompressionScratch* scratch, const FileNode& entry, std::ifstream& cacheReader, uint8_t* outData)
{
	int32_t decompPos = 0;
	int32_t compPos = 0;
	cacheReader.seekg(entry.cacheOffset, std::ios_base::beg);

	while (decompPos < entry.len)
	{
		uint8_t* header = scratch->get(8);
		readHeader(cacheReader, header, 4, entry.compLen - compPos);
		std::tuple<uint32_t, uint32_t> blockLens = getEEBlockLensLz(header);
		compPos += 4;

		// LZ block lengths are 16-bit, so a block never exceeds 64KB
		uint8_t* block = scratch->get(std::get<0>(blockLens));
		cacheReader.read((char*)block, std::get<0>(blockLens));

		Compression::decompressLz(block, std::get<0>(blockLens), &outData[decompPos], std::get<1>(blockLens));

		compPos += std::get<0>(blockLens);
		decompPos += std::get<1>(blockLens);
	}
}

std::vector<std::pair<uint32_t, uint32_t>>
Compression::getWarframePreBlockLengths(CompressionScratch* scratch, const FileNode& entry, std::ifstream& cacheReader)
{
	cacheReader.seekg(entry.cacheOffset, std::ios_base::beg);

	uint8_t* header = scratch->get(8);
	std::vector<std::pair<uint32_t, uint32_t>> blocks{};
	while (cacheReader.tellg() < (entry.cacheOffset + entry.compLen))
	{
		cacheReader.read((char*)header, 4);
		std::tuple<uint32_t, uint32_t> blockLens = getEEBlockLensLz(header);

		blocks.push_back({std::get<0>(blockLens) + 4, std::get<1>(blockLens)});
		cacheReader.seekg(std::get<0>(blockLens), std::ios::cur);
	}

	return blocks;
}

std::vector<uint8_t>
Compression::decompressEE(CompressionScratch* scratch, const FileNode& entry, std::ifstream& cacheReader)
{
	std::vector<uint8_t> decompressedData(entry.len);
	decompressEE(scratch, entry, cacheReader, decompressedData.data());
	return decompressedData;
}

void
Compression::decompressEE(CompressionScratch* scratch, const FileNode& entry, std::ifstream& cacheReader, uint8_t* outData)
{
	const size_t maxBlockLen = std::min((size_t)getFileLen(cacheReader), (size_t)0x40000);

	int32_t decompPos = 0;
	int32_t compPos = 0;
	cacheReader.seekg(entry.cacheOffset, std::ios_base::beg);

	while (decompPos < entry.len)
	{
		uint8_t* header = scratch->get(8);
		// LZ blocks have a 4-byte header, Oodle blocks have an 8-byte header.
		// Read 4 bytes first, so the stream never needs to seek backwards.
		readHeader(cacheReader, header, 4, entry.compLen - compPos);
		bool isOodleBlock = header[0] > 0x7F;

		// Get block lengths
		std::tuple<uint32_t, uint32_t> blockLens;
		if (isOodleBlock)
		{
			readHeader(cacheReader, header + 4, 4, entry.compLen - compPos - 4);
			blockLens = getEEBlockLensOodle(header);
			compPos += 8;
		}
		else
		{
			blockLens = getEEBlockLensLz(header);
			compPos += 4;
		}
		
		// Sanity checks
		if (std::get<0>(blockLens) == 0 && std::get<1>(blockLens) == 0)
			blockLens = { entry.compLen, entry.len };

		if (decompPos + (int32_t)std::get<1>(blockLens) > entry.len)
			throw DecompressionException("Decompressed past the file length");

		if (std::get<0>(blockLens) > maxBlockLen)
			throw DecompressionException("Tried to read beyond limits, probably not a compressed file");

		uint8_t* block = scratch->get(std::get<0>(blockLens));
		cacheReader.read((char*)block, std::get<0>(blockLens));

		// Decompress
		if (isOodleBlock)
			Compression::decompressOodle(block, std::get<0>(blockLens), &outData[decompPos], std::get<1>(blockLens));
		else
			Compression::decompressLz(block, std::get<0>(blockLens), &outData[decompPos], std::get<1>(blockLens));

		compPos += std::get<0>(blockLens);
		decompPos += std::get<1>(blockLens);
	}
}

std::vector<std::pair<uint32_t, uint32_t>>
Compression::getEEBlockLengths(CompressionScratch* scratch, const FileNode& entry, std::ifstream& cacheReader)
{
	cacheReader.seekg(entry.cacheOffset, std::ios_base::beg);

	uint8_t* header = scratch->get(8);
	std::tuple<uint32_t, uint32_t> blockLens;
	std::vector<std::pair<uint32_t, uint32_t>> blocks{};
	while (cacheReader.tellg() < (entry.cacheOffset + entry.compLen))
	{
		cacheReader.read((char*)header, 8);

		int forwardSeek = 0;
		if (header[0] > 0x7F)
		{
			forwardSeek = 0;
			blockLens = getEEBlockLensOodle(header);
		}
		else
		{
			blockLens = getEEBlockLensLz(header);
			forwardSeek = -4;
		}

		if (std::get<0>(blockLens) == 0 && std::get<1>(blockLens) == 0)
		{
			forwardSeek = -8;
			blockLens = { entry.compLen, entry.len };
		}
	
		blocks.push_back({std::get<0>(blockLens) + (8 + forwardSeek), std::get<1>(blockLens)});
		cacheReader.seekg(std::get<0>(blockLens) + forwardSeek, std::ios::cur);
	}

	return blocks;
}

std::vector<uint8_t>
Compression::decompressKeystone(CompressionScratch* scratch, const FileNode& entry, std::ifstream& cacheReader)
{
	std::vector<uint8_t> decompressedData(entry.len);
	decompressKeystone(scratch, entry, cacheReader, decompressedData.data());
	return decompressedData;
}

void
Compression::decompressKeystone(CompressionScratch* scratch, const FileNode& entry, std::ifstream& cacheReader, uint8_t* outData)
{
	int32_t decompPos = 0;
	int32_t compPos = 0;
	cacheReader.seekg(entry.cacheOffset, std::ios_base::beg);

	while (decompPos < entry.len)
	{
		uint8_t* header = scratch->get(8);
		if (compPos + 4 > entry.compLen)
			throw DecompressionException("Tried to read beyond limits");

		// Get block lengths
		cacheReader.read((char*)header, 4);
		std::tuple<uint32_t, uint32_t> blockLens = getKeystoneBlockLens(header);
		compPos += 4;

		if (decompPos + (int32_t)std::get<1>(blockLens) > entry.len)
			throw DecompressionException("Decompressed past the file length");

		if (compPos + (int32_t)std::get<0>(blockLens) > entry.compLen)
			throw DecompressionException("Tried to read beyond limits");

		// Block lengths are 15-bit, so a block never exceeds 32KB
		uint8_t* block = scratch->get(std::get<0>(blockLens));
		cacheReader.read((char*)block, std::get<0>(blockLens));

		// Decompress
		if (std::get<0>(blockLens) < std::get<1>(blockLens))
			Compression::decompressOodle(block, std::get<0>(blockLens), &outData[decompPos], std::get<1>(blockLens));
		else
		 	std::memcpy(&outData[decompPos], block, std::get<0>(blockLens));

		compPos += std::get<0>(blockLens);
		decompPos += std::get<1>(blockLens);
	}
}

std::vector<std::pair<uint32_t, uint32_t>>
Compression::getKeystoneBlockLengths(CompressionScratch* scratch, const FileNode& entry, std::ifstream& cacheReader)
{
	cacheReader.seekg(entry.cacheOffset, std::ios_base::beg);

	int32_t decompPos = 0;
	int32_t compPos = 0;
	uint8_t* header = scratch->get(8);

	std::vector<std::pair<uint32_t, uint32_t>> blocks{};
	while (decompPos < entry.len)
	{
		if (compPos + 4 > entry.compLen)
			throw DecompressionException("Tried to read beyond limits");

		cacheReader.read((char*)header, 4);
		std::tuple<uint32_t, uint32_t> blockLens = getKeystoneBlockLens(header);
		compPos += 4;

		if (decompPos + (int32_t)std::get<1>(blockLens) > entry.len)
			throw DecompressionException("Decompressed past the file length");

		if (compPos + (int32_t)std::get<0>(blockLens) > entry.compLen)
			throw DecompressionException("Tried to read beyond limits");

		blocks.push_back({std::get<0>(blockLens) + 4, std::get<1>(blockLens)});
		cacheReader.seekg(std::get<0>(blockLens), std::ios::cur);

		compPos += std::get<0>(blockLens);
		decompPos += std::get<1>(blockLens);
	}

	return blocks;
}

void
Compression::decompressDarkSector(CompressionScratch* scratch, const FileNode& entry, std::ifstream& cacheReader, uint8_t* outData)
{
	const size_t maxBlockLen = std::min((size_t)getFileLen(cacheReader), (size_t)0x40000);

	cacheReader.seekg(entry.cacheOffset + 26, std::ios::beg);
	uint16_t nameLen;
	cacheReader.read((char*)&nameLen, 2);
	uint16_t extraLen;
	cacheReader.read((char*)&extraLen, 2);
	cacheReader.seekg(nameLen + extraLen, std::ios::cur);

	int32_t decompPos = 0;
	int32_t compPos = 0;

	while (decompPos < entry.len)
	{
		uint8_t* header = scratch->get(8);
		// Get block lengths
		readHeader(cacheReader, header, 8, entry.compLen - compPos);
		std::tuple<uint32_t, uint32_t> blockLens = getDarkSectorBlockLens(header);
		compPos += 8;
		
		// Sanity checks
		if (std::get<0>(blockLens) == 0 && std::get<1>(blockLens) == 0)
			blockLens = { entry.compLen, entry.len };

		if (decompPos + (int32_t)std::get<1>(blockLens) > entry.len)
			throw DecompressionException("Decompressed past the file length");

		if (std::get<0>(blockLens) > maxBlockLen)
			throw DecompressionException("Tried to read beyond limits, probably not a compressed file");

		uint8_t* block = scratch->get(std::get<0>(blockLens));
		cacheReader.read((char*)block, std::get<0>(blockLens));

		unsigned int decompressedLen = Compression::decompressLz(block, std::get<0>(blockLens), &outData[decompPos], std::get<1>(blockLens));
		if (decompressedLen != std::get<1>(blockLens))
			throw DecompressionException("Did not decompress expected data length: " + std::to_string(decompressedLen) + ", expected " + std::to_string(std::get<1>(blockLens)));

		compPos += std::get<0>(blockLens);
		decompPos += std::get<1>(blockLens);
	}
}

std::tuple<uint32_t, uint32_t>
Compression::getWarframeBlockLens(uint8_t* data)
{
	if (data[0] != 0x80 || (data[7] & 0x0F) != 0x1)
		return { 0, 0 };

	// Read 2 `uint32_t`s as big endian
	uint32_t num1 = (data[0] << 24) | (data[1] << 16) | (data[2] << 8) | data[3];
	uint32_t num2 = (data[4] << 24) | (data[5] << 16) | (data[6] << 8) | data[7];
	uint32_t blockComLen = (num1 >> 2) & 0xFFFFFF;
	uint32_t blockDecomLen = (num2 >> 5) & 0xFFFFFF;

	return { blockComLen, blockDecomLen };
}

std::tuple<uint32_t, uint32_t>
Compression::getEEBlockLensOodle(uint8_t* data)
{
	// Read 2 `uint32_t`s as big endian
	uint32_t num1 = (data[0] << 24) | (data[1] << 16) | (data[2] << 8) | data[3];
	uint32_t num2 = (data[4] << 24) | (data[5] << 16) | (data[6] << 8) | data[7];
	uint32_t blockComLen = (num1 >> 2) & 0xFFFFFF;
	uint32_t blockDecomLen = (num2 >> 5) & 0xFFFFFF;

	return { blockComLen, blockDecomLen };
}

std::tuple<uint16_t, uint16_t>
Compression::getEEBlockLensLz(uint8_t* data)
{
	// Read 2 `uint16_t`s as big endian
	uint16_t num1 = (data[0] << 8) | data[1];
	uint16_t num2 = (data[2] << 8) | data[3];

	return { num1, num2 };
}

// Keystone block header, 4 bytes:
//   uint16_t compressedLen;   // Big endian. Bit 15 set = Oodle compressed, clear = stored
//   uint16_t decompressedLen; // Big endian
// The Oodle stream (starting with 0x8C) begins right after the header.
// Stored blocks have compressedLen == decompressedLen.
std::tuple<uint32_t, uint32_t>
Compression::getKeystoneBlockLens(uint8_t* data)
{
	uint32_t blockCompLen = ((data[0] << 8) | data[1]) & 0x7FFF;
	uint32_t blockLen = (data[2] << 8) | data[3];

	return { blockCompLen, blockLen };
}

std::tuple<uint32_t, uint32_t>
Compression::getDarkSectorBlockLens(uint8_t* data)
{
	uint32_t blockComLen = (data[0] << 24) | (data[1] << 16) | (data[2] << 8) | data[3];
	uint32_t blockDecomLen = (data[4] << 24) | (data[5] << 16) | (data[6] << 8) | data[7];

	return { blockComLen, blockDecomLen };
}

size_t
Compression::readHeader(std::ifstream& cacheReader, uint8_t* outData, size_t len, int64_t bytesLeft)
{
	size_t readLen = static_cast<size_t>(std::clamp<int64_t>(bytesLeft, 0, static_cast<int64_t>(len)));
	if (readLen < len)
		std::memset(outData + readLen, 0, len - readLen);
	if (readLen > 0)
		cacheReader.read((char*)outData, readLen);
	return readLen;
}

std::streampos
Compression::getFileLen(std::ifstream& file)
{
	std::streampos offset = file.tellg();
	file.seekg(0, std::ios::end);
	std::streampos size = file.tellg();
	file.seekg(offset, std::ios::beg);
	return size;
}

void
Compression::decompressOodle(uint8_t* inputData, size_t inputLen, uint8_t* outputData, size_t outputLen)
{
	OodleLZ_Decompress(inputData, inputLen, outputData, outputLen, OodleLZ_FuzzSafe_No, OodleLZ_CheckCRC_No, OodleLZ_Verbosity_None, 0, 0, 0, 0, 0, 0, OodleLZ_Decode_ThreadPhaseAll);
}

unsigned int
Compression::decompressLz(uint8_t* inputData, uint32_t inputLen, uint8_t* outputData, uint32_t outputLen)
{
	if (inputLen == outputLen)
	{
		memcpy(outputData, inputData, inputLen);
		return inputLen;
	}
	else
	{
		return lzf_decompress((char*)inputData, inputLen, (char*)outputData, outputLen);
	}
}
