//
// Created by Hieu Pham on 10/4/26.
//

#ifndef TOMDB_B_TREE_H
#define TOMDB_B_TREE_H
#include <filesystem>

#include "index_header.h"
#include "buffer/buffer_manager.h"
#include "index/node.h"
#include "records/tuple.h"

template <class K>
class BTree {
  std::filesystem::path indexFilePath;
  std::filesystem::path dataFilePath;
  PageID rootId;
  std::unique_ptr<BufferManager> bufferManager = std::make_unique<BufferManager>();
  std::string indexFileId;
  std::string dataFileId;
  std::unique_ptr<LeafNode<K>> findLeafNode(K key);
  std::unique_ptr<IndexHeader> indexHeader;
  PageID headerPageId;

  void persistHeaderPage(bool eagerFlush = false);

public:
  BTree(std::filesystem::path indexFilePath, std::string indexFileId,
    std::filesystem::path dataFilePath, std::string dataFileId);
  ~BTree();
  bool insert(K key, std::unique_ptr<Tuple> value);
  bool remove(K key);
  std::unique_ptr<Tuple> get(K key);
  std::vector<std::unique_ptr<Tuple>> getAll(K from , K to);
  bool update(K key, std::unique_ptr<Tuple> newValue);

  // methods for testing
  [[nodiscard]] PageID getRootId() const {
    return rootId;
  }

  void splitInnerNode(InnerNode<K> *childNode, InnerNode<K> *parentNode);

  // This method should only be used for root node
  void splitInnerNode(InnerNode<K> *childNode);

  void splitLeafNode(LeafNode<K> *childNode,InnerNode<K> *parentNode);

  // This method should only be used for root node
  void splitLeafNode(LeafNode<K> *childNode);

  void handleUnderFlow(const std::unique_ptr<LeafNode<K>> &node);

  void handleUnderFlow(const std::unique_ptr<InnerNode<K>> &node, PageGuard &currentPage);

  PageID getLeftSibling(const std::unique_ptr<LeafNode<K>> &leaf) {
    return getLeftSibling(*leaf);
  }

  PageID getRightSibling(const std::unique_ptr<LeafNode<K>> &leaf) {
    return getRightSibling(*leaf);
  }

  PageID getLeftSibling(const std::unique_ptr<InnerNode<K>> &inner) {
    return getLeftSibling(*inner);
  }

  PageID getRightSibling(const std::unique_ptr<InnerNode<K>> &inner) {
    return getRightSibling(*inner);
  }

  PageID getLeftSibling(const Node &node);

  PageID getRightSibling(const Node &node);
};

#include "b_tree.tpp"

#endif //TOMDB_B_TREE_H
