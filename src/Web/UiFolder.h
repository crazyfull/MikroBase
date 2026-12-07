#ifndef MIKROBASE_UIFOLDER_H
#define MIKROBASE_UIFOLDER_H

#include <string>

namespace mikrobase {

// A web UI that lives in a folder on disk (next to the executable by default), so every file can be edited
// without rebuilding. The owner panel and the user portal each have their own folder.
class UiFolder
{
public:
    UiFolder() = default;
    explicit UiFolder(std::string root) : m_root(std::move(root)) {}

    const std::string &Root() const { return m_root; }
    bool Exists() const;

    struct File
    {
        std::string content;
        const char *mimeType = "application/octet-stream";
        std::string etag;                   // from size and modification time: lets the browser ask "changed?" and get a short 304
    };
    // path is a URL path such as "/" or "/js/app.js". Never leaves the folder ("..", hidden files and symlinks
    // out of the folder are refused). "/" means index.html.
    bool Read(const std::string &urlPath, File &file) const;

    // For index.html: <link rel="modulepreload"> lines for every script of the UI (relative URLs), so the browser asks for
    // all of them at once instead of finding them one import after the other. Empty when there is no UI folder.
    std::string ModulePreloads() const;

    static const char *MimeType(const std::string &path);
    // The folder of the executable, e.g. /opt/mikrobase
    static std::string ExecutableDirectory();

private:
    std::string m_root;
};

} // namespace mikrobase

#endif // MIKROBASE_UIFOLDER_H
