#ifndef MIKROBASE_DATABASESTATEMENT_H
#define MIKROBASE_DATABASESTATEMENT_H

#include <string>
#include <utility>
#include <vector>

#include "DatabaseValue.h"

namespace mikrobase {

// One SQL command. Parameters are written as "?" in the SQL for every database
// (the PostgreSQL connection rewrites them to $1, $2, ...). Never build SQL by string concatenation.
//
//   DatabaseStatement("SELECT * FROM users WHERE username = ? AND enable = ?", {"ali", true});
class DatabaseStatement
{
public:
    DatabaseStatement() = default;
    explicit DatabaseStatement(std::string sqlText, std::vector<DatabaseValue> parameters = {})
        : sql(std::move(sqlText)), params(std::move(parameters)) {}

    // Several statements separated by ';' without parameters (schema creation, migrations).
    static DatabaseStatement Script(std::string sqlText);

    // True when the statement starts with SELECT: it may run on a reader worker.
    bool IsReadOnly() const;

    std::string sql;
    std::vector<DatabaseValue> params;
    bool isScript = false;
};

} // namespace mikrobase

#endif // MIKROBASE_DATABASESTATEMENT_H
