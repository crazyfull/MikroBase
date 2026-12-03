#ifndef MIKROBASE_ASSETBUNDLE_H
#define MIKROBASE_ASSETBUNDLE_H

#include <cstddef>
#include <string>
#include <unordered_map>

namespace mikrobase {

// The files of a panel (html, css, js, ...) that are compiled into the executable, so MikroBase stays one file.
class AssetBundle
{
public:
    struct Asset
    {
        const unsigned char *data = nullptr;
        size_t size = 0;
        const char *mimeType = "application/octet-stream";
    };

    // path starts with '/', for example "/app.js"; the data must stay valid (static storage)
    void Add(const std::string &path, const unsigned char *data, size_t size, const char *mimeType);
    const Asset *Find(const std::string &path) const;
    size_t Size() const { return m_assets.size(); }

private:
    std::unordered_map<std::string, Asset> m_assets;
};

} // namespace mikrobase

#endif // MIKROBASE_ASSETBUNDLE_H
