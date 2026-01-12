#include "../include/index.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <span>
#include <string_view>

uint32_t stringHash(std::string_view str) {
  uint32_t hash = 2166136261u;

  for (char c : str) {
    hash ^= (uint8_t)c;
    hash *= 16777619u;
  }

  return hash;
}

void RamIndexProvider::addUrl(std::string_view url) {
  urls.emplace_back(url);
}

void RamIndexProvider::addDocument(const std::string& token, uint32_t docId, uint32_t tf) {
  std::vector<TermInfo>& postings = index.get(token);

  if (postings.empty() || postings.back().docId != docId) {
    postings.push_back({docId, tf});
  }
}

void RamIndexProvider::dump(const std::string& filename) {
  std::ofstream ofs(filename, std::ios::binary);

  if (!ofs) {
    throw std::runtime_error("Cannot open file for writing");
  }

  std::vector<std::string> terms;
  terms.reserve(index.size());

  index.traverse([&](const std::string& term, const std::vector<TermInfo>& docs) {
    if ((docs.size() > 1 || docs[0].tf > 1) && (docs.size() < 0.95 * urls.size())) {
      terms.push_back(term);
    }
  });

  std::sort(terms.begin(), terms.end(), [](const auto& a, const auto& b) { return stringHash(a) < stringHash(b); });

  BinFormat::Header header = {BinFormat::MAGIC, (uint32_t)urls.size(), (uint32_t)terms.size()};
  ofs.write(reinterpret_cast<char*>(&header), sizeof(header));

  for (const auto& url : urls) {
    uint32_t len = (uint32_t)url.size();
    ofs.write(reinterpret_cast<char*>(&len), sizeof(len));
    ofs.write(url.data(), len);
  }

  uint64_t currentTermOffset = (uint64_t)ofs.tellp() + (terms.size() * sizeof(BinFormat::TermEntry));
  uint64_t currentDataOffset = currentTermOffset;

  for (const auto& term : terms) { 
    currentDataOffset += term.size() + 1;
  }

  for (const auto& term : terms) {
    const std::vector<TermInfo>& docs = index.get(term);
    BinFormat::TermEntry entry;
    entry.termHash = stringHash(term);
    entry.termOffset = currentTermOffset;
    entry.dataOffset = currentDataOffset;
    entry.docCount = (uint32_t) docs.size();
    ofs.write(reinterpret_cast<char*>(&entry), sizeof(entry));

    currentTermOffset += term.size() + 1;
    currentDataOffset += docs.size() * sizeof(uint32_t) * 2;
  }

  for (const auto& term : terms) {
    ofs.write(term.c_str(), term.size() + 1);
  }

  for (const auto& term : terms) {
    const std::vector<TermInfo>& docs = index.get(term);
    uint32_t prev_id = 0;
      
    for (const auto& p : docs) {
      ofs.write(reinterpret_cast<const char*>(&p.docId), sizeof(uint32_t));
      ofs.write(reinterpret_cast<const char*>(&p.tf), sizeof(uint32_t));
    }
  }
}

MappedIndexProvider::~MappedIndexProvider() {
  if (mapAddr && mapAddr != MAP_FAILED) {
    munmap((void*)mapAddr, fileSize);
    mapAddr = nullptr;
  }

  if (fd != -1) {
    close(fd);
    fd = -1;
  }

  termDirectory = nullptr;
  numTerms = 0;
}

void MappedIndexProvider::load(const std::string& filename) {
  fd = open(filename.c_str(), O_RDONLY);

  if (fd == -1) { 
    throw std::runtime_error("Cannot open index file");
  }

  struct stat sb;

  if (fstat(fd, &sb) == -1) {
    close(fd);
    fd = -1;

    throw std::runtime_error("Cannot stat file");
  }

  fileSize = sb.st_size;

  mapAddr = (const char*)mmap(nullptr, fileSize, PROT_READ, MAP_PRIVATE, fd, 0);
  if (mapAddr == MAP_FAILED) {
    close(fd);
    fd = -1;
    mapAddr = nullptr;

    throw std::runtime_error("mmap failed");
  }

  auto* header = reinterpret_cast<const BinFormat::Header*>(mapAddr);

  if (header->magic != BinFormat::MAGIC) { 
    throw std::runtime_error("Invalid magic");
  }

  std::cout << "Loading ...\n";

  numTerms = header->numTerms;

  const char* ptr = mapAddr + sizeof(BinFormat::Header);

  urls.reserve(header->numDocs);
  for (uint32_t i = 0; i < header->numDocs; ++i) {
    uint32_t len = *reinterpret_cast<const uint32_t*>(ptr);
    ptr += sizeof(uint32_t);
    urls.emplace_back(ptr, len);
    ptr += len;
  }

  termDirectory = reinterpret_cast<const BinFormat::TermEntry*>(ptr);
}

const BinFormat::TermEntry* MappedIndexProvider::findTermEntry(std::string_view term) const {
  if (!termDirectory || numTerms == 0 || !mapAddr) { 
    return nullptr;
  }

  size_t h = stringHash(term);

  auto it = std::lower_bound(
    termDirectory,
    termDirectory + numTerms,
    h,
    [](const BinFormat::TermEntry& entry, size_t val) { 
      return entry.termHash < val; 
    }
  );

  while (it != termDirectory + numTerms && it->termHash == h) {
    const char* storedTermPtr = mapAddr + it->termOffset;
    std::string_view storedView(storedTermPtr);

    if (storedView == term) {
      return it;
    }

    it++;
  }

  return nullptr;
}

std::vector<TermInfo> MappedIndexProvider::getPostings(const std::string& term) {
  const auto* entry = findTermEntry(std::string_view(term));

  if (!entry) return {};

  const char* dataPtr = mapAddr + entry->dataOffset;

  std::vector<TermInfo> results;
  results.reserve(entry->docCount);

  auto* rawData = reinterpret_cast<const TermInfo*>(dataPtr);

  std::span<const TermInfo> diskSpan(rawData, entry->docCount);

  for (const auto& diskEntry : diskSpan) {
    results.push_back({diskEntry.docId, diskEntry.tf});
  }

  return results;
}

std::string MappedIndexProvider::getUrl(int docId) const {
  if (docId >= 0 && docId < (int)urls.size()) return urls[docId];
  return "";
}