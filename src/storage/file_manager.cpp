#include "storage/file_manager.h"

#include <filesystem>

#include "commons.h"
#include "iostream"
#include "records/page.h"

//
// Created by Hieu Pham on 8/30/26.
//
void serializeInt(const size_t num, std::array<char, FileManagerMetadata::AVAILABLE_PAGE_IDS_SIZE> &bytes, int startIndex);
uint64_t deserializeInt(std::fstream &filestream);

FileManager::FileManager(const std::filesystem::path &filePath) {
    try {
        // 1. Extract the directory portion and create it if missing
        if (filePath.has_parent_path()) {
            std::filesystem::create_directories(filePath.parent_path());
        }

        std::filesystem::path metadataFilePath = filePath;
        metadataFilePath.concat(".metadata");

        if (!std::filesystem::exists(filePath)) {
            std::ofstream contentFile(filePath);
        }
        filestream.open(filePath, std::fstream::in | std::fstream::out);

        if (!filestream.is_open()) {
            std::cerr << "Could not open file " << filePath << '\n';
            exit(1);
        }
        metadata = std::make_unique<FileManagerMetadata>(metadataFilePath);
    } catch (const std::filesystem::filesystem_error &e) {
        std::cerr << "Filesystem error: " << e.what() << '\n';
        exit(1);
    }

    filestream.seekg(0, std::ios::end);
    std::streampos fileSize = filestream.tellg();

    if (filestream.fail() || fileSize == std::streampos(-1)) {
        std::cerr << "Could not determine file size for " << filePath << '\n';
        exit(1);
    }

    numPages = fileSize / PAGE_SIZE;
}

void FileManager::refresh() {
    filestream.seekg(0, std::ios::end);
    std::streampos fileSize = filestream.tellg();

    if (filestream.fail() || fileSize == std::streampos(-1)) {
        exit(1);
    }

    numPages = fileSize / PAGE_SIZE;
}

std::unique_ptr<Page> FileManager::load(size_t pageId) {
    std::lock_guard lock(mutex);
    if (pageId >= numPages) {
        throw std::out_of_range("Requested page not exist");
    }

    size_t offset = pageId * PAGE_SIZE;
    filestream.seekg(offset, std::ios::beg);
    auto page = std::make_unique<Page>();
    filestream.read(page->pageData.get(), PAGE_SIZE);

    return page;
}

bool FileManager::flush(size_t pageId, const Page &page) {
    std::lock_guard lock(mutex);
    if (pageId >= numPages) {
        std::cerr << "Requested page not exist" << '\n';
        return false;
    }

    size_t offset = pageId * PAGE_SIZE;
    filestream.seekp(offset, std::ios::beg);
    filestream.write(page.pageData.get(), PAGE_SIZE);
    filestream.flush();

    return true;
}

void FileManager::extend(size_t maxPageId) {
    std::lock_guard lock(mutex);
    if (maxPageId < numPages) {
        std::cerr << "maxPageId is smaller than the current number of pages" << '\n';
        return;
    }

    size_t numPagesToAdd = maxPageId - numPages + 1;

    size_t pageOffset = numPages * PAGE_SIZE;

    filestream.seekp(pageOffset, std::ios::beg);

    for (size_t i = 0; i < numPagesToAdd; i++) {
        Page newPage;
        filestream.write(newPage.pageData.get(), PAGE_SIZE);
    }

    filestream.flush();
    numPages += numPagesToAdd;
}

void FileManager::extend() {
    std::lock_guard lock(mutex);
    size_t pageOffset = numPages * PAGE_SIZE;
    Page newPage;
    filestream.seekp(pageOffset, std::ios::beg);
    filestream.write(newPage.pageData.get(), PAGE_SIZE);
    filestream.flush();
    numPages++;
}

size_t FileManager::getAvailablePageId() {
    std::lock_guard lock(mutex);
    if (!metadata->availablePageIDs.empty()) {
        auto it = metadata->availablePageIDs.begin();
        size_t availablePageId = *it;
        metadata->availablePageIDs.erase(it);
        metadata->flush();
        return availablePageId;
    }

    auto availablePage = numPages;

    // perform the extension without calling extend() to avoid deadlock
    size_t pageOffset = numPages * PAGE_SIZE;
    Page newPage;
    filestream.seekp(pageOffset, std::ios::beg);
    filestream.write(newPage.pageData.get(), PAGE_SIZE);
    filestream.flush();
    numPages++;

    return availablePage;
}

size_t FileManager::getActivePageId() {
    std::lock_guard lock(mutex);
    if (numPages == 0) {
        throw std::out_of_range("File has no active page");
    }
    return numPages - 1;
}

size_t FileManager::getNumPages() {
    std::lock_guard lock(mutex);
    return numPages;
}

void FileManager::reclaimPage(size_t pageId) {
    std::lock_guard lock(mutex);
    if (pageId >= numPages) {
        throw std::out_of_range("Requested page not exist");
    }

    if (metadata->availablePageIDs.size() < FileManagerMetadata::MAX_AVAILABLE_PAGES) {
        metadata->availablePageIDs.insert(pageId);
    }

    metadata->flush();
}

void FileManagerMetadata::parse() {
    filestream.seekg(0, std::ios::end);
    auto fileSize = filestream.tellg();

    if (fileSize == std::streampos(-1)) {
        std::cerr << "Cannot determine file size" << '\n';
        exit(0);
    }

    if (fileSize == 0) {
        return;
    }
    filestream.seekg(0, std::ios::beg);

    // get count
    uint64_t count = deserializeInt(filestream);

    availablePageIDs.clear();
    for (uint64_t i = 0; i < count; i++) {
        size_t pageId = deserializeInt(filestream);
        availablePageIDs.insert(pageId);
    }
}

FileManagerMetadata::MetadataBytes FileManagerMetadata::serialize() {
    MetadataBytes bytes;

    size_t count = availablePageIDs.size();
    serializeInt(count, bytes, 0);

    // write availablePageIds
    int currentIndex = 8;
    for (auto i = availablePageIDs.begin(); i != availablePageIDs.end(); i++) {
        size_t pageId = *i;
        serializeInt(pageId, bytes, currentIndex);
        currentIndex += 8;
        // This is to ensure that the metadata does not grow out of bound
        if (currentIndex > AVAILABLE_PAGE_IDS_SIZE - 8) {
            break;
        }
    }

    return bytes;
}

FileManagerMetadata::FileManagerMetadata(const std::filesystem::path& filePath) {
    try {
        // 1. Extract the directory portion and create it if missing
        if (filePath.has_parent_path()) {
            std::filesystem::create_directories(filePath.parent_path());
        }

        if (!std::filesystem::exists(filePath)) {
            std::ofstream create(filePath);
        }
        filestream.open(filePath, std::fstream::in | std::fstream::out);

        if (!filestream.is_open()) {
            std::cerr << "Could not open file " << filePath << '\n';
            exit(1);
        }
    } catch (const std::filesystem::filesystem_error &e) {
        std::cerr << "Filesystem error: " << e.what() << '\n';
        exit(1);
    }

    parse();
}

void serializeInt(const size_t num, std::array<char, FileManagerMetadata::AVAILABLE_PAGE_IDS_SIZE> &bytes, int startIndex) {
    int index = startIndex;
    for (int i = 0; i < 8; i++) {
        bytes[index] = static_cast<char>(num >> (8 * i));
        index++;
    }
}

uint64_t deserializeInt(std::fstream &filestream) {
    std::array<char, 8> bytes;
    filestream.read(bytes.data(), bytes.size());

    uint64_t result;
    auto *ptr = reinterpret_cast<std::byte*>(&result);

    for (int i = 0; i < 8; i++) {
        ptr[i] = static_cast<std::byte>(bytes[i]);
    }

    return result;
}
