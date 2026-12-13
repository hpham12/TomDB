//
// Created by Hieu Pham on 9/3/26.
//

#include "records/tuple.h"

#include <sstream>

std::unique_ptr<Tuple> Tuple::clone() const {
    auto copy = std::make_unique<Tuple>();
    copy->fields.reserve(fields.size());
    for (const auto &field : fields) {
        copy->fields.push_back(field->clone());
    }
    return copy;
}

// TODO: Check for name uniqueness
void Tuple::addField(std::unique_ptr<Field> field) {
    fields.push_back(field->clone());
}

uint32_t Tuple::getSize() {
    uint32_t totalSize = 0;
    for (std::unique_ptr<Field> &field: fields) {
        totalSize += field->getSize();
    }

    totalSize += sizeof(totalSize); // we also need to include the tuple size in serialization

    return totalSize;
}

std::string Tuple::serialize() {
    uint32_t totalSize = getSize();

    std::stringstream stream;
    stream.write(reinterpret_cast<const char *>(&totalSize), sizeof(totalSize));

    for (const auto &field: fields) {
        stream << field->serialize();
    }

    return stream.str();
}

std::unique_ptr<Tuple> Tuple::deserialize(std::istream &in) {
    uint32_t tupleSize;
    in.read(reinterpret_cast<char *>(&tupleSize), sizeof(tupleSize));
    std::unique_ptr<Tuple> tuple = std::make_unique<Tuple>();

    uint32_t totalSize = sizeof(tupleSize);

    while (totalSize < tupleSize) {
        auto field = Field::deserialize(in);
        totalSize += field->getSize();
        tuple->addField(field->clone());
    }

    return tuple;
}

std::unique_ptr<Field> Tuple::getField(size_t index) {
    if (index >= fields.size()) {
        throw std::out_of_range("Out of bound!");
    }

    return fields[index]->clone();
}

std::unique_ptr<Field> Tuple::getFieldByName(std::string_view fieldName) {
    for (auto const &field : fields) {
        if (field->name == fieldName) {
            return field->clone();
        }
    }

    return nullptr;
}
