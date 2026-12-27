A transaction makes several statements succeed or fail together. A database file shared by multiple readers can still have only one writer at a time.

## Concepts

Transactions belong to a single connection from [[SQL Databases]]. Use `exec` for fixed SQL and [[SQL Statements]] for application values. `changes` reports the last direct write count. A failed statement does not imply that all earlier changes have rolled back.

## Programming guide

Begin a write transaction before reading values that affect a write. Keep the transaction short. The following example assumes a unique SKU and a nonnegative stock count.

```cpp
Luna::RV reserve(Luna::SQL::IDatabase* db, const Luna::c8* sku)
{
    using namespace Luna;
    auto begin = db->exec("BEGIN IMMEDIATE");
    if(failed(begin)) return begin.errcode();
    auto update = [&]() -> RV
    {
        lutry
        {
            lulet(q, db->prepare("UPDATE stock SET units=units-1 WHERE sku=? AND units>0"));
            luexp(q->bind_text(1, sku));
            lulet(row, q->step());
            if(row || db->changes() != 1) return E_NOT_FOUND;
        }
        lucatchret;
        return ok;
    };
    auto result = update();
    if(succeeded(result)) result = db->exec("COMMIT");
    if(failed(result))
    {
        auto rollback = db->exec("ROLLBACK");
        if(failed(rollback)) return rollback.errcode();
    }
    return result;
}
```

An `E_BUSY` result can indicate contention. Schedule retries in the application after resolving the previous transaction. Discard a connection with uncertain transaction state. Releasing its last reference closes the connection and discards any uncommitted changes.
