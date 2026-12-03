#include "DatabaseStatement.h"

#include <cctype>
#include <cstring>

namespace mikrobase {

DatabaseStatement DatabaseStatement::Script(std::string sqlText)
{
    DatabaseStatement statement(std::move(sqlText));
    statement.isScript = true;
    return statement;
}

bool DatabaseStatement::IsReadOnly() const
{
    if (isScript)
        return false;

    size_t position = 0;
    while (position < sql.size() && std::isspace(static_cast<unsigned char>(sql[position])))
        ++position;

    static const char keyword[] = "select";
    const size_t length = sizeof(keyword) - 1;
    if (sql.size() < position + length)
        return false;

    for (size_t i = 0; i < length; ++i) {
        if (std::tolower(static_cast<unsigned char>(sql[position + i])) != keyword[i])
            return false;
    }
    return true;
}

} // namespace mikrobase
