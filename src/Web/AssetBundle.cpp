#include "AssetBundle.h"

namespace mikrobase {

void AssetBundle::Add(const std::string &path, const unsigned char *data, size_t size, const char *mimeType)
{
    Asset asset;
    asset.data = data;
    asset.size = size;
    asset.mimeType = mimeType;
    m_assets[path] = asset;
}

const AssetBundle::Asset *AssetBundle::Find(const std::string &path) const
{
    auto it = m_assets.find(path);
    return it == m_assets.end() ? nullptr : &it->second;
}

} // namespace mikrobase
