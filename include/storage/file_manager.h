//
// Created by Hieu Pham on 8/30/26.
//

#ifndef TOMDB_FILE_MANAGER_H
#define TOMDB_FILE_MANAGER_H

#include <array>
#include <fstream>
#include <filesystem>
#include <unordered_set>

#include "../records/page.h"
#include "gtest/gtest_prod.h"

class FileManagerTest;

struct FileManagerMetadata {
    constexpr static size_t TOTAL_SIZE = PAGE_SIZE * 2;

    // We assume deletions are rare, so one metadata page should hold all free page IDs.
    // Keeping the set in memory avoids a disk read when choosing a page. If the list
    // outgrows this limit, some free pages may go unused after the file is reopened.
    constexpr static size_t AVAILABLE_PAGE_IDS_SIZE = PAGE_SIZE;

    // Why -1? Because the first 8 bytes are used for the set's size
    constexpr static size_t MAX_AVAILABLE_PAGES = (PAGE_SIZE/sizeof(uint64_t)) - 1;
    using MetadataBytes = std::array<char, AVAILABLE_PAGE_IDS_SIZE>;
    std::fstream filestream;

    std::unordered_set<size_t> availablePageIDs;
    explicit FileManagerMetadata(const std::filesystem::path &filePath);

    MetadataBytes serialize();

    // This method relies on filestream
    void parse();

    void flush() {
        filestream.seekp(0, std::ios::beg);
        auto serializedBytes = serialize();
        filestream.write(serialize().data(), serializedBytes.size());
        filestream.flush();
    }

    ~FileManagerMetadata() = default;
};

class FileManager {
    size_t numPages = 0;
    std::fstream filestream;
    std::mutex mutex;

    std::unique_ptr<FileManagerMetadata> metadata;

    FRIEND_TEST(FileManagerTest, ReclaimPageCapsFreeListAtMetadataCapacity);

public:
    void reclaimPage(size_t pageId);

    explicit FileManager(const std::filesystem::path &filePath);

    ~FileManager() = default;

    /**
     * load the page, given <code>pageId</code>
     */
    std::unique_ptr<Page> load(size_t pageId);

    /**
     * Flush the input <code>page</code>, given the <code>pageId</code>
     */
    bool flush(size_t pageId, const Page &page);

    /**
     * Extend file by one page
     *
     */
    void extend();

    /**
     * Extend file page up to <code>maxPageId</code>
     */
    void extend(size_t maxPageId);

    /**
     * Get the current numPages
     */
    size_t getNumPages();

    /**
     * Get an available pageId
     */
    size_t getAvailablePageId();

    // Return the last allocated page without extending the file.
    // Throws std::out_of_range if the file is empty.
    size_t getActivePageId();

    void refresh();
};

#endif //TOMDB_FILE_MANAGER_H
