#ifndef MIKROBASE_CLIENTSTATS_H
#define MIKROBASE_CLIENTSTATS_H

#include <map>
#include <mutex>
#include <vector>

#include "Json/JsonValue.h"
#include "Models/Metrics.h"

namespace mikrobase {

// Counts the requests of the app API per owner, period and kind of client in memory (the web threads add, the timer takes
// everything every few seconds and the repository saves it in one go): a request costs one map lookup, never a query.
class ClientStats
{
public:
    // The four texts a client may put in the body of a request, cleaned up: control characters out, cut to 48 bytes,
    // the platform in lower case. Anything that is not a text is ignored.
    static ClientInfo InfoFrom(const JsonValue &body);

    void Record(int64_t ownerId, int64_t now, const ClientInfo &info);

    // Everything counted since the last call (the periods that are still running too: the database adds the numbers up).
    std::vector<ClientRow> Take();

private:
    typedef std::tuple<int64_t, int64_t, ClientInfo> Key;       // bucket, owner, client
    std::mutex m_mutex;
    std::map<Key, int64_t> m_counts;
};

} // namespace mikrobase

#endif // MIKROBASE_CLIENTSTATS_H
