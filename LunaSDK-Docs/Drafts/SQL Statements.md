Prepared statements compile a single database operation and keep values separate from SQL syntax. They allow repeated operations on a connection from [[SQL Databases]].

## Concepts

Parameters start at one. Columns start at zero. `step` returns a row, completion, or an error. SQL NULL is distinct from a zero-length text value or BLOB. Read the storage class with `column_type` before requesting a conversion.

## Programming guide

This function expects an initialized runtime and an open connection.

```cpp
Luna::RV lookup(Luna::SQL::IDatabase* db, Luna::i64 id, Luna::String& name)
{
    using namespace Luna;
    lutry
    {
        lulet(stmt, db->prepare("SELECT name FROM catalog WHERE id=?"));
        luexp(stmt->bind_integer(1, id));
        lulet(found, stmt->step());
        if(!found) return E_NOT_FOUND;
        name = stmt->text(0);
    }
    lucatchret;
    return ok;
}
```

Use `bind_integer`, `bind_real`, `bind_text`, `bind_blob` and `bind_null` for external inputs. Pass a byte count for text containing embedded zero bytes. Binding copies input bytes. Only read columns while the current row is available. Copy the span returned by `blob` before converting that column, stepping, resetting or releasing the statement.

For multi-row queries call `step` until it returns false. Check for errors at every step. Reset clears all parameters and reports the prior execution error, even when rewinding succeeded. Bind values again before reusing the statement. Release statements promptly to release read locks.
