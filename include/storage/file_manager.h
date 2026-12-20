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

struct FileManagerMetadata {
    constexpr static size_t SIZE = PAGE_SIZE;
    using MetadataBytes = std::array<char, SIZE>;
    std::fstream filestream;

    std::unordered_set<size_t> availablePageIDs;
    FileManagerMetadata(const std::filesystem::path &filePath);

    MetadataBytes serialize();

    // This method relies on filestream
    void parse();

    void flush() {
        filestream.seekp(0, std::ios::beg);
        filestream.write(serialize().data(), SIZE);
        filestream.flush();
    }
};

class FileManager {
    size_t numPages = 0;
    std::fstream filestream;
    std::mutex mutex;

    std::unique_ptr<FileManagerMetadata> metadata;

public:
    // TODO: Need mechanism to serialize/deserialize metadata file

    // TODO: check bound, then add to availablePageIDs, then persist this change
    void reclaimPage(size_t pageId);

    // TODO: As part of constructor, create metadata file if not exist
    // TODO: If metadata file exist, parse it to populate availablePageIds
    FileManager(const std::filesystem::path &filePath);

    ~FileManager() {
        if (filestream.is_open()) {
            filestream.close();
        }
    }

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
    // TODO: Look at availablePageIds instead. Fallback to current logic if no available page in set
    size_t getAvailablePageId();

    // Return the last allocated page without extending the file.
    // Throws std::out_of_range if the file is empty.
    size_t getActivePageId();

    void refresh();
};

#endif //TOMDB_FILE_MANAGER_H
