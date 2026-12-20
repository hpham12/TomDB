//
// Created by Hieu Pham on 9/19/26.
//

#ifndef TOMDB_BUFFER_MANAGER_H
#define TOMDB_BUFFER_MANAGER_H
#include <array>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <atomic>
#include <shared_mutex>

#include "buffer_frame.h"
#include "page_guard.h"
#include "commons.h"
#include "frame_lock_table.h"
#include "policy.h"
#include "two_queue_policy.h"
#include "gtest/gtest_prod.h"
#include "storage/storage_manager.h"

class BufferManager {
    // a vector containing buffer frame cached in memory
    std::vector<std::unique_ptr<BufferFrame>> bufferPool;

    // pages that are pinned (locked). Those pages will not be evicted by policy
    std::unordered_set<PageID> pinnedPages;

    // map pageId to frameId, where frameId is the index within the bufferPool.
    // As long as the mapping exist it is guaranteed that the page is cached
    std::unordered_map<PageID, FrameID> pageToFrameMapping;

    // cache eviction policy
    std::unique_ptr<Policy> policy = std::make_unique<TwoQPolicy>();

    // frames available to be taken
    std::unordered_set<FrameID> availableFrames;

    std::unique_ptr<StorageManager> storageManager = std::make_unique<StorageManager>();
    // std::unique_ptr<LockTable> lockTable;

    // An array of atomic counters to track who is using a frame
    std::array<std::atomic<uint16_t>, MAX_CACHED_PAGES> pinCounters{};

    // mutex to guard all metadata updates (bufferPool, pageToFrameMapping, pinnedPages,...)
    mutable std::shared_mutex metadataMutex;

    std::unique_ptr<FrameLockTable> frameLockTable = std::make_unique<FrameLockTable>();

    void evictPage();

    FRIEND_TEST(BufferManagerTest, EvictPage);
    FRIEND_TEST(BufferManagerTest, EvictPageFailsWithNoEvictablePage);
    FRIEND_TEST(BufferManagerTest, EvictPageFlushesDirtyPage);
    FRIEND_TEST(BufferManagerTest, EvictPageNoopWhenMappingDoesNotContainPage);
    FRIEND_TEST(BufferManagerTest, PinPageFailsWhenAvailableFramesEmpty);
    FRIEND_TEST(BufferManagerTest, ExclusivePinCachedPageRollbackWhenFailedToGetFrameLock);
    FRIEND_TEST(BufferManagerTest, SharedPinCachedPageRollbackWhenFailedToGetFrameLock);
    FRIEND_TEST(BufferManagerTest, ExclusivePinUncachedPageRollbackWhenFailedToGetFrameLock);
    FRIEND_TEST(BufferManagerTest, SharedPinUncachedPageRollbackWhenFailedToGetFrameLock);
    FRIEND_TEST(BufferManagerTest, SharedUnpinPageRollbackWhenFailedToUnlockFrame);
    FRIEND_TEST(BufferManagerTest, ExclusiveUnpinPageRollbackWhenFailedToUnlockFrame);
    FRIEND_TEST(BufferManagerTest, UnpinPageThatIsNotPinned);

    friend class PageGuard;
public:
    BufferManager();
    void unpinPage(const PageID &pageId);
    PageGuard pinPage(const PageID& pageId, LockMode lockMode);
    void flushPage(const PageID &pageId);
    void flushUncachedPage(PageID pageId, Page &page) const;
    size_t getNumPages(const std::string& fileManagerId) const;
    void registerFileManager(const std::string& fileManagerId, const std::string& filePath) const;
    bool isPinned(const PageID &pageId) const;
    PageID getAvailablePageId(const std::string& fileManagerId) const;
    // Return the last allocated page; throws std::out_of_range if the file is empty.
    PageID getActivePageId(const std::string& fileManagerId) const;
    // Append one initialized page to the file.
    void extend(const std::string& fileManagerId) const;
    // Extend the file through maxPageId (inclusive).
    void extend(const std::string& fileManagerId, size_t maxPageId) const;
    void removePage(const PageID& pageId);
    void flushAllPages();
};

#endif //TOMDB_BUFFER_MANAGER_H
