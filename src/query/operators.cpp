//
// Created by Hieu Pham on 11/13/26.
//

#include "query/operators.h"

#include <cstring>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

// ---- InsertOperator ---- //
void InsertOperator::open() {
    if (!metadata->containsCollection(collection)) {
        std::cerr << "Collection does not exist" << '\n';
        return;
    }

    index = metadata->getIndex(collection);
}

bool InsertOperator::next() {
    if (inserted || index == nullptr) {
        return false;
    }
    if (!index->insert(keyToInsert, std::move(tupleToInsert))) {
        return false;
    }

    inserted = true;
    return true;
}

std::unique_ptr<Tuple> InsertOperator::getOutput() {
    return nullptr;
}

void InsertOperator::close() {}

// ---- SelectOperator ---- //
void SelectOperator::open() {
    if (!metadata->containsCollection(collection)) {
        std::cerr << "Collection does not exist" << '\n';
        return;
    }

    index = metadata->getIndex(collection);
}

bool SelectOperator::next() {
    if (!hasNext || index == nullptr) {
        return false;
    }

    auto output = index->get(lookupKey);

    if (output != nullptr) {
        currentOutput = std::make_unique<Tuple>();
        for (std::size_t i = 0; i < output->getFieldCount(); ++i) {
            auto field = output->getField(i);
            if (selectAll || fieldNames.contains(field->name)) {
                currentOutput->addField(field->clone());
            }
        }
    } else {
        currentOutput = nullptr;
    }

    hasNext = false;
    return true;
}

std::unique_ptr<Tuple> SelectOperator::getOutput() {
    if (currentOutput == nullptr) {
        return nullptr;
    }

    return currentOutput->clone();
}

void SelectOperator::close() {

}

// ---- CreateCollectionOperator ---- //
void CreateCollectionOperator::open() {

}

bool CreateCollectionOperator::next() {
    if (metadata->containsCollection(collection)) {
        return false;
    }

    if (!metadata->addCollection(collection)) {
        return false;
    }

    metadata->flush();

    return true;
}

void CreateCollectionOperator::close() {
    // close index and data files
}

std::unique_ptr<Tuple> CreateCollectionOperator::getOutput() {
    return nullptr;
}

// ---- RemoveCollectionOperator ---- //
void DropCollectionOperator::open() {

}

bool DropCollectionOperator::next() {
    if (!metadata->containsCollection(collection)) {
        return false;
    }

    metadata->removeCollection(collection);

    metadata->flush();

    return true;
}

void DropCollectionOperator::close() {}

std::unique_ptr<Tuple> DropCollectionOperator::getOutput() {
    return nullptr;
}

// ---- PrintOperator ---- //
void PrintOperator::open() {
    input->open();
}

bool PrintOperator::next() {
    return input->next();
}

std::unique_ptr<Tuple> PrintOperator::getOutput() {
    auto output = input->getOutput();
    if (output == nullptr) {
        return nullptr;
    }

    std::ostringstream formatted;
    formatted << '{';
    for (size_t i = 0; i < output->getFieldCount(); ++i) {
        auto field = output->getField(i);
        if (i != 0) {
            formatted << ", ";
        }
        formatted << field->name << ": ";
        switch (field->type) {
            case INTEGER: {
                int value;
                std::memcpy(&value, field->value.get(), sizeof(value));
                formatted << value;
                break;
            }
            case FLOAT: {
                float value;
                std::memcpy(&value, field->value.get(), sizeof(value));
                formatted << value;
                break;
            }
            case STRING:
                formatted << std::quoted(std::string(field->value.get(), field->size));
                break;
            default:
                throw std::logic_error("Unknown field type");
        }
    }
    formatted << "}\n";
    std::cout << formatted.str();
    return output;
}

void PrintOperator::close() {
    input->close();
}

// ---- UpdateOperator ---- //

void UpdateOperator::open() {
    if (!metadata->containsCollection(collection)) {
        std::cerr << "Collection does not exist" << '\n';
        return;
    }

    index = metadata->getIndex(collection);
}

bool UpdateOperator::next() {
    if (updated || index == nullptr || newTuple == nullptr) {
        return false;
    }

    if (!index->update(key, newTuple->clone())) {
        return false;
    }

    updated = true;
    return true;
}

std::unique_ptr<Tuple> UpdateOperator::getOutput() {
    return nullptr;
}

void UpdateOperator::close() {}


// ---- DeleteOperator ---- //
void DeleteOperator::open() {
    if (!metadata->containsCollection(collection)) {
        std::cerr << "Collection does not exist" << '\n';
        return;
    }

    index = metadata->getIndex(collection);
}

bool DeleteOperator::next() {
    if (deleted || index == nullptr) {
        return false;
    }
    if (!index->remove(key)) {
        return false;
    }

    deleted = true;
    return true;
}

std::unique_ptr<Tuple> DeleteOperator::getOutput() {
    return nullptr;
}

void DeleteOperator::close() {}