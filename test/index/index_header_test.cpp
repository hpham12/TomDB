//
// Created by Hieu Pham on 12/19/26.
//

#include "index/index_header.h"

#include <gtest/gtest.h>

TEST(IndexHeader, E2E) {
    IndexHeader header;
    uint64_t rootOffset = 123123123123;
    header.setRootOffset(rootOffset);

    IndexHeaderBytes serialized = header.serialize();

    IndexHeader deserialized = IndexHeader::deserialize(serialized);

    ASSERT_EQ(deserialized.getRootOffset(), rootOffset);
}
