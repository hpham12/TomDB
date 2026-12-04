//
// Created by Hieu Pham on 8/30/26.
//

#ifndef TOMDB_PAGE_H
#define TOMDB_PAGE_H

#include "../commons.h"
#include "tuple.h"

class Slot {
public:
    bool empty;     // Does slot point to actual data?
    size_t offset;  // Offset of the slot within the page
    size_t size;    // Size of the slot

    Slot() : empty(true), offset(INVALID_VALUE), size(INVALID_VALUE) {}
};

class Page {
public:
    std::unique_ptr<char[]> pageData = std::make_unique<char[]>(PAGE_SIZE);
    static constexpr size_t METADATA_SIZE = sizeof(Slot) * MAX_SLOTS;
    static constexpr size_t MAX_SLOT_SIZE = PAGE_SIZE - METADATA_SIZE;

    Page();

    /**
     * Add new tuple into slotted page
     * @return the slot index in which the tuple was added, <code>INVALID_VALUE</code> if not added
     */
    size_t addTuple(std::unique_ptr<Tuple> tuple, char* reason);

    /**
     * Delete a tuple, given slot <code>index</code>
     *
     * @return <code>true</code> if deleted successfully,
     * <code>false</code> otherwise
     */
    bool deleteTuple(size_t index);

    /**
     * Get a tuple, given its slot index
     */
    std::unique_ptr<Tuple> getTuple(size_t index) const;
};

#endif //TOMDB_PAGE_H
