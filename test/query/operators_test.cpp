//
// Created by Hieu Pham on 11/16/26.
//

#include "query/operators.h"

#include "../test_utils.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>

TEST(InsertOperatorTest, TestOpenWithInvalidCollection) {
    std::shared_ptr<Metadata> metadata = std::make_shared<Metadata>();
    InsertOperator op{nullptr, 2, "invalidCollection", metadata};

    EXPECT_FALSE(op.isIndexValid());
}

TEST(InsertOperatorTest, TestE2ELifeCycle) {
    std::shared_ptr<Metadata> metadata = std::make_shared<Metadata>();
    metadata->addCollection("collection1");
    std::unique_ptr<Tuple> tuple = std::make_unique<Tuple>();

    tuple->addField(std::make_unique<Field>(123123123, "name"));
    tuple->addField(std::make_unique<Field>((float) 123.123, "name"));
    tuple->addField(std::make_unique<Field>("Hello World", "Hello World"));
    InsertOperator op{tuple->clone(), 1, "collection1", metadata};

    op.open();
    ASSERT_TRUE(op.isIndexValid());
    ASSERT_TRUE(op.next());
    ASSERT_EQ(op.getOutput(), nullptr);
    ASSERT_FALSE(op.next());
    ASSERT_NO_THROW(op.close());
}

TEST(SelectOperatorTest, TestOpenWithInvalidCollection) {
    std::shared_ptr<Metadata> metadata = std::make_shared<Metadata>();
    SelectOperator op{1, "invalidCollection", {}, false, metadata};

    EXPECT_FALSE(op.isIndexValid());
}

TEST(SelectOperatorTest, TestE2ELifeCycle) {
    std::shared_ptr<Metadata> metadata = std::make_shared<Metadata>();
    metadata->addCollection("collection2");
    std::unique_ptr<Tuple> tuple = std::make_unique<Tuple>();

    tuple->addField(std::make_unique<Field>(123123123, "name1"));
    tuple->addField(std::make_unique<Field>((float) 123.123, "name2"));
    tuple->addField(std::make_unique<Field>("Hello World", "name3"));

    SelectOperator op{1, "collection2", {"name1", "name2", "name3"}, false, metadata};

    op.open();
    op.index->insert(1, tuple->clone());

    ASSERT_TRUE(op.isIndexValid());
    ASSERT_TRUE(op.next());
    auto output = op.getOutput();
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

    ASSERT_FALSE(op.next());
    ASSERT_NO_THROW(op.close());
}

TEST(CreateCollectionOperatorTest, TestE2ELifeCycleWithExistingCollection) {
    const auto metadataRootPath = std::filesystem::temp_directory_path();
    const auto metadataFileName = generateRandomFileName();
    const auto metadataPath = metadataRootPath / metadataFileName;
    ASSERT_FALSE(std::filesystem::exists(metadataPath));
    auto metadata = std::make_shared<Metadata>(std::string(metadataRootPath).append("/"), metadataFileName);
    metadata->addCollection("collection3");

    CreateCollectionOperator op{"collection3", metadata, "./tmp/"};
    ASSERT_NO_THROW(op.open());
    ASSERT_FALSE(op.next());
    ASSERT_NO_THROW(op.close());
    ASSERT_EQ(op.getOutput(), nullptr);

    metadata->filestream.close();
    std::filesystem::remove(metadataPath);
}

TEST(CreateCollectionOperatorTest, TestE2ELifeCycleWithNonExistingCollection) {
    const auto metadataRootPath = std::filesystem::temp_directory_path();
    const auto metadataFileName = generateRandomFileName();
    const auto metadataFilePath = metadataRootPath / metadataFileName;
    ASSERT_FALSE(std::filesystem::exists(metadataFilePath));
    const std::string collection = "new_collection";
    const auto indexPath = std::filesystem::temp_directory_path() / (collection + "_tomdb.idx");
    const auto dataPath = std::filesystem::temp_directory_path() / (collection + "_tomdb.dat");
    std::filesystem::create_directories(std::filesystem::temp_directory_path());
    ASSERT_FALSE(std::filesystem::exists(indexPath));
    ASSERT_FALSE(std::filesystem::exists(dataPath));
    auto metadata = std::make_shared<Metadata>(std::string(std::filesystem::temp_directory_path()).append("/"),
        metadataFileName);

    CreateCollectionOperator op{collection, metadata, std::filesystem::temp_directory_path()};
    ASSERT_NO_THROW(op.open());
    ASSERT_TRUE(op.next());
    ASSERT_TRUE(std::filesystem::exists(indexPath));
    ASSERT_TRUE(std::filesystem::exists(dataPath));
    ASSERT_NO_THROW(op.close());
    ASSERT_TRUE(metadata->containsCollection(collection));
    ASSERT_EQ(op.getOutput(), nullptr);

    metadata->filestream.close();
    std::filesystem::remove(metadataFilePath);
    std::filesystem::remove(indexPath);
    std::filesystem::remove(dataPath);
}

TEST(DropCollectionOperatorTest, TestE2ELifeCycleWithNonExistingCollection) {
    const auto metadataRootPath = std::filesystem::temp_directory_path();
    const auto metadataFileName = generateRandomFileName();
    const auto metadataPath = metadataRootPath / metadataFileName;
    ASSERT_FALSE(std::filesystem::exists(metadataPath));
    auto metadata = std::make_shared<Metadata>(std::string(metadataRootPath).append("/"), metadataFileName);

    DropCollectionOperator op{"collection4", metadata, "./tmp/"};
    ASSERT_NO_THROW(op.open());
    ASSERT_FALSE(op.next());

    metadata->filestream.close();
    std::filesystem::remove(metadataPath);
}

TEST(DropCollectionOperatorTest, TestE2ELifeCycleWithExistingCollection) {
    const auto metadataRootPath = std::filesystem::temp_directory_path();
    const auto metadataFileName = generateRandomFileName();
    const auto metadataFilePath = metadataRootPath / metadataFileName;
    ASSERT_FALSE(std::filesystem::exists(metadataFilePath));
    const std::string collection = "existing_collection";
    const auto indexPath = std::filesystem::temp_directory_path() / (collection + "_tomdb.idx");
    const auto dataPath = std::filesystem::temp_directory_path() / (collection + "_tomdb.dat");
    std::filesystem::create_directories(std::filesystem::temp_directory_path());
    ASSERT_FALSE(std::filesystem::exists(indexPath));
    ASSERT_FALSE(std::filesystem::exists(dataPath));
    auto metadata = std::make_shared<Metadata>(std::string(std::filesystem::temp_directory_path()).append("/"),
        metadataFileName);
    metadata->addCollection(collection);

    std::ofstream indexFile(indexPath);
    std::ofstream dataFile(dataPath);
    ASSERT_TRUE(indexFile.is_open());
    ASSERT_TRUE(dataFile.is_open());
    indexFile.close();
    dataFile.close();

    DropCollectionOperator op{collection, metadata, "./tmp/"};
    ASSERT_NO_THROW(op.open());
    ASSERT_TRUE(op.next());
    ASSERT_EQ(op.getOutput(), nullptr);
    ASSERT_FALSE(std::filesystem::exists(indexPath));
    ASSERT_FALSE(std::filesystem::exists(dataPath));
    ASSERT_NO_THROW(op.close());

    metadata->filestream.close();
    std::filesystem::remove(metadataFilePath);
}

TEST(PrintOperatorTest, TestGetOutput) {
    std::shared_ptr<Metadata> metadata = std::make_shared<Metadata>();
    metadata->addCollection("collection6");
    std::unique_ptr<Tuple> tuple = std::make_unique<Tuple>();

    tuple->addField(std::make_unique<Field>(123, "name1"));
    tuple->addField(std::make_unique<Field>((float) 123.123, "name2"));
    tuple->addField(std::make_unique<Field>("Hello World", "name3"));

    std::unique_ptr<SelectOperator> selectOp = std::make_unique<SelectOperator>(
        1,
        "collection6",
        std::unordered_set<std::string>{"name1", "name2", "name3"},
        false,
        metadata);

    selectOp->open();
    selectOp->index->insert(1, tuple->clone());

    PrintOperator printOp(std::move(selectOp));

    ASSERT_NO_THROW(printOp.getOutput());
}

TEST(UpdateOperatorTest, TestOpenWithInvalidCollection) {
    std::shared_ptr<Metadata> metadata = std::make_shared<Metadata>();
    UpdateOperator op{"invalidCollection", metadata, 1, nullptr};

    EXPECT_FALSE(op.isIndexValid());
}

TEST(UpdateOperatorTest, TestE2ELifeCycle) {
    std::shared_ptr<Metadata> metadata = std::make_shared<Metadata>();
    metadata->addCollection("collection7");
    std::unique_ptr<Tuple> tuple = std::make_unique<Tuple>();

    tuple->addField(std::make_unique<Field>(123123123, "f0"));
    tuple->addField(std::make_unique<Field>((float) 123.123, "f1"));
    tuple->addField(std::make_unique<Field>("Hello World", "f2"));

    UpdateOperator op{"collection7", metadata, 1, tuple->clone()};

    op.open();

    op.index->insert(1, tuple->clone());

    ASSERT_TRUE(op.isIndexValid());
    ASSERT_TRUE(op.next());
    ASSERT_EQ(op.getOutput(), nullptr);
    ASSERT_FALSE(op.next());
    ASSERT_NO_THROW(op.close());
}
