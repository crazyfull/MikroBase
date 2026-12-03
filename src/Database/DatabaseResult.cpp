#include "DatabaseResult.h"

namespace mikrobase {

static const DatabaseValue g_nullValue;

DatabaseResult DatabaseResult::Failure(std::string message)
{
    DatabaseResult result;
    result.SetError(std::move(message));
    return result;
}

void DatabaseResult::SetError(std::string message)
{
    m_ok = false;
    m_error = std::move(message);
}

int DatabaseResult::ColumnIndex(const std::string &name) const
{
    for (size_t i = 0; i < m_columns.size(); ++i) {
        if (m_columns[i] == name)
            return static_cast<int>(i);
    }
    return -1;
}

const DatabaseValue &DatabaseResult::At(size_t row, size_t column) const
{
    if (row >= m_rows.size() || column >= m_rows[row].size())
        return g_nullValue;
    return m_rows[row][column];
}

const DatabaseValue &DatabaseResult::At(size_t row, const std::string &column) const
{
    const int index = ColumnIndex(column);
    if (index < 0)
        return g_nullValue;
    return At(row, static_cast<size_t>(index));
}

} // namespace mikrobase
