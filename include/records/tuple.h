//
// Created by Hieu Pham on 8/30/26.
//

#ifndef TOMDB_TUPLE_H
#define TOMDB_TUPLE_H
#include <memory>
#include <vector>

#include "field.h"

class Tuple {
    std::vector<std::unique_ptr<Field>> fields;

public:
    // Return an independent copy of this tuple and all its fields.
    std::unique_ptr<Tuple> clone() const;

    static std::unique_ptr<Tuple> deserialize(std::istream &in);

    /**
     * Serialize tuple with the following format:
     *
     * <code>[tupleSize][serializedField1][serializedField2]</code>
     *
     * Note: <code>tupleSize</code> will be of type <code>uint32_t</code>
     */
    std::string serialize();

    /**
     * Total size (bytes) of the serialized tuple
     */
    uint32_t getSize();

    void addField(std::unique_ptr<Field> field);

    [[nodiscard]] size_t getFieldCount() const { return fields.size(); }

    std::unique_ptr<Field> getField(size_t index);

    std::unique_ptr<Field> getFieldByName(std::string_view fieldName);
};

#endif //TOMDB_TUPLE_H
