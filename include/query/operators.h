//
// Created by Hieu Pham on 11/13/26.
//

#ifndef TOMDB_OPERATORS_H
#define TOMDB_OPERATORS_H
#include <utility>
#include <vector>

#include "metadata.h"
#include "index/b_tree.h"
#include "records/tuple.h"

class Operator {
public:
    virtual ~Operator() = default;

    /** Initialize the operator */
    virtual void open() = 0;

    /** Progress to next tuple */
    virtual bool next() = 0;

    /** Get output */
    virtual std::unique_ptr<Tuple> getOutput() = 0;

    /** Clean up resources */
    virtual void close() = 0;
};

class SelectOperator : public Operator {
    Key lookupKey;
    std::unique_ptr<Tuple> currentOutput;
    std::shared_ptr<BTree<Key> > index;
    std::string collection;
    std::unordered_set<std::string> fieldNames;
    std::shared_ptr<Metadata> metadata;
    bool hasNext = true;
    bool selectAll;
    std::string rootPath;

    FRIEND_TEST(SelectOperatorTest, TestE2ELifeCycle);
    FRIEND_TEST(QueryProcessorTest, ParseSelectQueryWithoutDisplay);
    FRIEND_TEST(PrintOperatorTest, TestGetOutput);

public:
    void open() override;

    bool next() override;

    std::unique_ptr<Tuple> getOutput() override;

    void close() override;

    SelectOperator(Key lookupKey, std::string collection,
                   std::unordered_set<std::string> fieldNames, bool selectAll,
                   const std::shared_ptr<Metadata> &metadata,
                   const std::string &rootPath = DEFAULT_ROOT_PATH
    ) : lookupKey(lookupKey), collection(std::move(collection)), fieldNames(std::move(fieldNames)), selectAll(selectAll),
        metadata(metadata), rootPath(rootPath) {
    }

    bool isIndexValid() const {
        return index != nullptr;
    }

    ~SelectOperator() override = default;
};

class PrintOperator : public Operator {
    std::unique_ptr<Operator> input;

public:
    void open() override;

    bool next() override;

    std::unique_ptr<Tuple> getOutput() override;

    void close() override;

    explicit PrintOperator(std::unique_ptr<Operator> input) : input(std::move(input)) {
    }

    ~PrintOperator() override = default;
};

class InsertOperator : public Operator {
    std::unique_ptr<Tuple> tupleToInsert;
    Key keyToInsert;
    std::string collection;
    std::shared_ptr<BTree<Key> > index;
    bool inserted = false;
    std::shared_ptr<Metadata> metadata;

    FRIEND_TEST(QueryProcessorTest, ParseInsertQuery);

public:
    void open() override;

    bool next() override;

    std::unique_ptr<Tuple> getOutput() override;

    void close() override;

    InsertOperator(std::unique_ptr<Tuple> tupleToInsert,
                   Key key, std::string collection,
                   const std::shared_ptr<Metadata> &metadata)
        : tupleToInsert(std::move(tupleToInsert)), keyToInsert(key),
          collection(std::move(collection)), metadata(metadata) {
    }

    [[nodiscard]] bool isIndexValid() const {
        return index != nullptr;
    }

    ~InsertOperator() override = default;
};

class CreateCollectionOperator : public Operator {
    std::string collection;
    std::shared_ptr<Metadata> metadata;
    std::string rootPath;

    FRIEND_TEST(QueryProcessorTest, ParseCreateCollection);

public:
    void open() override;

    bool next() override;

    std::unique_ptr<Tuple> getOutput() override;

    void close() override;

    CreateCollectionOperator(std::string collection,
                             const std::shared_ptr<Metadata> &metadata,
                             const std::string &rootPath = DEFAULT_ROOT_PATH)
        : collection(std::move(collection)), metadata(metadata), rootPath(rootPath) {
    }

    ~CreateCollectionOperator() override = default;
};

class DropCollectionOperator : public Operator {
    std::string collection;
    std::shared_ptr<Metadata> metadata;
    std::string rootPath;

    FRIEND_TEST(QueryProcessorTest, ParseDropCollection);

public:
    void open() override;

    bool next() override;

    std::unique_ptr<Tuple> getOutput() override;

    void close() override;

    DropCollectionOperator(std::string collection,
                           const std::shared_ptr<Metadata> &metadata,
                           const std::string &rootPath = DEFAULT_ROOT_PATH)
        : collection(std::move(collection)), metadata(metadata), rootPath(rootPath) {
    };

    ~DropCollectionOperator() override = default;
};

class UpdateOperator : public Operator {
    std::string collection;
    std::shared_ptr<Metadata> metadata;
    Key key;
    bool updated = false;
    std::unique_ptr<Tuple> newTuple = nullptr;
    std::shared_ptr<BTree<Key> > index;

    FRIEND_TEST(QueryProcessorTest, ParseUpdateQuery);
    FRIEND_TEST(UpdateOperatorTest, TestE2ELifeCycle);

public:
    void open() override;

    bool next() override;

    std::unique_ptr<Tuple> getOutput() override;

    void close() override;

    UpdateOperator(std::string collection,
                   const std::shared_ptr<Metadata> &metadata,
                   const Key key, std::unique_ptr<Tuple> &&newTuple)
        : collection(std::move(collection)), metadata(metadata), key(key), newTuple(std::move(newTuple)) {
    }

    ~UpdateOperator() override = default;

    [[nodiscard]] bool isIndexValid() const {
        return index != nullptr;
    }
};

class DeleteOperator : public Operator {
    std::string collection;
    std::shared_ptr<Metadata> metadata;
    Key key;
    bool deleted = false;
    std::shared_ptr<BTree<Key>> index;

    FRIEND_TEST(QueryProcessorTest, ParseDeleteQuery);

public:
    void open() override;
    bool next() override;
    std::unique_ptr<Tuple> getOutput() override;
    void close() override;

    DeleteOperator(std::string collection,
        const std::shared_ptr<Metadata> &metadata,
        const Key key
    ): collection(std::move(collection)), metadata(metadata), key(key) {}

    ~DeleteOperator() override = default;

    [[nodiscard]] bool isIndexValid() const {
        return index != nullptr;
    }
};

#endif //TOMDB_OPERATORS_H
