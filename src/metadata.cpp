//
// Created by Hieu Pham on 11/14/26.
//

#include "metadata.h"

#include <cstring>
#include <filesystem>
#include <iostream>
#include <format>

Metadata::Metadata(std::string_view rootPath, std::string_view metadataFileName): rootPath(rootPath) {
    const std::string path = std::string(rootPath).append(metadataFileName);
    auto filePath = std::filesystem::path(path);
    if (!std::filesystem::exists(filePath)) {
        if (filePath.has_parent_path()) {
            std::filesystem::create_directories(filePath.parent_path());
        }

        std::ofstream create(filePath);
    }

    filestream.open(filePath, std::fstream::in | std::fstream::out);

    if (!filestream.is_open()) {
        std::cerr << "Could not open metadata file " << filePath << '\n';
        exit(1);
    }

    filestream.seekg(0, std::ios::end);
    std::streampos fileSize = filestream.tellg();

    if (filestream.fail() || fileSize == std::streampos(-1)) {
        std::cerr << "Could not determine file size for " << filePath << '\n';
        exit(1);
    }

    if (fileSize == 0) {
        return;
    }

    if (fileSize > METADATA_SIZE) {
        std::cerr << "Metadata file is corrupted!" << '\n';
        exit(1);
    }

    std::array<char, METADATA_SIZE> buffer;

    filestream.seekg(0, std::ios::beg);
    filestream.read(buffer.data(), fileSize);
    deserialize(buffer);
    initializeIndices();
}

std::array<char, METADATA_SIZE> Metadata::serialize() const {
    size_t offset = 0;
    size_t currentSizeLocal = 0;
    uint16_t totalCollections = collections.size();
    std::array<char, METADATA_SIZE> buffer;
    memcpy(buffer.data(), &totalCollections, sizeof(uint16_t));
    currentSizeLocal += sizeof(uint16_t);
    offset += sizeof(uint16_t);

    for (const auto &collection : collections) {
        uint8_t collectionNameLength = collection.size();
        if (currentSizeLocal + collectionNameLength + sizeof(collectionNameLength) > METADATA_SIZE) {
            throw std::out_of_range("Metadata size is too big");
        }
        memcpy(buffer.data() + offset, &collectionNameLength, sizeof(uint8_t));
        offset += sizeof(collectionNameLength);
        collection.copy(buffer.data() + offset, collectionNameLength);
        offset += collectionNameLength;
        currentSizeLocal += collectionNameLength + sizeof(collectionNameLength);
    }

    return buffer;
}

void Metadata::deserialize(std::span<char> bytes) {
    uint16_t totalCollections{};
    std::memcpy(&totalCollections, bytes.subspan(0, sizeof(uint16_t)).data(), sizeof(uint16_t));

    uint16_t collectionsCount = 0;
    size_t currentOffset = sizeof(totalCollections);

    while (collectionsCount < totalCollections) {
        uint8_t collectionNameLength{};
        std::memcpy(&collectionNameLength, bytes.subspan(currentOffset, sizeof(uint8_t)).data(), sizeof(uint8_t));
        currentOffset += sizeof(uint8_t);
        auto sub = bytes.subspan(currentOffset, collectionNameLength);
        collections.emplace(sub.data(), sub.size());
        currentOffset += collectionNameLength; // +1 for null-terminator
        collectionsCount++;
    }
}

bool Metadata::containsCollection(const std::string &collection) const {
    return collections.contains(collection);
}

void Metadata::flush() {
    std::array<char, METADATA_SIZE> buffer = serialize();
    filestream.seekp(0, std::ios::beg);
    filestream.write(buffer.data(), METADATA_SIZE);
    filestream.flush();
}

bool Metadata::addCollection(const std::string& collection) {
    bool sizeInvalid = collection.empty() || collection.size() > MAX_FILE_NAME_SIZE;
    bool collectionAlreadyExists = collections.contains(collection);

    if (sizeInvalid || collectionAlreadyExists) {
        return false;
    }

    collections.insert(collection);
    initializeIndex(collection);
    return true;
}

bool Metadata::removeCollection(const std::string& collection) {
    if (!collections.contains(collection)) {
        return false;
    }

    collections.erase(collection);

    std::string indexFileName = std::format(INDEX_FILE_NAME_TEMPLATE, collection);
    std::string dataFileName = std::format(DATA_FILE_NAME_TEMPLATE, collection);

    std::string indexFilePath = rootPath + indexFileName;
    std::string dataFilePath = rootPath + dataFileName;

    std::string indexFileMetadata = rootPath + indexFileName + ".metadata";
    std::string dataFileMetadata = rootPath + dataFileName + ".metadata";

    std::filesystem::remove(indexFilePath);
    std::filesystem::remove(dataFilePath);
    std::filesystem::remove(indexFileMetadata);
    std::filesystem::remove(dataFileMetadata);

    indices.erase(collection);

    return true;
}

void Metadata::initializeIndices() {
    for (const std::string& collection : collections) {
        initializeIndex(collection);
    }
}

void Metadata::initializeIndex(const std::string &collection) {
    std::string indexFileName = std::format(INDEX_FILE_NAME_TEMPLATE, collection);
    std::string dataFileName = std::format(DATA_FILE_NAME_TEMPLATE, collection);

    std::string indexFilePath = rootPath + indexFileName;
    std::string dataFilePath = rootPath + dataFileName;

    const auto index = std::make_shared<BTree<Key>>(indexFilePath, "index", dataFilePath, "data");
    indices[collection] = index;
}
