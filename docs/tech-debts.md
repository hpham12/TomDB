# Technical debt

## High priority

- [x] **Fix B-tree page pinning.** Review the pinning logic so writes honor exclusive access. [B-tree implementation](../include/index/b_tree.tpp)
- [x] **Audit generated code.** Review and clean up the node serializer, node deserializer, and JSON parser. [Node codec](../include/index/node_serializer.h) · [JSON parser](../src/query/json_handler.cpp)
- [x] **Add B-tree updates.** Implement updates to existing records through the index. [B-tree implementation](../include/index/b_tree.tpp)
- [x] **Add B-tree deletion.** Implement deletion of individual records through the index. [B-tree implementation](../include/index/b_tree.tpp)
- [ ] **Add B-tree range queries.** Implement lookups over a range of keys. [B-tree implementation](../include/index/b_tree.tpp)
- [x] **Persist the B-tree root page ID.** Write `rootId` when the index is created or its root changes, and load it when reopening the index. [B-tree implementation](../include/index/b_tree.tpp)
- [ ] **Support look up by specific field(s)**. This covers UPDATE, DELETE, and SELECT.
- [ ] **Implement update/delete/range query**
- [ ] **Support Automatic Key Generation**. Maintains a `nextKey` value and assign it to the tuple's id instead of relying on user input
- [ ] **Support index creation**. Allow create index for non-id field, and choose the index based on query.
- [ ] **Reuse free space in older data pages.** Track which data pages have room for a tuple so inserts can reuse them before extending the file. Deletion frees the tuple slot. A data page that becomes empty stays off the free list. Inserts try the last data page and append when it has no room.
  In a local test, deleting 1,000 records, reopening the database, and reinserting them grew the data file from 20 to 39 pages. Reinsertion reused only the last of the original 20 pages. [B-tree implementation](../include/index/b_tree.tpp) · [File manager](design/storage/file-manager.md)
- [ ] **Refactor field and tuple serialization.** Define byte order for both encoding and decoding so the format works across little-endian and big-endian systems. [Fields and tuples](design/records/fields-and-tuples.md)
- [ ] **Audit memory ownership.**
- [ ] **Support addition data types.** Add support for: array, boolean
- [ ] **Investigate eager flushing performance.** Measure the cost of flushing the index and data pages on every B-tree insert. Evaluate lazy writeback and account for dirty pages still cached at shutdown. [Buffer manager](design/buffer/buffer-manager.md)
- [ ] **Evaluate direct I/O.** Investigate bypassing the kernel's page cache to avoid caching the same pages in both the OS and the buffer pool. Measure the performance impact and account for platform support and I/O alignment requirements. [Buffer manager](design/buffer/buffer-manager.md)
- [ ] **Efficient space utilization.** How to save space by not persisting file name for each node?
- [ ] **Handling concurrency.**
- [ ] **Support nested JSON.** Currently, only flat JSON is supported. Nested jSON should be handled, both for storage and query.
- [ ] **Support partial update.**
- [ ] **Clean up temp data file after each test**
