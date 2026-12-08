#include "SystemSampler.h"

#include <ctime>
#include <fstream>
#include <sstream>
#include <string>
#include <unistd.h>

#include "clsNetStats.h"

namespace mikrobase {

namespace {

bool ReadCpu(uint64_t &total, uint64_t &idle)
{
    std::ifstream file("/proc/stat");
    std::string label;
    uint64_t v[8] = {0};
    if (!(file >> label) || label != "cpu")
        return false;
    for (uint64_t &x : v)
        file >> x;
    total = v[0] + v[1] + v[2] + v[3] + v[4] + v[5] + v[6] + v[7];
    idle = v[3] + v[4];                 // idle + iowait
    return true;
}

void ReadMemory(int64_t &total, int64_t &used)
{
    std::ifstream file("/proc/meminfo");
    std::string name;
    int64_t value = 0, available = -1;
    std::string unit;
    total = 0;
    while (file >> name >> value) {
        std::getline(file, unit);
        if (name == "MemTotal:")
            total = value * 1024;
        else if (name == "MemAvailable:")
            available = value * 1024;
    }
    used = available >= 0 ? total - available : 0;
}

void ReadNetwork(uint64_t &rx, uint64_t &tx)
{
    rx = tx = 0;
    std::ifstream file("/proc/net/dev");
    std::string line;
    std::getline(file, line);
    std::getline(file, line);
    while (std::getline(file, line)) {
        const size_t colon = line.find(':');
        if (colon == std::string::npos)
            continue;
        std::string name = line.substr(0, colon);
        name.erase(0, name.find_first_not_of(' '));
        if (name == "lo")
            continue;
        std::istringstream numbers(line.substr(colon + 1));
        uint64_t v[16] = {0};
        for (uint64_t &x : v)
            numbers >> x;
        rx += v[0];
        tx += v[8];
    }
}

uint64_t ReadProcessTicks(int64_t &rssBytes)
{
    std::ifstream file("/proc/self/stat");
    std::string text;
    std::getline(file, text);
    const size_t close = text.rfind(')');
    if (close == std::string::npos)
        return 0;
    std::istringstream fields(text.substr(close + 2));
    std::string skip;
    for (int i = 0; i < 11; ++i)        // state ... cmajflt
        fields >> skip;
    uint64_t utime = 0, stime = 0;
    fields >> utime >> stime;
    for (int i = 0; i < 7; ++i)         // cutime ... itrealvalue, starttime
        fields >> skip;
    int64_t vsize = 0, rssPages = 0;
    fields >> vsize >> rssPages;
    rssBytes = rssPages * sysconf(_SC_PAGESIZE);
    return utime + stime;
}

} // namespace

bool SystemSampler::Sample(ServerSample &sample)
{
    const int64_t now = static_cast<int64_t>(std::time(nullptr));
    uint64_t cpuTotal = 0, cpuIdle = 0, netRx = 0, netTx = 0;
    int64_t rss = 0;
    if (!ReadCpu(cpuTotal, cpuIdle))
        return false;
    ReadNetwork(netRx, netTx);
    const uint64_t ticks = ReadProcessTicks(rss);
    const uint64_t procRx = netrector::NetStats::rx();
    const uint64_t procTx = netrector::NetStats::tx();

    ServerSample result;
    result.at = now;
    ReadMemory(result.memTotal, result.memUsed);
    result.procRss = rss;
    const bool had = m_primed && now > m_at;
    if (had) {
        result.seconds = static_cast<int>(now - m_at);
        const uint64_t dTotal = cpuTotal - m_cpuTotal;
        const uint64_t dIdle = cpuIdle - m_cpuIdle;
        result.cpuPermille = dTotal > 0 ? static_cast<int>(1000 * (dTotal - dIdle) / dTotal) : 0;
        const long hz = sysconf(_SC_CLK_TCK);
        result.procCpuPermille = static_cast<int>(1000.0 * static_cast<double>(ticks - m_procTicks) / static_cast<double>(hz) / static_cast<double>(result.seconds));
        result.netRx = static_cast<int64_t>(netRx >= m_netRx ? netRx - m_netRx : 0);
        result.netTx = static_cast<int64_t>(netTx >= m_netTx ? netTx - m_netTx : 0);
        result.procRx = static_cast<int64_t>(procRx - m_procRx);
        result.procTx = static_cast<int64_t>(procTx - m_procTx);
    }
    m_primed = true;
    m_at = now;
    m_cpuTotal = cpuTotal;
    m_cpuIdle = cpuIdle;
    m_procTicks = ticks;
    m_netRx = netRx;
    m_netTx = netTx;
    m_procRx = procRx;
    m_procTx = procTx;
    sample = result;
    return had;
}

} // namespace mikrobase
