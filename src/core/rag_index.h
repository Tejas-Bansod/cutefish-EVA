#pragma once

#include <string>
#include <vector>

namespace cutefish::eva {

struct DocChunk
{
    std::string sourcePath;
    int chunkIndex = 0;
    std::string text;
};

struct SearchHit
{
    DocChunk chunk;
    double score = 0.0;
};

// Lightweight local document index for RAG over text, markdown, and source files.
class RagIndex
{
public:
    // Indexes supported text files under rootPath (up to maxFiles).
    size_t indexDirectory(const std::string& rootPath, size_t maxFiles = 200);
    void addText(const std::string& sourcePath, const std::string& content);
    void clear();

    size_t chunkCount() const { return m_chunks.size(); }
    std::vector<SearchHit> search(const std::string& query, size_t topK = 5) const;

private:
    std::vector<DocChunk> m_chunks;
};

} // namespace cutefish::eva
