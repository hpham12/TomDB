//
// Created by Hieu Pham on 12/18/26.
//

#include "index/index_header.h"

IndexHeaderBytes IndexHeader::serialize() {
    IndexHeaderBytes bytes;
    // little endian

    for (int i = 0; i < 8; i++) {
        bytes[i] = static_cast<char>(rootOffset << (8 * i));
    }

    return bytes;
}

IndexHeader IndexHeader::deserialize(span<const char> bytes) {
    uint64_t rootOffset = 0;
    char *ptr = reinterpret_cast<char*>(&rootOffset);

    for (int i = 0; i < 8; i++) {
        ptr[i] = bytes[i];
    }

    IndexHeader indexHeader;
    indexHeader.setRootOffset(rootOffset);
    return indexHeader;
}
