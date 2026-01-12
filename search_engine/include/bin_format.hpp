#pragma once

#include <cstddef>
#include <cstdint>

namespace BinFormat {
  struct Header {
    uint32_t magic;
    uint32_t numDocs;
    uint32_t numTerms;
  };

  struct TermEntry {
    size_t termHash;
    uint64_t termOffset;
    uint64_t dataOffset;
    uint32_t docCount;
  };

  const uint32_t MAGIC = 0xABC1234;
}