//
// Created by Hieu Pham on 12/19/26.
//

#include "../test_utils.h"
#include "gtest/gtest.h"
#include "storage/file_manager.h"

TEST(FileManagerMetadata, E2E)
{
    auto filePath = generateRandomFilePath();
    auto fileManagerMetadata = FileManagerMetadata(filePath);

    fileManagerMetadata.availablePageIDs.insert(1);
    fileManagerMetadata.availablePageIDs.insert(12345);
    fileManagerMetadata.availablePageIDs.insert(123456789);

    fileManagerMetadata.flush();

    auto reopened = FileManagerMetadata(filePath);
    ASSERT_EQ(reopened.availablePageIDs.size(), 3);

    std::filesystem::remove(filePath);
}
