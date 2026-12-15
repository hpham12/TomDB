#include "query/query_processor.h"

#include <gtest/gtest.h>

#include "gmock/gmock-matchers.h"

TEST(QueryProcessorTest, ParseSelectQueryWithoutDisplay) {
    std::shared_ptr<Metadata> metadata = std::make_shared<Metadata>();

    auto op = QueryProcessor::parse(
        "SELECT name, age FROM users WHERE id = 1",
        metadata,
        false
    );

    auto *selectOp = static_cast<SelectOperator*>(op.get());

    ASSERT_EQ(selectOp->collection, "users");
    ASSERT_TRUE(selectOp->fieldNames.contains("name"));
    ASSERT_TRUE(selectOp->fieldNames.contains("age"));

    // Select all
    op = QueryProcessor::parse(
        "SELECT * FROM users WHERE id = 1",
        metadata,
        false
    );

    selectOp = static_cast<SelectOperator*>(op.get());

    ASSERT_EQ(selectOp->collection, "users");
    ASSERT_TRUE(selectOp->selectAll);
}

TEST(QueryProcessorTest, ParseSelectQueryWithDisplay) {
    std::shared_ptr<Metadata> metadata = std::make_shared<Metadata>();

    auto op = QueryProcessor::parse(
        "SELECT name, age FROM users WHERE id = 1",
        metadata,
        false
    );

    ASSERT_NO_THROW(static_cast<PrintOperator*>(op.get()));
}

TEST(QueryProcessorTest, ParseInsertQuery) {
    std::shared_ptr<Metadata> metadata;

    auto op = QueryProcessor::parse(
        R"(INSERT INTO users VALUE {"id": 1, "name": "Tom"})",
        metadata,
        false
    );

    auto *insertOp = static_cast<InsertOperator*>(op.get());
    ASSERT_NE(insertOp, nullptr);
    ASSERT_EQ(insertOp->collection, "users");
    ASSERT_EQ(insertOp->keyToInsert, 1u);
    ASSERT_NE(insertOp->tupleToInsert, nullptr);
    ASSERT_EQ(insertOp->tupleToInsert->getFieldCount(), 2u);
    auto name = insertOp->tupleToInsert->getField(1);
    ASSERT_EQ(name->name, "name");
    ASSERT_EQ(name->type, STRING);
    ASSERT_STREQ(name->value.get(), "Tom");
}

TEST(QueryProcessorTest, ParseCreateCollection) {
    std::shared_ptr<Metadata> metadata;

    auto op = QueryProcessor::parse("CREATE COLLECTION users", metadata, false);

    auto *createOp = dynamic_cast<CreateCollectionOperator*>(op.get());
    ASSERT_NE(createOp, nullptr);
    ASSERT_EQ(createOp->collection, "users");
}

TEST(QueryProcessorTest, ParseDropCollection) {
    std::shared_ptr<Metadata> metadata;

    auto op = QueryProcessor::parse("REMOVE COLLECTION users", metadata, false);

    auto *dropOp = dynamic_cast<DropCollectionOperator*>(op.get());
    ASSERT_NE(dropOp, nullptr);
    ASSERT_EQ(dropOp->collection, "users");
}

TEST(QueryProcessorTest, ParseUpdateQuery) {
    std::shared_ptr<Metadata> metadata;

    auto op = QueryProcessor::parse(
        R"(UPDATE users SET {"id": 10, "name": "Tom", "money": 123.123} WHERE id = 1)",
        metadata,
        false
    );

    auto *updateOp = dynamic_cast<UpdateOperator*>(op.get());
    ASSERT_NE(updateOp, nullptr);
    ASSERT_EQ(updateOp->collection, "users");
    ASSERT_EQ(updateOp->key, 1);

    auto &newTuple = updateOp->newTuple;

    EXPECT_NE(newTuple, nullptr);
    EXPECT_EQ(newTuple->getFieldCount(), 3);

    auto field0 = newTuple->getFieldByName("id");
    EXPECT_EQ(field0->type, FieldType::INTEGER);
    EXPECT_EQ(field0->size, sizeof(int));
    EXPECT_EQ(*reinterpret_cast<int*>(field0->value.get()), 1);

    auto field1 = newTuple->getFieldByName("name");
    EXPECT_EQ(field1->type, FieldType::STRING);
    EXPECT_EQ(field1->size, 3);
    EXPECT_STREQ(field1->value.get(), "Tom");

    auto field2 = newTuple->getFieldByName("money");
    EXPECT_EQ(field2->type, FieldType::FLOAT);
    EXPECT_EQ(field2->size, sizeof(float));
    EXPECT_FLOAT_EQ(*reinterpret_cast<float*>(field2->value.get()), 123.123);
}

TEST(QueryProcessorTest, ParseUpdateQueryWithInvalidId) {
    std::shared_ptr<Metadata> metadata;

    ASSERT_THROW(QueryProcessor::parse(
        R"(UPDATE users SET {"id": 10, "name": "Tom", "money": 123.123} WHERE id = "lol")",
        metadata,
        false
    ), std::invalid_argument);
}

TEST(QueryProcessorTest, ParseDeleteQuery) {
    std::shared_ptr<Metadata> metadata;

    auto op = QueryProcessor::parse("DELETE FROM users WHERE id = 4294967296;", metadata, false);

    auto *deleteOp = dynamic_cast<DeleteOperator*>(op.get());
    ASSERT_NE(deleteOp, nullptr);
    EXPECT_EQ(deleteOp->collection, "users");
    EXPECT_EQ(deleteOp->key, 4294967296ULL);
}

TEST(QueryProcessorTest, ParseDeleteQueryWithInvalidId) {
    std::shared_ptr<Metadata> metadata;

    EXPECT_THROW(QueryProcessor::parse(
        R"(DELETE FROM users WHERE id = "lol")", metadata, false), std::invalid_argument);
    EXPECT_THROW(QueryProcessor::parse(
        "DELETE FROM users WHERE id = 18446744073709551616", metadata, false), std::invalid_argument);
}

TEST(QueryProcessorTest, ParseDeleteQueryWithoutWhere) {
    std::shared_ptr<Metadata> metadata;

    EXPECT_THROW(QueryProcessor::parse("DELETE FROM users", metadata, false), std::invalid_argument);
}

TEST(QueryProcessorTest, Execute) {
    std::shared_ptr<Metadata> metadata = std::make_shared<Metadata>();
    metadata->addCollection("collection");
    std::unique_ptr<Tuple> tuple = std::make_unique<Tuple>();

    tuple->addField(std::make_unique<Field>(123123123, "f0"));
    tuple->addField(std::make_unique<Field>((float) 123.123, "f1"));
    tuple->addField(std::make_unique<Field>("Hello World", "f2"));

    std::unique_ptr<Operator> op = std::make_unique<UpdateOperator>("collection", metadata, 1, tuple->clone());

    QueryProcessor queryProcessor;
    ASSERT_NO_THROW(queryProcessor.execute(op));
}

TEST(QueryProcessorTest, ProcessQuery) {
    std::shared_ptr<Metadata> metadata = std::make_shared<Metadata>();
    metadata->addCollection("collection1");

    QueryProcessor queryProcessor;
    ASSERT_NO_THROW(queryProcessor.processQuery(
        "SELECT * FROM users WHERE id = 1",
        metadata,
        false
    ));
}
