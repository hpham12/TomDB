//
// Created by Hieu Pham on 9/12/26.
//

#include "storage/file_manager.h"

#include <gtest/gtest.h>
#include <cstdint>
#include <filesystem>
#include <random>

class FileManagerTest : public testing::Test {
protected:

    void SetUp() override {
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_int_distribution distr(1, 10000);
        int randomNum = distr(gen);

        filePath = std::filesystem::temp_directory_path() / ("tomdb_test" + std::to_string(randomNum) + ".data");
        metadataPath = filePath;
        metadataPath += ".metadata";
        std::filesystem::remove(metadataPath);
        std::ofstream create(filePath);
    }

    void TearDown() override {
        std::filesystem::remove(metadataPath);
        std::filesystem::remove(filePath);
    }

    std::filesystem::path filePath;
    std::filesystem::path metadataPath;
};

TEST_F(FileManagerTest, InitializationWhenDataFileNotExists) {
    std::filesystem::remove(filePath);
    FileManager fileManager(filePath);

    ASSERT_EQ(fileManager.getNumPages(), 0);
    EXPECT_EQ(std::filesystem::file_size(filePath), 0);
}

TEST_F(FileManagerTest, RefreshSeesPagesAppendedByAnotherManager) {
    FileManager reader(filePath);
    FileManager writer(filePath);

    // Refreshing an empty file must not allocate any pages.
    reader.refresh();
    EXPECT_EQ(reader.getNumPages(), 0);
    EXPECT_THROW(reader.getActivePageId(), std::out_of_range);

    for (size_t pageId = 0; pageId < 3; ++pageId) {
        SCOPED_TRACE(pageId);
        Page page;
        auto tuple = std::make_unique<Tuple>();
        tuple->addField(std::make_unique<Field>(static_cast<int>(pageId), "value"));
        ASSERT_EQ(page.addTuple(std::move(tuple), nullptr), 0);
        writer.extend();
        ASSERT_TRUE(writer.flush(pageId, page));

        // The reader caches the page count until explicitly refreshed.
        EXPECT_EQ(reader.getNumPages(), pageId);
        EXPECT_THROW(reader.load(pageId), std::out_of_range);
        reader.refresh();
        EXPECT_EQ(reader.getNumPages(), pageId + 1);
        EXPECT_EQ(reader.getActivePageId(), pageId);
        auto loaded = reader.load(pageId);
        ASSERT_NE(loaded, nullptr);
        EXPECT_EQ(std::string(loaded->pageData.get(), PAGE_SIZE),
                  std::string(page.pageData.get(), PAGE_SIZE));

        // Repeated refreshes neither grow the file nor change the bounds.
        reader.refresh();
        EXPECT_EQ(reader.getNumPages(), pageId + 1);
        EXPECT_EQ(std::filesystem::file_size(filePath), (pageId + 1) * PAGE_SIZE);
        EXPECT_THROW(reader.load(pageId + 1), std::out_of_range);
    }
}

TEST_F(FileManagerTest, InitializationWhenFileExistsWithNoData) {
    FileManager fileManager(filePath);

    ASSERT_EQ(fileManager.getNumPages(), 0);
    EXPECT_EQ(std::filesystem::file_size(filePath), 0);
}

TEST_F(FileManagerTest, InitializationWithExistingData) {
    std::fstream filestream;
    filestream.open(filePath, std::fstream::in | std::fstream::out);
    filestream.seekp(0, std::fstream::beg);

    for (size_t i = 0; i < 10; i++) {
        Page page;
        filestream.write(page.pageData.get(), PAGE_SIZE);
    }

    filestream.flush();
    FileManager fileManager(filePath);

    ASSERT_EQ(fileManager.getNumPages(), 10);
}

TEST_F(FileManagerTest, LoadExistingPage) {
    std::fstream filestream;
    filestream.open(filePath, std::fstream::in | std::fstream::out);
    filestream.seekp(0, std::fstream::beg);

    Page newPage;
    Slot* newSlot = reinterpret_cast<Slot*>(newPage.pageData.get());
    newSlot->empty = false;
    newSlot->offset = 123;
    newSlot->size = 123456;
    filestream.write(newPage.pageData.get(), PAGE_SIZE);
    filestream.flush();

    FileManager fileManager(filePath);
    auto page = fileManager.load(0);

    Slot* slot = reinterpret_cast<Slot*>(page->pageData.get());
    ASSERT_EQ(slot->empty, false);
    ASSERT_EQ(slot->offset, 123);
    ASSERT_EQ(slot->size, 123456);
}

TEST_F(FileManagerTest, LoadPageOutOfBound) {
    FileManager fileManager(filePath);
    ASSERT_THROW(fileManager.load(0), std::out_of_range);
    ASSERT_THROW(fileManager.load(2), std::out_of_range);
}

TEST_F(FileManagerTest, FlushPage) {
    std::fstream filestream;
    filestream.open(filePath, std::fstream::in | std::fstream::out);
    filestream.seekp(0, std::fstream::beg);
    Page newPage;

    Slot* newSlots = reinterpret_cast<Slot*>(newPage.pageData.get());
    newSlots[0].empty = false;
    newSlots[0].offset = 123;
    newSlots[0].size = 123456;

    filestream.write(newPage.pageData.get(), PAGE_SIZE);
    filestream.flush();
    FileManager fileManager(filePath);

    auto page = fileManager.load(0);
    Slot* slots = reinterpret_cast<Slot*>(page->pageData.get());
    ASSERT_EQ(slots[0].empty, false);

    slots->empty = true;
    ASSERT_EQ(fileManager.flush(0, *page), true);

    page = fileManager.load(0);
    slots = reinterpret_cast<Slot*>(page->pageData.get());
    ASSERT_EQ(slots[0].empty, true);
}

TEST_F(FileManagerTest, FlushPageOutOfBound) {
    Page page;
    FileManager fileManager(filePath);
    ASSERT_FALSE(fileManager.flush(0, page));
    ASSERT_EQ(fileManager.flush(2, page), false);
}

TEST_F(FileManagerTest, ExtendPage) {
    FileManager fileManager(filePath);
    ASSERT_THROW(fileManager.load(0), std::out_of_range);
    fileManager.extend();

    auto page = fileManager.load(0);
    Slot *slots = reinterpret_cast<Slot*>(page->pageData.get());
    ASSERT_EQ(slots[0].empty, true);
    ASSERT_EQ(slots[0].offset, INVALID_VALUE);
    ASSERT_EQ(slots[0].size, INVALID_VALUE);
}

TEST_F(FileManagerTest, ExtendTilPage) {
    FileManager fileManager(filePath);
    ASSERT_THROW(fileManager.load(10), std::out_of_range);
    fileManager.extend(10);

    auto page = fileManager.load(10);
    Slot *slots = reinterpret_cast<Slot*>(page->pageData.get());
    ASSERT_EQ(slots[0].empty, true);
    ASSERT_EQ(slots[0].offset, INVALID_VALUE);
    ASSERT_EQ(slots[0].size, INVALID_VALUE);
}

TEST_F(FileManagerTest, ExtendTilPageSmallerThanNumPages) {
    FileManager fileManager(filePath);
    fileManager.extend(10);

    ASSERT_EQ(fileManager.getNumPages(), 11);
    fileManager.extend(9);
    ASSERT_EQ(fileManager.getNumPages(), 11);
}

TEST_F(FileManagerTest, ReopenPreservesPagesAndExtensionDoesNotOverwriteData) {
    Page newPage;
    auto tuple = std::make_unique<Tuple>();
    tuple->addField(std::make_unique<Field>(std::string("persisted"), "value"));
    ASSERT_EQ(newPage.addTuple(std::move(tuple), nullptr), 0);

    const std::string expected(newPage.pageData.get(), PAGE_SIZE);

    {
        FileManager fileManager(filePath);
        fileManager.extend(2);
        ASSERT_TRUE(fileManager.flush(1, newPage));
        fileManager.extend(4);
    }

    FileManager fileManager(filePath);
    ASSERT_EQ(fileManager.getNumPages(), 5);
    ASSERT_EQ(std::filesystem::file_size(filePath), 5 * PAGE_SIZE);

    auto updatedPage = fileManager.load(1);
    ASSERT_EQ(std::string(updatedPage->pageData.get(), PAGE_SIZE), expected);

    for (uint16_t pageId : {0, 2, 3, 4}) {
        auto page = fileManager.load(pageId);
        Slot* slots = reinterpret_cast<Slot*>(page->pageData.get());
        for (size_t i = 0; i < MAX_SLOTS; i++) {
            ASSERT_TRUE(slots[i].empty);
        }
    }

    ASSERT_THROW(fileManager.load(5), std::out_of_range);
    ASSERT_FALSE(fileManager.flush(5, newPage));
}


TEST_F(FileManagerTest, GetAvailablePageIdAppendsInitializedPages) {
    FileManager fileManager(filePath);
    for (size_t expectedId = 0; expectedId < 2; ++expectedId) {
        const auto pageId = fileManager.getAvailablePageId();
        ASSERT_EQ(pageId, expectedId);
        ASSERT_EQ(fileManager.getNumPages(), expectedId + 1);
        ASSERT_EQ(std::filesystem::file_size(filePath), (expectedId + 1) * PAGE_SIZE);
        auto page = fileManager.load(pageId);
        const auto *slots = reinterpret_cast<const Slot*>(page->pageData.get());
        for (size_t i = 0; i < MAX_SLOTS; ++i) {
            EXPECT_TRUE(slots[i].empty);
            EXPECT_EQ(slots[i].offset, INVALID_VALUE);
            EXPECT_EQ(slots[i].size, INVALID_VALUE);
        }
    }
}

TEST_F(FileManagerTest, GetActivePageIdReturnsLastPageWithoutAllocating) {
    FileManager manager(filePath);
    EXPECT_THROW(manager.getActivePageId(), std::out_of_range);
    EXPECT_EQ(manager.getNumPages(), 0);
    for (size_t i = 0; i < 2; ++i) {
        const auto allocated = manager.getAvailablePageId();
        EXPECT_EQ(manager.getActivePageId(), allocated);
        EXPECT_EQ(manager.getActivePageId(), allocated);
        EXPECT_EQ(manager.getNumPages(), i + 1);
        EXPECT_EQ(std::filesystem::file_size(filePath), (i + 1) * PAGE_SIZE);
    }
}

TEST_F(FileManagerTest, ReclaimedPageAvailableForReuse) {
    FileManager manager(filePath);
    manager.extend(2);
    ASSERT_EQ(manager.getNumPages(), 3);
    ASSERT_EQ(manager.getAvailablePageId(), 3);
    manager.reclaimPage(0);
    ASSERT_EQ(manager.getAvailablePageId(), 0);
}

TEST_F(FileManagerTest, ReclaimPageCapsFreeListAtMetadataCapacity) {
    constexpr size_t maxAvailablePages = FileManagerMetadata::MAX_AVAILABLE_PAGES;

    FileManager manager(filePath);
    manager.extend(maxAvailablePages + 10);

    for (int i = 0; i < maxAvailablePages + 10; ++i) {
        manager.reclaimPage(i);
    }

    ASSERT_EQ(manager.metadata->availablePageIDs.size(), maxAvailablePages);
}

TEST_F(FileManagerTest, ReclaimedPageThrowsErrorForInvalidPage) {
    FileManager manager(filePath);
    manager.extend(2);
    ASSERT_THROW(manager.reclaimPage(5), std::out_of_range);
}
