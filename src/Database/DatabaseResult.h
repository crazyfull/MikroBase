#ifndef MIKROBASE_DATABASERESULT_H
#define MIKROBASE_DATABASERESULT_H

#include <cstdint>
#include <string>
#include <vector>

#include "DatabaseValue.h"

namespace mikrobase {

// The outcome of one statement (or of one transaction: the last statement's rows).
class DatabaseResult
{
public:
    using Row = std::vector<DatabaseValue>;

    static DatabaseResult Failure(std::string message);

    bool Ok() const { return m_ok; }
    const std::string &Error() const { return m_error; }

    // Rows changed by INSERT / UPDATE / DELETE.
    int64_t AffectedRows() const { return m_affectedRows; }
    // SQLite only (rowid of the last INSERT). On PostgreSQL use "INSERT ... RETURNING id".
    int64_t LastInsertId() const { return m_lastInsertId; }

    size_t RowCount() const { return m_rows.size(); }
    size_t ColumnCount() const { return m_columns.size(); }
    const std::vector<std::string> &Columns() const { return m_columns; }
    const std::vector<Row> &Rows() const { return m_rows; }

    // -1 when there is no such column.
    int ColumnIndex(const std::string &name) const;

    // Cell access; out of range or unknown column gives a NULL value.
    const DatabaseValue &At(size_t row, size_t column) const;
    const DatabaseValue &At(size_t row, const std::string &column) const;

    // Used by the connections while they fill the result.
    void SetColumns(std::vector<std::string> columns) { m_columns = std::move(columns); }
    void AddRow(Row row) { m_rows.push_back(std::move(row)); }
    void SetAffectedRows(int64_t value) { m_affectedRows = value; }
    void SetLastInsertId(int64_t value) { m_lastInsertId = value; }
    void SetError(std::string message);

private:
    bool m_ok = true;
    std::string m_error;
    int64_t m_affectedRows = 0;
    int64_t m_lastInsertId = 0;
    std::vector<std::string> m_columns;
    std::vector<Row> m_rows;
};

} // namespace mikrobase

#endif // MIKROBASE_DATABASERESULT_H
