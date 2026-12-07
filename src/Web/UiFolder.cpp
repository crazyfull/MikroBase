#include "UiFolder.h"

#include <algorithm>
#include <climits>
#include <dirent.h>
#include <vector>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace mikrobase {

bool UiFolder::Exists() const
{
    struct stat info;
    return !m_root.empty() && stat(m_root.c_str(), &info) == 0 && S_ISDIR(info.st_mode);
}

const char *UiFolder::MimeType(const std::string &path)
{
    const size_t dot = path.rfind('.');
    const std::string ext = dot == std::string::npos ? std::string() : path.substr(dot + 1);
    struct Item { const char *ext; const char *mime; };
    static const Item items[] = {
        {"html", "text/html; charset=utf-8"}, {"htm", "text/html; charset=utf-8"},
        {"js", "text/javascript; charset=utf-8"}, {"mjs", "text/javascript; charset=utf-8"},
        {"css", "text/css; charset=utf-8"}, {"json", "application/json; charset=utf-8"},
        {"svg", "image/svg+xml"}, {"png", "image/png"}, {"jpg", "image/jpeg"}, {"jpeg", "image/jpeg"},
        {"gif", "image/gif"}, {"ico", "image/x-icon"}, {"webp", "image/webp"},
        {"woff", "font/woff"}, {"woff2", "font/woff2"}, {"ttf", "font/ttf"}, {"otf", "font/otf"},
        {"txt", "text/plain; charset=utf-8"}, {"webmanifest", "application/manifest+json"},
        {"map", "application/json"},
    };
    for (const Item &item : items) {
        if (ext == item.ext)
            return item.mime;
    }
    return "application/octet-stream";
}

std::string UiFolder::ExecutableDirectory()
{
    char buffer[PATH_MAX];
    const ssize_t length = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
    if (length <= 0)
        return ".";
    buffer[length] = '\0';
    std::string path(buffer);
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? std::string(".") : path.substr(0, slash);
}

bool UiFolder::Read(const std::string &urlPath, File &file) const
{
    if (!Exists() || urlPath.empty() || urlPath[0] != '/' || urlPath.find('\0') != std::string::npos ||
        urlPath.find('\\') != std::string::npos)
        return false;
    std::string relative = urlPath == "/" ? "index.html" : urlPath.substr(1);
    if (!relative.empty() && relative.back() == '/')
        relative += "index.html";
    // every part must be a plain name
    size_t start = 0;
    while (start <= relative.size()) {
        size_t end = relative.find('/', start);
        if (end == std::string::npos)
            end = relative.size();
        const std::string part = relative.substr(start, end - start);
        if (part.empty() || part[0] == '.')
            return false;
        start = end + 1;
    }
    char rootReal[PATH_MAX], fileReal[PATH_MAX];
    if (!realpath(m_root.c_str(), rootReal) || !realpath((m_root + "/" + relative).c_str(), fileReal))
        return false;
    const std::string rootPrefix = std::string(rootReal) + "/";
    if (std::string(fileReal).compare(0, rootPrefix.size(), rootPrefix) != 0)
        return false;
    struct stat info;
    if (stat(fileReal, &info) != 0 || !S_ISREG(info.st_mode) || info.st_size > 32 * 1024 * 1024)
        return false;
    std::ifstream in(fileReal, std::ios::binary);
    if (!in)
        return false;
    std::ostringstream data;
    data << in.rdbuf();
    file.content = data.str();
    file.mimeType = MimeType(relative);
    char tag[64];
    std::snprintf(tag, sizeof(tag), "\"%llx-%llx\"", static_cast<unsigned long long>(info.st_size), static_cast<unsigned long long>(info.st_mtime));
    file.etag = tag;
    return true;
}

namespace {
void CollectScripts(const std::string &dir, const std::string &relative, std::vector<std::string> &out, int depth)
{
    DIR *handle = opendir(dir.c_str());
    if (!handle)
        return;
    while (dirent *entry = readdir(handle)) {
        const std::string name = entry->d_name;
        if (name.empty() || name[0] == '.')
            continue;
        const std::string path = dir + "/" + name;
        struct stat info;
        if (stat(path.c_str(), &info) != 0)
            continue;
        if (S_ISDIR(info.st_mode)) {
            if (depth < 4)
                CollectScripts(path, relative + name + "/", out, depth + 1);
        } else if (name.size() > 3 && name.compare(name.size() - 3, 3, ".js") == 0) {
            out.push_back(relative + name);
        }
    }
    closedir(handle);
}
} // namespace

std::string UiFolder::ModulePreloads() const
{
    std::vector<std::string> scripts;
    CollectScripts(m_root + "/vue", "vue/", scripts, 0);
    const std::string vue = "res/vue.esm-browser.prod.js";
    struct stat info;
    if (stat((m_root + "/" + vue).c_str(), &info) == 0)
        scripts.push_back(vue);
    std::sort(scripts.begin(), scripts.end());
    std::string html;
    for (const std::string &script : scripts)
        html += "<link rel=\"modulepreload\" href=\"" + script + "\">\n";
    return html;
}

} // namespace mikrobase
