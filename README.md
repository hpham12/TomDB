[![Coverage](https://sonarcloud.io/api/project_badges/measure?project=hpham12_TomDB&metric=coverage)](https://sonarcloud.io/component_measures?id=hpham12_TomDB&metric=coverage)
[![Reliability Rating](https://sonarcloud.io/api/project_badges/measure?project=hpham12_TomDB&metric=reliability_rating)](https://sonarcloud.io/component_measures?id=hpham12_TomDB&metric=reliability_rating)

# <img src="assets/tomdb-logo.png" alt="TomDB" width="600">

TomDB is a lightweight document database that stores flat JSON objects in named collections and uses a disk-backed B-tree for lookups by `id`.

## Quickstart

Build TomDB from the repository root with Docker Compose.

```sh
docker compose up -d
docker compose exec tomdb cmake -S . -B /tmp/tomdb-build
docker compose exec tomdb cmake --build /tmp/tomdb-build --parallel 2
```

Try the CLI with a fresh database.

```sh
docker compose exec -T tomdb /tmp/tomdb-build/tomdb <<'EOF'
CREATE COLLECTION demo_users
INSERT INTO demo_users VALUE {"id": 1, "name": "Tom", "age": 30}
SELECT name, age FROM demo_users WHERE id = 1
UPDATE demo_users SET {"name": "Tom", "age": 31} WHERE id = 1
SELECT name, age FROM demo_users WHERE id = 1
DELETE FROM demo_users WHERE id = 1
SELECT name, age FROM demo_users WHERE id = 1
DROP COLLECTION demo_users
EOF
```

The first two `SELECT` statements show the document before and after the update. The final `SELECT` produces no output because `DELETE` removed the document.

```text
{name: "Tom", age: 30}
{name: "Tom", age: 31}
```

Replace `name, age` with `*` to return every field. `DELETE` removes a document by `id`. `REMOVE COLLECTION demo_users` deletes the collection and all its documents.

# <img src="assets/demo.gif" alt="TomDB" width="600">

## Query and storage limits

- The CLI reads one statement per line until EOF. Keywords are case-insensitive and a trailing semicolon is optional. Collection names and named projections are case-sensitive and match `[A-Za-z_][A-Za-z0-9_]*`. Collection names have a 50-character limit.
- `INSERT` accepts one flat JSON object with unique field names and string, signed 32-bit integer, or single-precision floating-point values. The lowercase `id` field must be an integer from `0` to `2147483647`. The serialized document must fit on one data page.
- `SELECT` supports equality on `id` and returns at most one document. A lookup for an absent ID in an existing collection produces no output. With duplicate IDs, the choice of matching document is unspecified.
- `UPDATE` replaces one existing document by `id`. Include every field you want to keep in `SET` because omitted fields are removed. Use the same flat JSON field types as `INSERT`, and supply the document's `id` in `WHERE`. The replacement document must fit on one data page. A successful update produces no output.
- `DELETE FROM <collection> WHERE id = <id>` removes one matching document by `id`. It produces no output, including when the ID is absent from an existing collection. Deleted documents currently retain their storage slots.
- The CLI stores its catalog, index files, and data files under `/.tomdb/`. With the supplied Compose configuration, the files survive CLI restarts and are lost when the container is removed.

## Documentation

- Build, test, and configure CLion with the [development guide](docs/development.md).
- Follow a query from the CLI to disk in the [design guide](docs/design/README.md).

## Technical debt

See the full backlog and priorities in [tech-debts.md](docs/tech-debts.md).

## Roadmap

- Queries and indexes — partial updates, field predicates, and range scans.
- Reliability — transactions, concurrency control, write-ahead logging, and crash recovery.
- Serving — a database server and client protocol.
- Distribution — partitioning, replication, consensus, distributed queries and transactions, consistency, membership, failure detection, and rebalancing.

## Acknowledgments

TomDB was inspired by BuzzDB, an educational database system developed at Georgia Tech for CS 6422 (Database System Implementation). See [BuzzDB on GitHub](https://github.com/jarulraj/buzzdb).
A significant portion of the system was re-architected to be more robust and scalable.
