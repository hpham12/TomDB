//
// Created by Hieu Pham on 10/4/26.
//

#ifndef TOMDB_NODE_H
#define TOMDB_NODE_H
#include <array>
#include <stdexcept>

#include "gtest/gtest_prod.h"
#include "commons.h"
#include "node_format.h"

template<class K>
class NodeSerializer;
template<class K>
class BTree;

class Node {
    template<class K>
    friend class NodeSerializer;
    template<class K>
    friend class BTree;

protected:
    PageID id = INVALID_PAGE_ID;
    PageID parentId = INVALID_PAGE_ID;
    uint16_t level;
    uint16_t count;

public:
    Node(Node &node) = default;

    [[nodiscard]] PageID getParentId() const { return this->parentId; }
    [[nodiscard]] PageID getId() const { return id; }

    void setId(const PageID &nodeId) { this->id = nodeId; }

    [[nodiscard]] bool isLeaf() const {
        return level == 0;
    }

    [[nodiscard]] bool isRoot() const {
        return parentId == INVALID_PAGE_ID;
    }

    void incrementCount() {
        count++;
    }

    Node(uint16_t level = 0, uint16_t count = 0)
        : level(level), count(count) {
    }

    [[nodiscard]] uint16_t getLevel() const { return level; }
    [[nodiscard]] uint16_t getCount() const { return count; }

    virtual bool isFull() {
        throw std::logic_error("Fullness requires a leaf or inner node");
    }

    virtual ~Node() = default;
};

template<class K>
class LeafNode : public Node {
    friend class NodeSerializer<K>;
    friend class BTree<K>;
    static constexpr uint16_t kCapacity = NodeFormat::Layout<K>::LEAF_CAPACITY;
    static constexpr uint16_t minCapacity = kCapacity/2;
    std::array<Record, kCapacity> records{};
    std::array<K, kCapacity> keys{};
    PageID next = INVALID_PAGE_ID;

    FRIEND_TEST(LeafNodeTest, GetKeyIndex);

public:
    LeafNode() : Node(0, 0) {
    }

    LeafNode(LeafNode &node) = default;

    /**
     * Get the record, given the <code>key</code>
     *
     * @return result record if key is found, or <code>INVALID_RECORD</code> otherwise
     */
    Record getRecord(K key) const;

    /**
     * Get the index where <code>key</code> will be placed in the <code>keys</code> array
     */
    int getKeyIndex(K key) const;

    /**
     * Get the index of <code>key</code> in <code>keys</code>
     */
    int findKey(K key) const;

    /**
     * Add a key and record to the node.
     *
     * @return <code>true</code> if insertion is successful, <code>false</code> otherwise
     */
    bool add(K key, Record record);

    /**
     * Update a record, given a key
     *
     * @return <code>true</code> if update is successful, <code>false</code> otherwise
     */
    bool update(K key, Record newRecord);

    static uint16_t getKCapacity() {
        return kCapacity;
    }

    [[nodiscard]] PageID getNext() const {
        return next;
    }

    bool isFull() override {
        return count == kCapacity;
    }

    /**
     * Remove key and record from a leaf node
     * @param key the key to remove
     * @return <code>true</code> if remove successfully, <code>false</code> otherwise
     */
    [[nodiscard]] bool remove(K key);

    [[nodiscard]] bool canDonate() const {
        return count > minCapacity;
    }

    [[nodiscard]] std::unique_ptr<LeafNode> getLeftSibling();

    [[nodiscard]] std::unique_ptr<LeafNode> getRightSibling();

    [[nodiscard]] bool containsKey(K key) const {
        return findKey(key) != -1;
    }

    [[nodiscard]] bool isUnderFlow() const {
        return count < minCapacity;
    }
};

template<class K>
class InnerNode : public Node {
    friend class NodeSerializer<K>;
    friend class BTree<K>;
    static constexpr uint16_t kCapacity = NodeFormat::Layout<K>::INNER_CAPACITY;
    static constexpr uint16_t minCapacity = kCapacity/2;
    std::array<K, kCapacity> keys{};
    std::array<PageID, kCapacity + 1> children{};

    FRIEND_TEST(InnerNodeTest, GetKeyIndex);
    FRIEND_TEST(BTreeTest, InsertSplitsInnerRoot);
    FRIEND_TEST(BTreeTest, InsertSplitsInnerWithParent);
    FRIEND_TEST(BTreeTest, InsertRandomOrder);

public:
    InnerNode() : Node(1, 0) {
    }

    InnerNode(InnerNode &node) = default;

    void setCount(uint16_t value) { count = value; }

    /**
     * Get the index where <code>key</code> will be placed in the <code>keys</code> array
     */
    int getKeyIndex(K key) const;

    /**
     * Add a key to the node. This method will throw an exception if the node is full.
     * Adding a key will not increase the count. The caller has to do that manually, in a safe way.
     *
     * @return index where <code>key</code> is added, or `INVALID_INDEX` if the insertion is not successful
     */
    int addKey(K key);

    /**
     * Add a <code>child</code> into the node, given the <code>index</code>.
     * Adding a child will not increase the count. The caller has to do that manually, in a safe way.
     *
     * @return <code>true</code> if insertion is successful, <code>false</code> otherwise
     */
    bool addChild(PageID child, int index);

    static uint16_t getKCapacity() {
        return kCapacity;
    }

    bool isFull() override {
        return count == kCapacity;
    }

    bool removeKey(int index);

    bool removeChildPointer(int index);

    [[nodiscard]] bool canDonate() const {
        return count > minCapacity;
    }

    [[nodiscard]] bool isUnderFlow() const {
        return count < minCapacity;
    }

    [[nodiscard]] int getChildPointerIndex(const PageID &child) const;
};

#include "node.tpp"

#endif //TOMDB_NODE_H
