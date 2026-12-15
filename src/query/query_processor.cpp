//
// Created by Hieu Pham on 11/13/26.
//

#include "query/query_processor.h"
#include "query/json_handler.h"

#include <charconv>
#include <regex>

void QueryProcessor::execute(std::unique_ptr<Operator> &op) {
    op->open();
    while (op->next()) {
        op->getOutput();
    }
    op->close();
}

void QueryProcessor::processQuery(std::string query, const shared_ptr<Metadata>& metadata, bool display) {
    std::unique_ptr<Operator> op = parse(query, metadata, display);
    execute(op);
}

std::unique_ptr<Operator> QueryProcessor::parse(string query, const shared_ptr<Metadata>& metadata, bool display) {
    std::smatch match;
    std::unique_ptr<Operator> op;
    if (std::regex_match(query, match, SELECT_PATTERN)) {
        std::unordered_set<std::string> fieldNames;
        const std::string fieldList = match[1].str();
        const bool selectAll = fieldList == "*";
        static const std::regex fieldPattern(R"([A-Za-z_][A-Za-z0-9_]*)");
        for (std::sregex_iterator it(fieldList.begin(), fieldList.end(), fieldPattern), end; it != end; ++it) {
            fieldNames.emplace(it->str());
        }

        const std::string collectionName = match[2].str();
        const std::string keyText = match[3].str();
        Key lookupKeyNumber{};
        const auto result = std::from_chars(keyText.data(), keyText.data() + keyText.size(), lookupKeyNumber);
        if (result.ec != std::errc{} || result.ptr != keyText.data() + keyText.size()) {
            throw std::invalid_argument("Invalid query type");
        }

        auto selectOp = std::make_unique<SelectOperator>(lookupKeyNumber, collectionName, std::move(fieldNames), selectAll, metadata);
        if (display) {
            op = std::make_unique<PrintOperator>(std::move(selectOp));
        } else {
            op = std::move(selectOp);
        }
    } else if (std::regex_match(query, match, INSERT_PATTERN)) {
        auto parsed = parseJson(match[2].str());
        if (!parsed) {
            throw std::invalid_argument("Invalid insert value");
        }
        if (parsed->key == 0) {
            throw std::invalid_argument("Primary key should be present and not equal to 0");
        }
        op = std::make_unique<InsertOperator>(std::move(parsed->tuple), parsed->key, match[1].str(), metadata);
    } else if (std::regex_match(query, match, DELETE_PATTERN)) {
        const std::string idText = match[2].str();
        Key id{};
        const auto result = std::from_chars(idText.data(), idText.data() + idText.size(), id);
        if (result.ec != std::errc{} || result.ptr != idText.data() + idText.size()) {
            throw std::invalid_argument("Invalid delete id");
        }

        op = std::make_unique<DeleteOperator>(match[1].str(), metadata, id);
    } else if (std::regex_match(query, match, UPDATE_PATTERN)) {
        const std::string idText = match[3].str();
        int id{};
        const auto result = std::from_chars(idText.data(), idText.data() + idText.size(), id);
        if (result.ec != std::errc{} || result.ptr != idText.data() + idText.size()) {
            throw std::invalid_argument("Invalid update id");
        }

        auto parsed = parseJson(match[2].str(), false);
        if (!parsed) {
            throw std::invalid_argument("Invalid update value");
        }

        parsed->tuple->addField(std::make_unique<Field>(id, "id"));
        op = std::make_unique<UpdateOperator>(match[1].str(), metadata, static_cast<Key>(id), std::move(parsed->tuple));
    } else if (std::regex_match(query, match, CREATE_COLLECTION_PATTERN)) {
        op = std::make_unique<CreateCollectionOperator>(match[1].str(), metadata);
    } else if (std::regex_match(query, match, REMOVE_COLLECTION_PATTERN)) {
        op = std::make_unique<DropCollectionOperator>(match[1].str(), metadata);
    } else {
        throw std::invalid_argument("Invalid query type");
    }

    return op;
}
