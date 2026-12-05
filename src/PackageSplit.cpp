#include "LotusLib/PackageSplit.h"

using namespace LotusLib;

Impl::PackageSplitState::PackageSplitState(std::filesystem::path tocPath, std::filesystem::path cachePath)
	: tocTree(tocPath)
{
	if (!std::filesystem::exists(cachePath))
	{
		cacheExists = false;		
	}
	else
	{
		cacheExists = true;
		cacheReader = std::ifstream(cachePath, std::ios::in | std::ios::binary);
	}
}

PackageSplit::PackageSplit(std::filesystem::path tocPath, std::filesystem::path cachePath, Game game, PkgSplitType pkgSplit)
	: m_game(game),
	m_pkgSplit(pkgSplit),
	m_tocPath(tocPath),
	m_cachePath(cachePath),
	m_state(std::make_shared<Impl::PackageSplitState>(tocPath, cachePath)),
	m_compressScratch(std::make_shared<Impl::CompressionScratch>()),
	m_commonheaderScratch(std::make_shared<Impl::CompressionScratch>())
{
	if (!_isTOCValid())
		throw LotusException("PackageSplit is not valid: " + m_tocPath.string());
}

Game
PackageSplit::getGame() const
{
	return m_game;
}

const std::filesystem::path&
PackageSplit::getTocPath() const
{
	return m_tocPath;
}

const std::filesystem::path&
PackageSplit::getCachePath() const
{
	return m_cachePath;
}

std::vector<FileNode>::const_iterator
PackageSplit::begin() const
{
	m_state->tocTree.initialize();
	return m_state->tocTree.begin();
}

std::vector<FileNode>::const_iterator
PackageSplit::end() const
{
	m_state->tocTree.initialize();
	return m_state->tocTree.end();
}

TOCTreeIterator
PackageSplit::getIter(const std::string& path) const
{
	m_state->tocTree.initialize();
	return m_state->tocTree.getIter(path);
}

TOCTreeIterator
PackageSplit::getIter() const
{
	m_state->tocTree.initialize();
	return m_state->tocTree.getIter();
}

bool
PackageSplit::fileExists(const std::string& internalPath) const
{
	m_state->tocTree.initialize();
	return m_state->tocTree.fileExists(internalPath);
}

bool
PackageSplit::dirExists(const std::string& internalPath) const
{
	m_state->tocTree.initialize();
	return m_state->tocTree.dirExists(internalPath);
}

bool
PackageSplit::fileExists(const FileNode& fileNode) const
{
	m_state->tocTree.initialize();
	return m_state->tocTree.fileExists(fileNode);
}

bool
PackageSplit::dirExists(const DirNode& dirNode) const
{
	m_state->tocTree.initialize();
	return m_state->tocTree.dirExists(dirNode);
}

const FileNode&
PackageSplit::getFileNode(const FileNode& fileNode) const
{
	m_state->tocTree.initialize();
	return m_state->tocTree.getFileNode(fileNode);
}

const DirNode&
PackageSplit::getDirNode(const DirNode& dirNode) const
{
	m_state->tocTree.initialize();
	return m_state->tocTree.getDirNode(dirNode);
}

const FileNode&
PackageSplit::getFileNode(const std::string& internalPath) const
{
	m_state->tocTree.initialize();
	return m_state->tocTree.getFileNode(internalPath);
}

const DirNode&
PackageSplit::getDirNode(const std::string& internalPath) const
{
	m_state->tocTree.initialize();
	return m_state->tocTree.getDirNode(internalPath);
}

size_t
PackageSplit::dirCount() const
{
	m_state->tocTree.initialize();
	return m_state->tocTree.dirCount();
}

size_t
PackageSplit::fileCount() const
{
	m_state->tocTree.initialize();
	return m_state->tocTree.fileCount();
}

size_t
PackageSplit::fileDupeCount() const
{
	m_state->tocTree.initialize();
	return m_state->tocTree.fileDupeCount();
}

std::vector<uint8_t>
PackageSplit::getFileCompressed(const std::string& internalPath) const
{
	m_state->tocTree.initialize();
	const FileNode& entry = getFileNode(internalPath);
	return getFileCompressed(entry);
}

std::vector<uint8_t>
PackageSplit::getFileCompressed(const FileNode& entry) const
{
	if (!m_state->cacheExists)
		throw LotusException("Cannot get data, cache file missing: " + m_cachePath.string());

	m_state->tocTree.initialize();

	std::vector<uint8_t> data(entry.compLen);
	readRaw(entry, data.data());
	return data;
}

std::vector<uint8_t>
PackageSplit::getFile(const std::string& internalPath) const
{
	m_state->tocTree.initialize();
	const FileNode& entry = getFileNode(internalPath);
	return getFile(entry);
}

std::vector<uint8_t>
PackageSplit::getFile(const FileNode& entry) const
{
	if (!m_state->cacheExists)
		throw LotusException("Cannot get data, cache file missing: " + m_cachePath.string());

	m_state->tocTree.initialize();
	
	if (entry.compLen == entry.len)
		return getFileCompressed(entry);

	std::vector<uint8_t> decompressedData(entry.len);
	decompress(entry, decompressedData.data());
	return decompressedData;
}

std::vector<std::pair<uint32_t, uint32_t>>
PackageSplit::getBlockLengths(const std::string& internalPath) const
{
	m_state->tocTree.initialize();
	const FileNode& entry = getFileNode(internalPath);
	return getBlockLengths(entry);
}

std::vector<std::pair<uint32_t, uint32_t>>
PackageSplit::getBlockLengths(const FileNode& entry) const
{
	if (!m_state->cacheExists)
		throw LotusException("Cannot get block lengths, cache file missing: " + m_cachePath.string());

	if (entry.compLen == entry.len)
		return { {entry.compLen, entry.len} };

	std::lock_guard<std::mutex> guard(m_state->decompressMutex);

	switch(m_game)
	{
		case Game::KEYSTONE:
			return Impl::Compression::getKeystoneBlockLengths(m_compressScratch.get(), entry, m_state->cacheReader);
			break;
		case Game::DARKNESSII:
		case Game::STARTREK:
			return Impl::Compression::getEEBlockLengths(m_compressScratch.get(), entry, m_state->cacheReader);
			break;
		case Game::WARFRAME_PE:
			return Impl::Compression::getWarframePreBlockLengths(m_compressScratch.get(), entry, m_state->cacheReader);
			break;
		case Game::WARFRAME:
		case Game::SOULFRAME:
			return Impl::Compression::getWarframePostBlockLengths(m_compressScratch.get(), entry, m_state->cacheReader);
			break;
		default:
			throw LotusException("Cannot get block lengths " + gameToString(m_game));
	}
}

CommonHeader
PackageSplit::readCommonHeader(const FileNode& entry) const
{
	if (m_pkgSplit != PkgSplitType::HEADER)
		throw LotusException("Can only read CommonHeader inside H");
	if (!m_state->cacheExists)
		throw LotusException("Cannot get data, cache file missing: " + m_cachePath.string());

	m_state->tocTree.initialize();

	std::vector<uint8_t> largeBuffer;
	uint8_t* data = getCommonHeaderBuffer(entry, largeBuffer);
	decompress(entry, data);

	auto reader = BinaryReader::BufferedSlice(data, entry.len);
	return commonHeaderRead(reader, m_game);
}

uint32_t
PackageSplit::readCommonHeaderFormat(const FileNode& entry) const
{
	if (m_pkgSplit != PkgSplitType::HEADER)
		throw LotusException("Can only read CommonHeader inside H");
	if (!m_state->cacheExists)
		throw LotusException("Cannot get data, cache file missing: " + m_cachePath.string());

	m_state->tocTree.initialize();

	std::vector<uint8_t> largeBuffer;
	uint8_t* data = getCommonHeaderBuffer(entry, largeBuffer);
	decompress(entry, data);

	auto reader = BinaryReader::BufferedSlice(data, entry.len);
	return commonHeaderReadFormat(reader, m_game);
}

uint8_t*
PackageSplit::getCommonHeaderBuffer(const FileNode& entry, std::vector<uint8_t>& largeBuffer) const
{
	// Nearly all H files are tiny (99.9% < 256KB), but a few are tens of MB.
	// Decompress those into a temporary buffer so the reusable scratch doesn't stay that large.
	constexpr int32_t maxRetainedLen = 0x40000;
	if (entry.len > maxRetainedLen)
	{
		largeBuffer.resize(entry.len);
		return largeBuffer.data();
	}
	return m_commonheaderScratch->get(entry.len);
}

void
PackageSplit::decompress(const FileNode& entry, uint8_t* outData) const
{
	if (entry.compLen == entry.len)
	{
		readRaw(entry, outData);
		return;
	}

	std::lock_guard<std::mutex> guard(m_state->decompressMutex);

	switch(m_game)
	{
		case Game::DARKSECTOR:
			Impl::Compression::decompressDarkSector(m_compressScratch.get(), entry, m_state->cacheReader, outData);
			break;
		case Game::KEYSTONE:
			Impl::Compression::decompressKeystone(m_compressScratch.get(), entry, m_state->cacheReader, outData);
			break;
		case Game::DARKNESSII:
		case Game::STARTREK:
			Impl::Compression::decompressEE(m_compressScratch.get(), entry, m_state->cacheReader, outData);
			break;
		case Game::WARFRAME_PE:
			Impl::Compression::decompressWarframePre(m_compressScratch.get(), entry, m_state->cacheReader, outData);
			break;
		case Game::WARFRAME:
		case Game::SOULFRAME:
			Impl::Compression::decompressWarframePost(m_compressScratch.get(), entry, m_state->cacheReader, outData);
			break;
		default:
			throw LotusException("Cannot decompress " + gameToString(m_game));
	}
}

void
PackageSplit::readRaw(const FileNode& entry, uint8_t* outData) const
{
	m_state->cacheReader.seekg(entry.cacheOffset, std::ios_base::beg);
	if (m_game == Game::DARKSECTOR)
	{
		m_state->cacheReader.seekg(26, std::ios::cur);
		uint16_t nameLen;
		m_state->cacheReader.read((char*)&nameLen, 2);
		uint16_t extraLen;
		m_state->cacheReader.read((char*)&extraLen, 2);
		m_state->cacheReader.seekg(nameLen + extraLen, std::ios::cur);
	}
	m_state->cacheReader.read((char*)outData, entry.compLen);
}

bool
PackageSplit::_isTOCValid() const
{
	std::ifstream tocReader(m_tocPath, std::ios_base::in | std::ios_base::binary);

	if (m_game == Game::DARKSECTOR)
	{
		uint16_t magicNumber;
		tocReader.read(reinterpret_cast<char*>(&magicNumber), 2);

		if (magicNumber == 19280)
			return true;

		return false;
	}
	else if (m_game != Game::UNKNOWN)
	{
		uint32_t magicNumber;
		uint32_t archiveVersion;
		
		tocReader.read(reinterpret_cast<char*>(&magicNumber), 4);
		tocReader.read(reinterpret_cast<char*>(&archiveVersion), 4);
		
		if (magicNumber != m_magicNumber)
			return false;
	
		if (archiveVersion != m_archiveVersion1 && archiveVersion != m_archiveVersion2)
			return false;

		return true;
	}
}
