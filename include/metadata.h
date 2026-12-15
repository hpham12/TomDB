//
// Created by Hieu Pham on 11/14/26.
//

#ifndef TOMDB_METADATA_H
#define TOMDB_METADATA_H
#include <fstream>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "index/b_tree.h"

inline constexpr size_t METADATA_SIZE = 8192;

class Metadata {
    std::unordered_set<std::string> collections;
    size_t currentSize = 0;
    std::unordered_map<std::string, std::shared_ptr<BTree<Key>>> indices;
    std::string rootPath;

    void initializeIndices();

    void initializeIndex(const std::string &collection);

public:
    /**
     * Serialize metadata, using the following format:
     * <code>{totalCollections}{collection1NameSize}{collection1Name}{collection2NameSize}{collection2Name}...</code>
     */
    std::array<char, METADATA_SIZE> serialize() const;

    std::fstream filestream;

    void deserialize(std::span<char> bytes);

    bool containsCollection(const std::string &collection) const;

    bool addCollection(const std::string &collection);

    bool removeCollection(const std::string &collection);

    void flush();

    Metadata(std::string_view rootPath = DEFAULT_ROOT_PATH, std::string_view metadataFileName = DEFAULT_METADATA_FILE_NAME);

    std::shared_ptr<BTree<Key> > getIndex(const std::string &collection) {
        if (indices.contains(collection)) {
            return indices[collection];
        }

        std::cerr << "Collection " << collection << " does not exist" << '\n';
        return nullptr;
    }
};


#endif //TOMDB_METADATA_H
