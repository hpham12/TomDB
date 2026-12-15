//
// Created by Hieu Pham on 11/16/26.
//

#include "query/operators.h"

#include "../test_utils.h"

#include <filesystem>
#include <gtest/gtest.h>

class OperatorTest : public testing::Test {
protected:
    std::filesystem::path rootPath;
    std::shared_ptr<Metadata> metadata;

    void SetUp() override {
        const auto* test = testing::UnitTest::GetInstance()->current_test_info();
        const auto testName = std::string(test->test_suite_name()) + "_" + test->name();
        const auto directory = std::filesystem::temp_directory_path() / (testName + "_" + generateRandomFileName());
        ASSERT_TRUE(std::filesystem::create_directory(directory));
        rootPath = directory;
        metadata = std::make_shared<Metadata>(rootPath.string() + "/");
    }

    void TearDown() override {
        metadata.reset();
        if (!rootPath.empty()) {
            std::error_code error;
            std::filesystem::remove_all(rootPath, error);
            EXPECT_FALSE(error) << error.message();
        }
    }
};

using InsertOperatorTest = OperatorTest;
using SelectOperatorTest = OperatorTest;
using CreateCollectionOperatorTest = OperatorTest;
using DropCollectionOperatorTest = OperatorTest;
using PrintOperatorTest = OperatorTest;
using UpdateOperatorTest = OperatorTest;
using DeleteOperatorTest = OperatorTest;

TEST_F(InsertOperatorTest, TestOpenWithInvalidCollection) {
    InsertOperator op{nullptr, 2, "invalidCollection", metadata};

    op.open();
    EXPECT_FALSE(op.isIndexValid());
    EXPECT_FALSE(op.next());
    EXPECT_EQ(op.getOutput(), nullptr);
    ASSERT_NO_THROW(op.close());
}

TEST_F(InsertOperatorTest, TestE2ELifeCycle) {
    const std::string collection = "collection1";
    ASSERT_TRUE(metadata->addCollection(collection));
    auto index = metadata->getIndex(collection);
    ASSERT_NE(index, nullptr);

    std::unique_ptr<Tuple> tuple = std::make_unique<Tuple>();

    tuple->addField(std::make_unique<Field>(123123123, "name"));
    tuple->addField(std::make_unique<Field>((float) 123.123, "name"));
    tuple->addField(std::make_unique<Field>("Hello World", "Hello World"));

    InsertOperator op{tuple->clone(), 1, collection, metadata};
    op.open();
    ASSERT_TRUE(op.isIndexValid());
    ASSERT_TRUE(op.next());
    EXPECT_EQ(op.getOutput(), nullptr);
    EXPECT_FALSE(op.next());
    ASSERT_NO_THROW(op.close());

    auto inserted = index->get(1);
    ASSERT_NE(inserted, nullptr);
    EXPECT_EQ(inserted->serialize(), tuple->serialize());
}

TEST_F(SelectOperatorTest, TestOpenWithInvalidCollection) {
    SelectOperator op{1, "invalidCollection", {}, false, metadata};

    op.open();
    EXPECT_FALSE(op.isIndexValid());
    EXPECT_FALSE(op.next());
    EXPECT_EQ(op.getOutput(), nullptr);
    ASSERT_NO_THROW(op.close());
}

TEST_F(SelectOperatorTest, TestE2ELifeCycle) {
    const std::string collection = "collection2";
    ASSERT_TRUE(metadata->addCollection(collection));
    auto index = metadata->getIndex(collection);
    ASSERT_NE(index, nullptr);

    std::unique_ptr<Tuple> tuple = std::make_unique<Tuple>();

    tuple->addField(std::make_unique<Field>(123123123, "name1"));
    tuple->addField(std::make_unique<Field>((float) 123.123, "name2"));
    tuple->addField(std::make_unique<Field>("Hello World", "name3"));
    ASSERT_TRUE(index->insert(1, std::move(tuple)));

    SelectOperator op{1, collection, {"name1", "name2", "name3"}, false, metadata};
    op.open();
    ASSERT_TRUE(op.isIndexValid());
    ASSERT_TRUE(op.next());
    auto output = op.getOutput();
    ASSERT_NE(output, nullptr);
    ASSERT_EQ(output->getFieldCount(), 3u);

    auto field1 = output->getField(0);
    EXPECT_EQ(field1->name, "name1");
    EXPECT_EQ(field1->type, FieldType::INTEGER);
    EXPECT_EQ(field1->size, sizeof(int));
    EXPECT_EQ(*reinterpret_cast<int*>(field1->value.get()), 123123123);

    auto field2 = output->getField(1);
    EXPECT_EQ(field2->name, "name2");
    EXPECT_EQ(field2->type, FieldType::FLOAT);
    EXPECT_EQ(field2->size, sizeof(float));
    EXPECT_FLOAT_EQ(*reinterpret_cast<float*>(field2->value.get()), 123.123);

    auto field3 = output->getField(2);
    EXPECT_EQ(field3->name, "name3");
    EXPECT_EQ(field3->type, FieldType::STRING);
    EXPECT_EQ(field3->size, 11);
    EXPECT_STREQ(field3->value.get(), "Hello World");

    EXPECT_FALSE(op.next());
    ASSERT_NO_THROW(op.close());
}

TEST_F(CreateCollectionOperatorTest, TestE2ELifeCycleWithExistingCollection) {
    const std::string collection = "collection3";
    ASSERT_TRUE(metadata->addCollection(collection));

    CreateCollectionOperator op{collection, metadata, rootPath.string() + "/"};
    ASSERT_NO_THROW(op.open());
    EXPECT_FALSE(op.next());
    EXPECT_EQ(op.getOutput(), nullptr);
    ASSERT_NO_THROW(op.close());
    EXPECT_TRUE(metadata->containsCollection(collection));
}

TEST_F(CreateCollectionOperatorTest, TestE2ELifeCycleWithNonExistingCollection) {
    const std::string collection = "new_collection";
    const auto indexPath = rootPath / (collection + "_tomdb.idx");
    const auto dataPath = rootPath / (collection + "_tomdb.dat");
    ASSERT_FALSE(std::filesystem::exists(indexPath));
    ASSERT_FALSE(std::filesystem::exists(dataPath));

    CreateCollectionOperator op{collection, metadata, rootPath.string() + "/"};
    ASSERT_NO_THROW(op.open());
    ASSERT_TRUE(op.next());
    EXPECT_EQ(op.getOutput(), nullptr);
    EXPECT_FALSE(op.next());
    ASSERT_NO_THROW(op.close());

    EXPECT_TRUE(metadata->containsCollection(collection));
    EXPECT_TRUE(std::filesystem::exists(indexPath));
    EXPECT_TRUE(std::filesystem::exists(dataPath));
}

TEST_F(DropCollectionOperatorTest, TestE2ELifeCycleWithNonExistingCollection) {
    DropCollectionOperator op{"collection4", metadata, rootPath.string() + "/"};
    ASSERT_NO_THROW(op.open());
    EXPECT_FALSE(op.next());
    EXPECT_EQ(op.getOutput(), nullptr);
    ASSERT_NO_THROW(op.close());
}

TEST_F(DropCollectionOperatorTest, TestE2ELifeCycleWithExistingCollection) {
    const std::string collection = "existing_collection";
    ASSERT_TRUE(metadata->addCollection(collection));
    const auto indexPath = rootPath / (collection + "_tomdb.idx");
    const auto dataPath = rootPath / (collection + "_tomdb.dat");
    ASSERT_TRUE(std::filesystem::exists(indexPath));
    ASSERT_TRUE(std::filesystem::exists(dataPath));

    DropCollectionOperator op{collection, metadata, rootPath.string() + "/"};
    ASSERT_NO_THROW(op.open());
    ASSERT_TRUE(op.next());
    EXPECT_EQ(op.getOutput(), nullptr);
    EXPECT_FALSE(op.next());
    ASSERT_NO_THROW(op.close());

    EXPECT_FALSE(metadata->containsCollection(collection));
    EXPECT_FALSE(std::filesystem::exists(indexPath));
    EXPECT_FALSE(std::filesystem::exists(dataPath));
}

TEST_F(PrintOperatorTest, TestGetOutput) {
    const std::string collection = "collection6";
    ASSERT_TRUE(metadata->addCollection(collection));
    auto index = metadata->getIndex(collection);
    ASSERT_NE(index, nullptr);

    std::unique_ptr<Tuple> tuple = std::make_unique<Tuple>();

    tuple->addField(std::make_unique<Field>(123, "name1"));
    tuple->addField(std::make_unique<Field>((float) 123.123, "name2"));
    tuple->addField(std::make_unique<Field>("Hello World", "name3"));
    ASSERT_TRUE(index->insert(1, tuple->clone()));

    std::unique_ptr<SelectOperator> selectOp = std::make_unique<SelectOperator>(
        1,
        collection,
        std::unordered_set<std::string>{"name1", "name2", "name3"},
        false,
        metadata);

    PrintOperator op(std::move(selectOp));
    op.open();
    ASSERT_TRUE(op.next());
    auto output = op.getOutput();
    ASSERT_NE(output, nullptr);
    EXPECT_EQ(output->serialize(), tuple->serialize());
    EXPECT_FALSE(op.next());
    ASSERT_NO_THROW(op.close());
}

TEST_F(UpdateOperatorTest, TestOpenWithInvalidCollection) {
    UpdateOperator op{"invalidCollection", metadata, 1, nullptr};

    op.open();
    EXPECT_FALSE(op.isIndexValid());
    EXPECT_FALSE(op.next());
    EXPECT_EQ(op.getOutput(), nullptr);
    ASSERT_NO_THROW(op.close());
}

TEST_F(UpdateOperatorTest, TestE2ELifeCycle) {
    const std::string collection = "collection7";
    ASSERT_TRUE(metadata->addCollection(collection));
    auto index = metadata->getIndex(collection);
    ASSERT_NE(index, nullptr);

    auto original = std::make_unique<Tuple>();
    original->addField(std::make_unique<Field>(1, "f0"));
    ASSERT_TRUE(index->insert(1, std::move(original)));

    auto replacement = std::make_unique<Tuple>();
    replacement->addField(std::make_unique<Field>(123123123, "f0"));
    replacement->addField(std::make_unique<Field>((float) 123.123, "f1"));
    replacement->addField(std::make_unique<Field>("Hello World", "f2"));

    UpdateOperator op{collection, metadata, 1, replacement->clone()};
    op.open();
    ASSERT_TRUE(op.isIndexValid());
    ASSERT_TRUE(op.next());
    EXPECT_EQ(op.getOutput(), nullptr);
    EXPECT_FALSE(op.next());
    ASSERT_NO_THROW(op.close());

    auto updated = index->get(1);
    ASSERT_NE(updated, nullptr);
    EXPECT_EQ(updated->serialize(), replacement->serialize());
}

TEST_F(DeleteOperatorTest, TestOpenWithInvalidCollection) {
    DeleteOperator op{"invalidCollection", metadata, 1};

    op.open();
    EXPECT_FALSE(op.isIndexValid());
    EXPECT_FALSE(op.next());
    EXPECT_EQ(op.getOutput(), nullptr);
    ASSERT_NO_THROW(op.close());
}

TEST_F(DeleteOperatorTest, TestE2ELifeCycle) {
    const std::string collection = "users";
    ASSERT_TRUE(metadata->addCollection(collection));
    auto index = metadata->getIndex(collection);
    ASSERT_NE(index, nullptr);

    auto target = std::make_unique<Tuple>();
    target->addField(std::make_unique<Field>(1, "id"));
    ASSERT_TRUE(index->insert(1, std::move(target)));

    auto survivor = std::make_unique<Tuple>();
    survivor->addField(std::make_unique<Field>(2, "id"));
    ASSERT_TRUE(index->insert(2, survivor->clone()));

    DeleteOperator op{collection, metadata, 1};
    op.open();
    ASSERT_TRUE(op.isIndexValid());
    ASSERT_TRUE(op.next());
    EXPECT_EQ(op.getOutput(), nullptr);
    EXPECT_FALSE(op.next());
    ASSERT_NO_THROW(op.close());

    EXPECT_EQ(index->get(1), nullptr);
    auto remaining = index->get(2);
    ASSERT_NE(remaining, nullptr);
    EXPECT_EQ(remaining->serialize(), survivor->serialize());
}

TEST_F(DeleteOperatorTest, TestE2ELifeCycleWithMissingKey) {
    const std::string collection = "users";
    ASSERT_TRUE(metadata->addCollection(collection));

    DeleteOperator op{collection, metadata, 1};
    op.open();
    ASSERT_TRUE(op.isIndexValid());
    EXPECT_FALSE(op.next());
    EXPECT_EQ(op.getOutput(), nullptr);
    ASSERT_NO_THROW(op.close());
}
