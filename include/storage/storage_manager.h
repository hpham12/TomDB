//
// Created by Hieu Pham on 8/30/26.
//

#ifndef TOMDB_STORAGEMANAGER_H
#define TOMDB_STORAGEMANAGER_H
#include <string>
#include <unordered_map>
#include <stdexcept>

#include "file_manager.h"

class StorageManager {
    std::unordered_map<std::string, std::unique_ptr<FileManager>> fileManagers;

public:
    StorageManager();

    /**
     * Register a file manager, given its id and filePath
     */
    bool registerFileManager(const std::string& fileManagerId, const std::string& filePath);

    /**
     * Get a page, using <code>PageID</code>
     */
    std::unique_ptr<Page> getPage(const PageID& pageId);

    /**
     * Flush a page, given its <code>PageID</code> and content
     */
    bool flushPage(PageID pageId, Page &page);

    /**
     * Extend file by one page, given the <code>fileManagerId</code>
     *
     */
    void extend(const std::string &fileManagerId);

    /**
     * Extend file page up to <code>maxPageId</code>
     */
    void extend(const std::string &fileManagerId, size_t maxPageId);

    /**
     * Get the current number of pages of a file, given the <code>fileManagerId</code>
     */
    size_t getNumPages(const std::string &fileManagerId);

    /**
     * Get the underlying <code>FileManager</code> given the <code>fileManagerId</code>
     */
    std::unique_ptr<FileManager> &getFileManager(const std::string &fileManagerId);

    /**
     * Get an available pageId
     */
    PageID getAvailablePageId(const std::string &fileManagerId);

    /**
     * Return the last allocated page; throws std::out_of_range if the file is empty.
     */
    PageID getActivePageId(const std::string &fileManagerId);

    /**
     * Reclaim a page. After the reclaim, a page will be available to be reused
     * @param pageId page to reclaim
     */
    void reclaimPage(const PageID& pageId);
};

class FileManagerNotRegisteredException : public std::runtime_error {
public:
    FileManagerNotRegisteredException(const std::string& message)
        : std::runtime_error(message) {}

    FileManagerNotRegisteredException()
        : std::runtime_error("FileManager not registered") {}
};


#endif //TOMDB_STORAGEMANAGER_H
