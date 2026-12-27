## Status
Approved.

## Last updated
2026/12/27

## Background
Desktop applications need durable local transactions, portable data files, parameter binding and row iteration. Applications own their schemas and decide when a transaction may commit. An external server would impose deployment requirements on offline tools.

## Decision
Add a standalone SQL module over a pinned SQLite amalgamation installed by LunaSetup and built as a private static target. Expose reference counted connections and prepared statements through Luna interfaces. Keep native handles private. Use UTF-8, signed 64-bit integer values and byte spans. Copy bound data and return borrowed views for columns. Open files with explicit access modes. Reject multiple statements in prepare. Allow trusted schema scripts through exec. Enable foreign keys and disable trusted schema by default.

The calling application serializes use of each connection and its statements. SQL executes synchronously. Transactions use explicit SQL on the same connection. Applications choose migrations, transaction boundaries, scheduling and archive formats.

## Impact
Only consumers of SQL need to link the SQLite code. Source setup adds one verified download. A statement retains its connection. Release statements before moving a database. A failed SQL operation must be checked before committing.

## Alternatives considered
Platform SQLite versions and compile options differ. A general ORM would impose a data model on independent applications. A database service adds an operational dependency to local storage.

## Version history
* **2026/12/27** Proposed and approved.
