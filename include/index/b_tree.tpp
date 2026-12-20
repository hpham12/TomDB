//
// Created by Hieu Pham on 10/4/26.
//
#pragma once

#include <cstring>
#include <cassert>

#include "index_header.h"
#include "index/node_serializer.h"
#include "index/node.h"
#include "records/page.h"

template<typename K>
BTree<K>::BTree(std::filesystem::path indexFilePath, std::string indexFileId,
                std::filesystem::path dataFilePath, std::string dataFileId) {
    this->indexFilePath = indexFilePath;
    this->indexFileId = indexFileId;
    this->dataFilePath = dataFilePath;
    this->dataFileId = dataFileId;
    bufferManager->registerFileManager(indexFileId, indexFilePath);
    bufferManager->registerFileManager(dataFileId, dataFilePath);

    auto numPages = bufferManager->getNumPages(indexFileId);

    // Index exists
    if (numPages > 0) {
        this->headerPageId = PageID{indexFileId,  0};
        auto headerPage = bufferManager->pinPage(headerPageId, SHARED);

        std::span<const char> bytes(headerPage->pageData.get(), PAGE_SIZE);

        IndexHeader header = IndexHeader::deserialize(bytes);

        this->indexHeader = std::make_unique<IndexHeader>(header);
        auto rootOffset = indexHeader->getRootOffset();
        this->rootId = PageID{indexFileId, rootOffset};

        return;
    }

    // Index file does not exist yet
    this->headerPageId = bufferManager->getAvailablePageId(indexFileId);
    indexHeader = std::make_unique<IndexHeader>();

    PageID id = bufferManager->getAvailablePageId(indexFileId);
    LeafNode<K> root;
    root.setId(id);
    indexHeader->setRootOffset(id.fileManagerPageId);

    // initializing root
    auto rootPage = bufferManager->pinPage(id, EXCLUSIVE);
    memcpy(rootPage->pageData.get(), NodeSerializer<K>::serialize(root).data(), PAGE_SIZE);

    // TODO: Can we lazily init here?
    bufferManager->flushPage(id);
    rootId = id;

    // initializing header
    indexHeader->setRootOffset(rootId.fileManagerPageId);
    persistHeaderPage(true);
}

template<class K>
void BTree<K>::persistHeaderPage(bool eagerFlush) {
    indexHeader->setRootOffset(rootId.fileManagerPageId);
    auto headerPage = bufferManager->pinPage(this->headerPageId, EXCLUSIVE);
    memcpy(headerPage->pageData.get(), indexHeader->serialize().data(), PAGE_SIZE);

    if (eagerFlush) {
        bufferManager->flushPage(this->headerPageId);
    } else {
        headerPage.markDirty();
    }
}

template<typename K>
bool BTree<K>::insert(K key, std::unique_ptr<Tuple> value) {
    if (value->getSize() > Page::MAX_SLOT_SIZE) {
        std::cerr << "Entry is too large" << '\n';
        return false;
    }
    // Approach: Traverse top-down and preemptively split full nodes

    // Split root node if full
    {
        auto rootPage = bufferManager->pinPage(rootId, EXCLUSIVE);
        std::span<const char> bytes(rootPage->pageData.get(), PAGE_SIZE);

        auto isLeaf = NodeSerializer<K>::isLeaf(bytes);

        if (isLeaf) {
            auto rootNode = NodeSerializer<K>::deserializeLeaf(bytes);
            if (rootNode.isFull()) {
                bufferManager->unpinPage(rootId);
                splitLeafNode(&rootNode);
                rootId = rootNode.getParentId();
            }
        } else {
            auto rootNode = NodeSerializer<K>::deserializeInner(bytes);
            if (rootNode.isFull()) {
                bufferManager->unpinPage(rootId);
                splitInnerNode(&rootNode);
                rootId = rootNode.getParentId();
            }
        }

        indexHeader->setRootOffset(rootId.fileManagerPageId);
        persistHeaderPage(true);
    }

    auto currentNodeId = rootId;
    std::shared_ptr<Node> currentNode;

    {
        auto rootPage = bufferManager->pinPage(currentNodeId, SHARED);
        std::span<const char> bytes(rootPage->pageData.get(), PAGE_SIZE);

        auto isLeaf = NodeSerializer<K>::isLeaf(bytes);

        if (isLeaf) {
            auto leafNode = NodeSerializer<K>::deserializeLeaf(bytes);
            currentNode = std::make_shared<LeafNode<K> >(leafNode);
        } else {
            auto innerNode = NodeSerializer<K>::deserializeInner(bytes);
            currentNode = std::make_shared<InnerNode<K> >(innerNode);
        }
    }

    std::shared_ptr<Node> parentNode = nullptr;
    while (!currentNode->isLeaf()) {
        std::shared_ptr<InnerNode<K> > castedNode = static_pointer_cast<InnerNode<K> >(currentNode);
        int keyIndex = castedNode->getKeyIndex(key);

        // load child and preemptively split it
        PageID childId = castedNode->children[keyIndex];
        auto childPage = bufferManager->pinPage(childId, EXCLUSIVE);
        std::span<const char> childBytes(childPage->pageData.get(), PAGE_SIZE);
        auto isChildLeaf = NodeSerializer<K>::isLeaf(childBytes);
        std::shared_ptr<Node> childNode;
        if (isChildLeaf) {
            auto leaf = NodeSerializer<K>::deserializeLeaf(childBytes);
            childNode = std::make_unique<LeafNode<K> >(leaf);
            if (childNode->isFull()) {
                bufferManager->unpinPage(childId);
                splitLeafNode(static_cast<LeafNode<K> *>(childNode.get()), castedNode.get());
                bufferManager->pinPage(childId, EXCLUSIVE);
            }
        } else {
            auto inner = NodeSerializer<K>::deserializeInner(childBytes);
            childNode = std::make_unique<InnerNode<K> >(inner);
            if (childNode->isFull()) {
                bufferManager->unpinPage(childId);
                splitInnerNode(static_cast<InnerNode<K> *>(childNode.get()), castedNode.get());
                bufferManager->pinPage(childId, EXCLUSIVE);
            }
        }

        keyIndex = castedNode->getKeyIndex(key);

        auto newChildId = castedNode->children[keyIndex];
        if (newChildId != childId) {
            childPage = bufferManager->pinPage(newChildId, EXCLUSIVE);
            childBytes = {childPage->pageData.get(), PAGE_SIZE};
            isChildLeaf = NodeSerializer<K>::isLeaf(childBytes);
            if (isChildLeaf) {
                auto leaf = NodeSerializer<K>::deserializeLeaf(childBytes);
                childNode = std::make_unique<LeafNode<K> >(leaf);
            } else {
                auto inner = NodeSerializer<K>::deserializeInner(childBytes);
                childNode = std::make_unique<InnerNode<K> >(inner);
            }
        }

        parentNode = currentNode;
        currentNode = childNode;
    }

    // Since current node might have been split, we need to determine whether they key should go to
    // currentNode, or its right sibling
    std::shared_ptr<LeafNode<K> > targetNode;
    if (parentNode != nullptr) {
        int keyIndex = static_pointer_cast<InnerNode<K> >(parentNode)->getKeyIndex(key);
        auto childId = static_pointer_cast<InnerNode<K> >(parentNode)->children[keyIndex];

        if (childId != currentNode->id) {
            auto childPage = bufferManager->pinPage(childId, EXCLUSIVE);
            std::span<const char> childBytes(childPage->pageData.get(), PAGE_SIZE);
            auto leaf = NodeSerializer<K>::deserializeLeaf(childBytes);
            targetNode = std::make_shared<LeafNode<K> >(leaf);
        } else {
            targetNode = static_pointer_cast<LeafNode<K> >(currentNode);
        }
    } else {
        targetNode = static_pointer_cast<LeafNode<K> >(currentNode);
    }


    PageID dataPageId;
    if (bufferManager->getNumPages(dataFileId) == 0) {
        dataPageId = bufferManager->getAvailablePageId(dataFileId);
    } else {
        dataPageId = bufferManager->getActivePageId(dataFileId);
    }


    auto dataPage = bufferManager->pinPage(dataPageId, EXCLUSIVE);

    size_t slotIndx = dataPage->addTuple(value->clone(), nullptr);
    if (slotIndx == INVALID_VALUE) {
        dataPageId = bufferManager->getAvailablePageId(dataFileId);
        dataPage = bufferManager->pinPage(dataPageId, EXCLUSIVE);
        slotIndx = dataPage->addTuple(value->clone(), nullptr);
    }
    if (slotIndx == INVALID_VALUE) {
        return false;
    }
    if (!targetNode->add(key, Record{.pageId = dataPageId, .slotIndex = slotIndx})) {
        return false;
    }

    auto currentIndexPage = bufferManager->pinPage(targetNode->id, EXCLUSIVE);
    memcpy(currentIndexPage->pageData.get(), NodeSerializer<K>::serialize(*targetNode).data(), PAGE_SIZE);
    bufferManager->flushPage(targetNode->id);
    bufferManager->flushPage(dataPageId);

    return true;
}

template<typename K>
bool BTree<K>::remove(K key) {
    auto const leafNode = findLeafNode(key);

    if (!leafNode->containsKey(key)) {
        return false;
    }

    auto record = leafNode->getRecord(key);

    if (record == INVALID_RECORD) {
        return false;
    }

    if (!leafNode->remove(key)) {
        return false;
    }

    if (!leafNode->isRoot() && leafNode->isUnderFlow()) {
        handleUnderFlow(leafNode);
    } else {
        // flush change for page
        auto nodePage = bufferManager->pinPage(leafNode->getId(), EXCLUSIVE);
        memcpy(nodePage->pageData.get(), NodeSerializer<K>::serialize(*leafNode).data(), PAGE_SIZE);
    }

    // remove the tuple from storage
    auto leafPage = bufferManager->pinPage(record.pageId, EXCLUSIVE);
    leafPage->deleteTuple(record.slotIndex);
    bufferManager->flushPage(record.pageId);

    bufferManager->flushPage(leafNode.pageId);

    return true;
}

template<typename K>
void BTree<K>::handleUnderFlow(const std::unique_ptr<LeafNode<K>> &node) {
    auto leftId = getLeftSibling(node);
    auto rightId = getRightSibling(node);
    auto parentPage = bufferManager->pinPage(node->parentId, EXCLUSIVE);
    std::span<const char> parentBytes(parentPage->pageData.get(), PAGE_SIZE);
    auto parentNode = NodeSerializer<K>::deserializeInner(parentBytes);

    std::unique_ptr<LeafNode<K>> left = nullptr;
    PageGuard leftPage;
    std::unique_ptr<LeafNode<K>> right = nullptr;
    PageGuard rightPage;

    if (leftId == INVALID_PAGE_ID) {
        left = nullptr;
    } else {
        leftPage = bufferManager->pinPage(leftId, EXCLUSIVE);
        std::span<const char> leftBytes(leftPage->pageData.get(), PAGE_SIZE);
        auto leftSibling = NodeSerializer<K>::deserializeLeaf(leftBytes);
        left = std::make_unique<LeafNode<K>>(leftSibling);
    }

    auto currentPage = bufferManager->pinPage(node->id, EXCLUSIVE);

    if (rightId == INVALID_PAGE_ID) {
        right = nullptr;
    } else {
        rightPage = bufferManager->pinPage(rightId, EXCLUSIVE);
        std::span<const char> rightBytes(rightPage->pageData.get(), PAGE_SIZE);
        auto rightSibling = NodeSerializer<K>::deserializeLeaf(rightBytes);
        right = std::make_unique<LeafNode<K>>(rightSibling);
    }

    assert(left != nullptr || right != nullptr);

    if (left != nullptr && left->canDonate()) {
        // move from left sibling
        auto keyToMove = left->keys[left->count - 1];
        auto recordToMove = left->records[left->count - 1];
        node->add(keyToMove, recordToMove);
        --left->count;

        // update separator key
        auto childPointerIndx = parentNode.getChildPointerIndex(left->getId());
        parentNode.keys[childPointerIndx] = keyToMove;

        memcpy(currentPage->pageData.get(), NodeSerializer<K>::serialize(*node).data(), PAGE_SIZE);
        memcpy(leftPage->pageData.get(), NodeSerializer<K>::serialize(*left).data(), PAGE_SIZE);
        memcpy(parentPage->pageData.get(), NodeSerializer<K>::serialize(parentNode).data(), PAGE_SIZE);

        currentPage.markDirty();
        leftPage.markDirty();
        parentPage.markDirty();
    } else if (right != nullptr && right->canDonate()) {
        // move from right sibling
        auto keyToMove = right->keys[0];
        auto recordToMove = right->records[0];
        node->add(keyToMove, recordToMove);
        right->remove(keyToMove);

        // update separator key
        auto childPointerIndx = parentNode.getChildPointerIndex(right->getId());
        parentNode.keys[childPointerIndx - 1] = right->keys[0];

        memcpy(currentPage->pageData.get(), NodeSerializer<K>::serialize(*node).data(), PAGE_SIZE);
        memcpy(rightPage->pageData.get(), NodeSerializer<K>::serialize(*right).data(), PAGE_SIZE);
        memcpy(parentPage->pageData.get(), NodeSerializer<K>::serialize(parentNode).data(), PAGE_SIZE);

        currentPage.markDirty();
        rightPage.markDirty();
        parentPage.markDirty();
    } else {
        // if none of the siblings can donate, then perform merging
        // prefer left sibling if available
        if (left != nullptr) {
            // move all keys/records from current node to left sibling
            for (int i = 0; i < node->count; i++) {
                auto keyToMove = node->keys[i];
                auto recordToMove = node->records[i];
                left->add(keyToMove, recordToMove);
            }
            node->count = 0;

            // find the index i of currentNode pointer
            auto currentNodePointerIndx = parentNode.getChildPointerIndex(node->getId());

            // remove currentNode pointer from parent and key at i - 1
            parentNode.removeKey(currentNodePointerIndx - 1);
            parentNode.removeChildPointer(currentNodePointerIndx);
            left->next = node->next;

            // TODO: reclaim node's pageId and make it an available page
            bufferManager->removePage(node->id);
            memcpy(leftPage->pageData.get(), NodeSerializer<K>::serialize(*left).data(), PAGE_SIZE);
            leftPage.markDirty();
        } else {
            // move all keys/records from right sibling to current node
            for (int i = 0; i < right->count; i++) {
                auto keyToMove = right->keys[i];
                auto recordToMove = right->records[i];
                node->add(keyToMove, recordToMove);
            }
            right->count = 0;

            // find the index i of right sibling pointer
            auto rightSiblingPointerIndx = parentNode.getChildPointerIndex(right->getId());

            // remove right sibling pointer from parent and key at i - 1
            parentNode.removeKey(rightSiblingPointerIndx - 1);
            parentNode.removeChildPointer(rightSiblingPointerIndx);

            // TODO: reclaim right's pageId and make it an available page
            bufferManager->removePage(right->id);
            node->next = right->next;
            memcpy(currentPage->pageData.get(), NodeSerializer<K>::serialize(*node).data(), PAGE_SIZE);
            currentPage.markDirty();
        }

        --parentNode.count;

        if (parentNode.isRoot() && parentNode.count == 0) {
            // promote the only child to be new root, then remove parentNode
            rootId = parentNode.children[0];
            // TODO: reclaim parentNode's pageId and make it an available page
            bufferManager->removePage(parentNode.id);
            if (left != nullptr && rootId == left->id) {
                left->parentId = INVALID_PAGE_ID;
                memcpy(leftPage->pageData.get(), NodeSerializer<K>::serialize(*left).data(), PAGE_SIZE);
                leftPage.markDirty();
            } else {
                node->parentId = INVALID_PAGE_ID;
                memcpy(currentPage->pageData.get(), NodeSerializer<K>::serialize(*node).data(), PAGE_SIZE);\
                currentPage.markDirty();
            }
            memcpy(parentPage->pageData.get(), NodeSerializer<K>::serialize(parentNode).data(), PAGE_SIZE);
            parentPage.markDirty();
            indexHeader->setRootOffset(rootId.fileManagerPageId);
            persistHeaderPage(true);
            return;
        }

        memcpy(parentPage->pageData.get(), NodeSerializer<K>::serialize(parentNode).data(), PAGE_SIZE);
        parentPage.markDirty();

        if (!parentNode.isRoot() && parentNode.isUnderFlow()) {
            // reset guards to avoid deadlock
            currentPage = PageGuard{};
            leftPage = PageGuard{};
            rightPage = PageGuard{};
            handleUnderFlow(std::make_unique<InnerNode<K>>(parentNode), parentPage);
        }
    }
}

template<typename K>
void BTree<K>::handleUnderFlow(const std::unique_ptr<InnerNode<K>> &node, PageGuard &currentPage) {
    auto leftId = getLeftSibling(node);
    auto rightId = getRightSibling(node);
    auto parentPage = bufferManager->pinPage(node->parentId, EXCLUSIVE);
    std::span<const char> parentBytes(parentPage->pageData.get(), PAGE_SIZE);
    auto parentNode = NodeSerializer<K>::deserializeInner(parentBytes);

    std::unique_ptr<InnerNode<K>> left = nullptr;
    PageGuard leftPage;
    std::unique_ptr<InnerNode<K>> right = nullptr;
    PageGuard rightPage;

    if (leftId == INVALID_PAGE_ID) {
        left = nullptr;
    } else {
        leftPage = bufferManager->pinPage(leftId, EXCLUSIVE);
        std::span<const char> leftBytes(leftPage->pageData.get(), PAGE_SIZE);
        auto leftSibling = NodeSerializer<K>::deserializeInner(leftBytes);
        left = std::make_unique<InnerNode<K>>(leftSibling);
    }

    if (rightId == INVALID_PAGE_ID) {
        right = nullptr;
    } else {
        rightPage = bufferManager->pinPage(rightId, EXCLUSIVE);
        std::span<const char> rightBytes(rightPage->pageData.get(), PAGE_SIZE);
        auto rightSibling = NodeSerializer<K>::deserializeInner(rightBytes);
        right = std::make_unique<InnerNode<K>>(rightSibling);
    }

    assert(left != nullptr || right != nullptr);

    if (left != nullptr && left->canDonate()) {
        // donate right-most child pointer from left to front of node
        PageID childPtrMoved = left->children[left->count];
        left->removeChildPointer(left->count);
        node->addChild(childPtrMoved, 0);

        // Fix the parent id of current node's children
        auto childPage = bufferManager->pinPage(childPtrMoved, EXCLUSIVE);
        std::span<const char> bytes(childPage->pageData.get(), PAGE_SIZE);
        if (node->level > 1) {
            auto innerNode = NodeSerializer<K>::deserializeInner(bytes);
            innerNode.parentId = node->id;
            memcpy(childPage->pageData.get(), NodeSerializer<K>::serialize(innerNode).data(), PAGE_SIZE);
        } else {
            auto leafNode = NodeSerializer<K>::deserializeLeaf(bytes);
            leafNode.parentId = node->id;
            memcpy(childPage->pageData.get(), NodeSerializer<K>::serialize(leafNode).data(), PAGE_SIZE);
        }
        childPage.markDirty();

        // pull parent separator key down to node
        auto currentNodePointerIndx = parentNode.getChildPointerIndex(node->getId());
        K parentKeyToPullDown = parentNode.keys[currentNodePointerIndx - 1];
        node->addKey(parentKeyToPullDown);

        // push right-most key from left up to parent
        K leftKeyToPushUp = left->keys[left->count - 1];
        parentNode.keys[currentNodePointerIndx - 1] = leftKeyToPushUp;

        // increase node's count and decrease left's count
        ++node->count;
        --left->count;

        // persist the change
        memcpy(currentPage->pageData.get(), NodeSerializer<K>::serialize(*node).data(), PAGE_SIZE);
        memcpy(leftPage->pageData.get(), NodeSerializer<K>::serialize(*left).data(), PAGE_SIZE);
        memcpy(parentPage->pageData.get(), NodeSerializer<K>::serialize(parentNode).data(), PAGE_SIZE);

        currentPage.markDirty();
        leftPage.markDirty();
        parentPage.markDirty();
    } else if (right != nullptr && right->canDonate()) {
        // donate left-most child pointer from right to end of node
        PageID childPtrMoved = right->children[0];
        right->removeChildPointer(0);
        node->addChild(childPtrMoved, node->count + 1);

        // Fix the parent id of current node's children
        auto childPage = bufferManager->pinPage(childPtrMoved, EXCLUSIVE);
        std::span<const char> bytes(childPage->pageData.get(), PAGE_SIZE);
        if (node->level > 1) {
            auto innerNode = NodeSerializer<K>::deserializeInner(bytes);
            innerNode.parentId = node->id;
            memcpy(childPage->pageData.get(), NodeSerializer<K>::serialize(innerNode).data(), PAGE_SIZE);
        } else {
            auto leafNode = NodeSerializer<K>::deserializeLeaf(bytes);
            leafNode.parentId = node->id;
            memcpy(childPage->pageData.get(), NodeSerializer<K>::serialize(leafNode).data(), PAGE_SIZE);
        }
        childPage.markDirty();

        // pull parent separator key down to node
        auto currentNodePointerIndx = parentNode.getChildPointerIndex(node->getId());
        K parentKeyToPullDown = parentNode.keys[currentNodePointerIndx];
        node->addKey(parentKeyToPullDown);

        // push left-most key from right up to parent
        K rightKeyToPushUp = right->keys[0];
        parentNode.keys[currentNodePointerIndx] = rightKeyToPushUp;
        right->removeKey(0);

        // increase node's count and decrease right's count
        ++node->count;
        --right->count;

        // persist the change
        memcpy(currentPage->pageData.get(), NodeSerializer<K>::serialize(*node).data(), PAGE_SIZE);
        memcpy(rightPage->pageData.get(), NodeSerializer<K>::serialize(*right).data(), PAGE_SIZE);
        memcpy(parentPage->pageData.get(), NodeSerializer<K>::serialize(parentNode).data(), PAGE_SIZE);

        currentPage.markDirty();
        rightPage.markDirty();
        parentPage.markDirty();
    } else {
        // merge with sibling, left-oriented
        if (left != nullptr) {
            // find key to pull down from parent
            auto currentNodePointerIndx = parentNode.getChildPointerIndex(node->getId());
            K keyToPullFromParent = parentNode.keys[currentNodePointerIndx - 1];
            parentNode.removeKey(currentNodePointerIndx - 1);

            // merge current node into its left sibling
            left->addKey(keyToPullFromParent);
            ++left->count;

            for (int i = 0; i < node->count; i++) {
                left->addKey(node->keys[i]);
                left->addChild(node->children[i], left->count);
                ++left->count;
            }

            left->children[left->count] = node->children[node->count];

            for (int i = 0; i <= node->count; i++) {
                // Fix the parent id of current node's children
                auto childPage = bufferManager->pinPage(node->children[i], EXCLUSIVE);
                std::span<const char> bytes(childPage->pageData.get(), PAGE_SIZE);
                if (node->level > 1) {
                    auto innerNode = NodeSerializer<K>::deserializeInner(bytes);
                    innerNode.parentId = left->id;
                    memcpy(childPage->pageData.get(), NodeSerializer<K>::serialize(innerNode).data(), PAGE_SIZE);
                } else {
                    auto leafNode = NodeSerializer<K>::deserializeLeaf(bytes);
                    leafNode.parentId = left->id;
                    memcpy(childPage->pageData.get(), NodeSerializer<K>::serialize(leafNode).data(), PAGE_SIZE);
                }
                childPage.markDirty();
            }

            // delete parent current node child pointer
            parentNode.removeChildPointer(currentNodePointerIndx);

            // persist the change
            memcpy(leftPage->pageData.get(), NodeSerializer<K>::serialize(*left).data(), PAGE_SIZE);
            leftPage.markDirty();

            // TODO: reclaim node's pageId and make it an available page

        } else {
            // find key to pull down from parent
            auto currentNodePointerIndx = parentNode.getChildPointerIndex(node->getId());
            K keyToPullFromParent = parentNode.keys[currentNodePointerIndx];
            parentNode.removeKey(currentNodePointerIndx);

            // merge right node into its current node
            node->addKey(keyToPullFromParent);
            ++node->count;

            for (int i = 0; i < right->count; i++) {
                node->addKey(right->keys[i]);
                node->addChild(right->children[i], node->count);
                ++node->count;
            }

            node->children[node->count] = right->children[right->count];

            for (int i = 0; i <= right->count; i++) {
                // Fix the parent id of current node's children
                auto childPage = bufferManager->pinPage(right->children[i], EXCLUSIVE);
                std::span<const char> bytes(childPage->pageData.get(), PAGE_SIZE);
                if (node->level > 1) {
                    auto innerNode = NodeSerializer<K>::deserializeInner(bytes);
                    innerNode.parentId = node->id;
                    memcpy(childPage->pageData.get(), NodeSerializer<K>::serialize(innerNode).data(), PAGE_SIZE);
                } else {
                    auto leafNode = NodeSerializer<K>::deserializeLeaf(bytes);
                    leafNode.parentId = node->id;
                    memcpy(childPage->pageData.get(), NodeSerializer<K>::serialize(leafNode).data(), PAGE_SIZE);
                }
                childPage.markDirty();
            }

            // delete parent right node child pointer
            parentNode.removeChildPointer(currentNodePointerIndx + 1);

            // persist the change
            memcpy(currentPage->pageData.get(), NodeSerializer<K>::serialize(*node).data(), PAGE_SIZE);
            currentPage.markDirty();

            // TODO: reclaim right node's pageId and make it an available page

        }

        --parentNode.count;

        if (parentNode.isRoot() && parentNode.count == 0) {
            // promote the only child to be new root, then remove parentNode
            rootId = parentNode.children[0];

            // TODO: reclaim parentNode's pageId and make it an available page
            bufferManager->removePage(parentNode.id);
            if (left != nullptr && rootId == left->id) {
                left->parentId = INVALID_PAGE_ID;
                memcpy(leftPage->pageData.get(), NodeSerializer<K>::serialize(*left).data(), PAGE_SIZE);
            } else {
                node->parentId = INVALID_PAGE_ID;
                memcpy(currentPage->pageData.get(), NodeSerializer<K>::serialize(*node).data(), PAGE_SIZE);
            }
            indexHeader->setRootOffset(rootId.fileManagerPageId);
            persistHeaderPage(true);
            return;
        }

        memcpy(parentPage->pageData.get(), NodeSerializer<K>::serialize(parentNode).data(), PAGE_SIZE);
        parentPage.markDirty();

        if (!parentNode.isRoot() && parentNode.isUnderFlow()) {
            // reset guards to avoid deadlock
            currentPage = PageGuard{};
            leftPage = PageGuard{};
            rightPage = PageGuard{};
            handleUnderFlow(std::make_unique<InnerNode<K>>(parentNode), parentPage);
        }
    }
}

template<typename K>
std::unique_ptr<Tuple> BTree<K>::get(K key) {
    auto leafNode = findLeafNode(key);

    auto record = leafNode->getRecord(key);

    if (record == INVALID_RECORD) {
        return nullptr;
    }

    auto page = bufferManager->pinPage(record.pageId, SHARED);
    auto tuple = page->getTuple(record.slotIndex);
    return tuple;
}

template<typename K>
bool BTree<K>::update(K key, std::unique_ptr<Tuple> newValue) {
    if (newValue->getSize() > Page::MAX_SLOT_SIZE) {
        std::cerr << "New entry is too large!" << '\n';
        return false;
    }
    auto leafNode = findLeafNode(key);

    auto record = leafNode->getRecord(key);

    if (record == INVALID_RECORD) {
        std::cerr << "key not found" << std::endl;
        return false;
    }

    auto originalPage = bufferManager->pinPage(record.pageId, EXCLUSIVE);
    originalPage->deleteTuple(record.slotIndex);

    size_t newSlotIndx = originalPage->addTuple(newValue->clone(), nullptr);
    auto originalPageId = record.pageId;
    auto newPageId = originalPageId;
    PageGuard newPage; // avoid page unpin
    if (newSlotIndx == INVALID_VALUE) {
        newPageId = bufferManager->getAvailablePageId(dataFileId);
        newPage = bufferManager->pinPage(newPageId, EXCLUSIVE);
        newSlotIndx = newPage->addTuple(newValue->clone(), nullptr);
    }

    if (newSlotIndx == INVALID_VALUE) {
        return false;
    }
    if (!leafNode->update(key, Record{.pageId = newPageId, .slotIndex = newSlotIndx})) {
        return false;
    }

    auto currentIndexPage = bufferManager->pinPage(leafNode->id, EXCLUSIVE);
    memcpy(currentIndexPage->pageData.get(), NodeSerializer<K>::serialize(*leafNode).data(), PAGE_SIZE);
    bufferManager->flushPage(leafNode->id);
    bufferManager->flushPage(newPageId);
    if (newPageId != originalPageId) {
        bufferManager->flushPage(originalPageId);
    }
    return true;
}

template<typename K>
std::unique_ptr<LeafNode<K>> BTree<K>::findLeafNode(K key) {
    auto currentNodeId = rootId;
    std::unique_ptr<Node> currentNode;

    while (true) {
        auto page = bufferManager->pinPage(currentNodeId, SHARED);
        std::span<const char> bytes(page->pageData.get(), PAGE_SIZE);

        auto isLeaf = NodeSerializer<K>::isLeaf(bytes);

        if (isLeaf) {
            auto leafNode = NodeSerializer<K>::deserializeLeaf(bytes);
            currentNode = std::make_unique<LeafNode<K> >(leafNode);
            break;
        }

        auto innerNode = NodeSerializer<K>::deserializeInner(bytes);
        currentNode = std::make_unique<InnerNode<K> >(innerNode);

        std::unique_ptr<InnerNode<K>> castedNode(static_cast<InnerNode<K>*>(currentNode.release()));
        int keyIndex = castedNode->getKeyIndex(key);

        PageID childId = castedNode->children[keyIndex];

        currentNodeId = childId;
    }

    // current node is leaf
    std::unique_ptr<LeafNode<K>> leafNode(static_cast<LeafNode<K>*>(currentNode.release()));
    return leafNode;
}

template<typename K>
std::vector<std::unique_ptr<Tuple> > getAll(K from, K to) {
    throw std::logic_error("Method not implemented");
}

template<typename K>
void BTree<K>::splitInnerNode(InnerNode<K> *childNode, InnerNode<K> *parentNode) {
    // Find median key
    auto midIndex = InnerNode<K>::kCapacity / 2;
    auto midKey = childNode->keys[midIndex];

    // Split into sibling node
    childNode->setCount(midIndex);

    auto newNodeId = bufferManager->getAvailablePageId(indexFileId);

    InnerNode<K> newNode;
    newNode.id = newNodeId;

    newNode.children[0] = childNode->children[midIndex + 1];
    newNode.level = childNode->level;

    for (int i = midIndex + 1; i < InnerNode<K>::kCapacity; i++) {
        newNode.keys[newNode.count] = childNode->keys[i];
        newNode.children[newNode.count + 1] = childNode->children[i + 1];
        newNode.incrementCount();
    }

    // re-organize children's parent pointers
    for (int i = 0; i <= newNode.count; i++) {
        auto childPage = bufferManager->pinPage(newNode.children[i], EXCLUSIVE);
        std::span<const char> childBytes(childPage->pageData.get(), PAGE_SIZE);
        auto isChildLeaf = NodeSerializer<K>::isLeaf(childBytes);
        PageID childId;
        if (isChildLeaf) {
            auto leaf = NodeSerializer<K>::deserializeLeaf(childBytes);
            childId = leaf.id;
            leaf.parentId = newNodeId;
            memcpy(childPage->pageData.get(), NodeSerializer<K>::serialize(leaf).data(), PAGE_SIZE);
        } else {
            auto inner = NodeSerializer<K>::deserializeInner(childBytes);
            childId = inner.id;
            inner.parentId = newNodeId;
            memcpy(childPage->pageData.get(), NodeSerializer<K>::serialize(inner).data(), PAGE_SIZE);
        }

        bufferManager->flushPage(childId);
    }

    // bubble to split key and child to parent node
    // Because we do preemptive splitting, parent node will always have capacity
    auto keyIndex = parentNode->addKey(midKey);
    parentNode->addChild(newNodeId, keyIndex + 1);
    parentNode->incrementCount();

    // Make sure new node points to parent
    newNode.parentId = parentNode->getId();

    // flush change to new pages
    auto newNodePage = bufferManager->pinPage(newNodeId, SHARED);
    memcpy(newNodePage->pageData.get(), NodeSerializer<K>::serialize(newNode).data(), PAGE_SIZE);

    auto nodePage = bufferManager->pinPage(childNode->id, SHARED);
    memcpy(nodePage->pageData.get(), NodeSerializer<K>::serialize(*childNode).data(), PAGE_SIZE);

    auto newParentNodePage = bufferManager->pinPage(parentNode->getId(), SHARED);
    memcpy(newParentNodePage->pageData.get(), NodeSerializer<K>::serialize(*parentNode).data(), PAGE_SIZE);

    bufferManager->flushPage(newNodeId);
    bufferManager->flushPage(childNode->id);
    bufferManager->flushPage(parentNode->getId());
}

template<typename K>
void BTree<K>::splitInnerNode(InnerNode<K> *node) {
    // Find median key
    auto midIndex = InnerNode<K>::kCapacity / 2;
    auto midKey = node->keys[midIndex];

    // Split into sibling node
    node->setCount(midIndex);

    auto newNodeId = bufferManager->getAvailablePageId(indexFileId);

    InnerNode<K> newNode;
    newNode.id = newNodeId;
    newNode.level = node->level;

    newNode.children[0] = node->children[midIndex + 1];

    for (int i = midIndex + 1; i < InnerNode<K>::kCapacity; i++) {
        newNode.keys[newNode.count] = node->keys[i];
        newNode.children[newNode.count + 1] = node->children[i + 1];
        newNode.incrementCount();
    }

    // re-organize children's parent pointers
    for (int i = 0; i <= newNode.count; i++) {
        auto childPage = bufferManager->pinPage(newNode.children[i], EXCLUSIVE);
        std::span<const char> childBytes(childPage->pageData.get(), PAGE_SIZE);
        auto isChildLeaf = NodeSerializer<K>::isLeaf(childBytes);
        PageID childId;
        if (isChildLeaf) {
            auto leaf = NodeSerializer<K>::deserializeLeaf(childBytes);
            childId = leaf.id;
            leaf.parentId = newNodeId;
            memcpy(childPage->pageData.get(), NodeSerializer<K>::serialize(leaf).data(), PAGE_SIZE);
        } else {
            auto inner = NodeSerializer<K>::deserializeInner(childBytes);
            childId = inner.id;
            inner.parentId = newNodeId;
            memcpy(childPage->pageData.get(), NodeSerializer<K>::serialize(inner).data(), PAGE_SIZE);
        }

        bufferManager->flushPage(childId);
    }

    // create new parent node
    auto newParentNodeId = bufferManager->getAvailablePageId(indexFileId);

    InnerNode<K> newParentNode;
    newParentNode.id = newParentNodeId;
    newParentNode.keys[0] = midKey;
    newParentNode.children[0] = node->id;
    newParentNode.children[1] = newNodeId;
    newParentNode.setCount(1);
    newParentNode.level = node->level + 1;

    // Make sure new node points to parent
    newNode.parentId = newParentNodeId;
    node->parentId = newParentNodeId;

    // flush change to new pages
    auto newNodePage = bufferManager->pinPage(newNodeId, SHARED);
    memcpy(newNodePage->pageData.get(), NodeSerializer<K>::serialize(newNode).data(), PAGE_SIZE);

    auto nodePage = bufferManager->pinPage(node->id, SHARED);
    memcpy(nodePage->pageData.get(), NodeSerializer<K>::serialize(*node).data(), PAGE_SIZE);

    auto newParentNodePage = bufferManager->pinPage(newParentNodeId, SHARED);
    memcpy(newParentNodePage->pageData.get(), NodeSerializer<K>::serialize(newParentNode).data(), PAGE_SIZE);

    bufferManager->flushPage(newNodeId);
    bufferManager->flushPage(node->id);
    bufferManager->flushPage(newParentNodeId);
}

template<typename K>
void BTree<K>::splitLeafNode(LeafNode<K> *childNode, InnerNode<K> *parentNode) {
    // Find median key
    auto midIndex = LeafNode<K>::kCapacity / 2;
    auto midKey = childNode->keys[midIndex];

    // Split into sibling node
    childNode->count = midIndex;

    auto newNodeId = bufferManager->getAvailablePageId(indexFileId);

    LeafNode<K> newNode;
    newNode.id = newNodeId;
    newNode.next = childNode->next;
    childNode->next = newNodeId;

    int index = 0;
    for (int i = midIndex; i < LeafNode<K>::kCapacity; i++) {
        newNode.keys[index] = childNode->keys[i];
        newNode.records[index] = childNode->records[i];
        newNode.incrementCount();
        index++;
    }

    // bubble to split key and child to parent node
    // Because we do preemptive splitting, parent node will always have capacity
    auto keyIndex = parentNode->addKey(midKey);
    parentNode->addChild(newNodeId, keyIndex + 1);
    parentNode->incrementCount();

    // Make sure new node points to parent
    newNode.parentId = parentNode->id;
    // flush change to new pages
    auto newNodePage = bufferManager->pinPage(newNodeId, SHARED);
    memcpy(newNodePage->pageData.get(), NodeSerializer<K>::serialize(newNode).data(), PAGE_SIZE);

    auto nodePage = bufferManager->pinPage(childNode->id, SHARED);
    memcpy(nodePage->pageData.get(), NodeSerializer<K>::serialize(*childNode).data(), PAGE_SIZE);

    auto newParentNodePage = bufferManager->pinPage(parentNode->id, SHARED);
    memcpy(newParentNodePage->pageData.get(), NodeSerializer<K>::serialize(*parentNode).data(), PAGE_SIZE);

    bufferManager->flushPage(newNodeId);
    bufferManager->flushPage(childNode->id);
    bufferManager->flushPage(parentNode->id);
}

template<typename K>
void BTree<K>::splitLeafNode(LeafNode<K> *node) {
    // Find median key
    auto midIndex = LeafNode<K>::kCapacity / 2;
    auto midKey = node->keys[midIndex];

    // Split into sibling node
    node->count = midIndex;

    auto newNodeId = bufferManager->getAvailablePageId(indexFileId);

    LeafNode<K> newNode;
    newNode.id = newNodeId;
    node->next = newNodeId;

    for (int i = midIndex; i < LeafNode<K>::kCapacity; i++) {
        newNode.keys[newNode.count] = node->keys[i];
        newNode.records[newNode.count] = node->records[i];
        newNode.incrementCount();
    }

    // create new parent node
    auto newParentNodeId = bufferManager->getAvailablePageId(indexFileId);

    InnerNode<K> newParentNode;
    newParentNode.id = newParentNodeId;
    newParentNode.keys[0] = midKey;
    newParentNode.children[0] = node->id;
    newParentNode.children[1] = newNodeId;
    newParentNode.setCount(1);
    newParentNode.level = node->level + 1;

    // Make sure new node points to parent
    newNode.parentId = newParentNodeId;
    node->parentId = newParentNodeId;

    // flush change to new pages
    auto newNodePage = bufferManager->pinPage(newNodeId, SHARED);
    memcpy(newNodePage->pageData.get(), NodeSerializer<K>::serialize(newNode).data(), PAGE_SIZE);

    auto nodePage = bufferManager->pinPage(node->id, SHARED);
    memcpy(nodePage->pageData.get(), NodeSerializer<K>::serialize(*node).data(), PAGE_SIZE);

    auto newParentNodePage = bufferManager->pinPage(newParentNodeId, SHARED);
    memcpy(newParentNodePage->pageData.get(), NodeSerializer<K>::serialize(newParentNode).data(), PAGE_SIZE);

    bufferManager->flushPage(newNodeId);
    bufferManager->flushPage(node->id);
    bufferManager->flushPage(newParentNodeId);
}

template<class K>
PageID BTree<K>::getLeftSibling(const Node &node) {
    if (node.isRoot()) {
        return INVALID_PAGE_ID;
    }

    PageID parentId = node.parentId;
    auto parentPage = bufferManager->pinPage(parentId, SHARED);

    std::span<const char> parentBytes(parentPage->pageData.get(), PAGE_SIZE);
    auto parentNode = NodeSerializer<K>::deserializeInner(parentBytes);

    auto childPointerIndex = parentNode.getChildPointerIndex(node.id);
    if (childPointerIndex <= 0) {
        return INVALID_PAGE_ID;
    }

    return parentNode.children[childPointerIndex - 1];
}

template<class K>
PageID BTree<K>::getRightSibling(const Node &node) {
    if (node.isRoot()) {
        return INVALID_PAGE_ID;
    }

    PageID parentId = node.parentId;
    auto parentPage = bufferManager->pinPage(parentId, SHARED);

    std::span<const char> parentBytes(parentPage->pageData.get(), PAGE_SIZE);
    auto parentNode = NodeSerializer<K>::deserializeInner(parentBytes);

    auto childPointerIndex = parentNode.getChildPointerIndex(node.id);
    if (childPointerIndex < 0 || childPointerIndex == parentNode.count) {
        return INVALID_PAGE_ID;
    }

    return parentNode.children[childPointerIndex + 1];
}

template <class K>
BTree<K>::~BTree() {
    bufferManager->flushAllPages();
}
