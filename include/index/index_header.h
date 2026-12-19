//
// Created by Hieu Pham on 12/16/26.
//

#ifndef TOMDB_INDEX_HEADER_H
#define TOMDB_INDEX_HEADER_H
#include <span>

#include "commons.h"

using IndexHeaderBytes = std::array<char, PAGE_SIZE>;

class IndexHeader {
    uint64_t rootOffset;

public:

    IndexHeader() = default;

    IndexHeader(IndexHeader &that) = default;

    void setRootOffset(const uint64_t offset) {
        this->rootOffset = offset;
    }

    [[nodiscard]] uint64_t getRootOffset() const {
        return rootOffset;
    }

    IndexHeaderBytes serialize();

    static IndexHeader deserialize(span<const char> bytes);
};

#endif //TOMDB_INDEX_HEADER_H
