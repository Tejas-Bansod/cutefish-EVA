#include "core/rag_index.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace fs = std::filesystem;

namespace cutefish::eva {

namespace {

bool isSupportedTextExt(const fs::path& p)
{
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return ext == ".md" || ext == ".txt" || ext == ".cpp" || ext == ".h" || ext == ".hpp" ||
           ext == ".cmake" || ext == ".json" || ext == ".py";
}

std::vector<std::string> tokenize(const std::string& text)
{
    std::vector<std::string> tokens;
    std::string cur;
    for (unsigned char c : text) {
        if (std::isalnum(c)) {
            cur.push_back(static_cast<char>(std::tolower(c)));
        } else if (!cur.empty()) {
            if (cur.size() >= 2)
                tokens.push_back(cur);
            cur.clear();
        }
    }
    if (cur.size() >= 2)
        tokens.push_back(cur);
    return tokens;
}

} // namespace

void RagIndex::clear()
{
    m_chunks.clear();
}

void RagIndex::addText(const std::string& sourcePath, const std::string& content)
{
    constexpr size_t kChunkSize = 600;
    constexpr size_t kOverlap = 100;

    if (content.empty())
        return;

    int idx = 0;
    for (size_t pos = 0; pos < content.size();) {
        size_t len = std::min(kChunkSize, content.size() - pos);
        m_chunks.push_back(DocChunk{sourcePath, idx++, content.substr(pos, len)});
        if (pos + len >= content.size())
            break;
        pos += (kChunkSize - kOverlap);
    }
}

size_t RagIndex::indexDirectory(const std::string& rootPath, size_t maxFiles)
{
    std::error_code ec;
    if (!fs::exists(rootPath, ec))
        return 0;

    size_t filesIndexed = 0;
    for (const auto& entry : fs::recursive_directory_iterator(
             rootPath, fs::directory_options::skip_permission_denied, ec)) {
        if (filesIndexed >= maxFiles)
            break;
        if (!entry.is_regular_file(ec) || !isSupportedTextExt(entry.path()))
            continue;
        if (entry.file_size(ec) > 256 * 1024)
            continue;

        std::ifstream in(entry.path(), std::ios::binary);
        if (!in)
            continue;
        std::ostringstream ss;
        ss << in.rdbuf();
        addText(entry.path().string(), ss.str());
        ++filesIndexed;
    }
    return filesIndexed;
}

std::vector<SearchHit> RagIndex::search(const std::string& query, size_t topK) const
{
    auto qTokens = tokenize(query);
    if (qTokens.empty() || m_chunks.empty())
        return {};

    std::unordered_set<std::string> uniqueQuery(qTokens.begin(), qTokens.end());
    std::vector<SearchHit> hits;

    for (const auto& chunk : m_chunks) {
        auto cTokens = tokenize(chunk.text);
        if (cTokens.empty())
            continue;
        std::unordered_map<std::string, int> tf;
        for (const auto& t : cTokens)
            tf[t]++;

        double score = 0.0;
        for (const auto& qt : uniqueQuery) {
            if (auto it = tf.find(qt); it != tf.end())
                score += 1.0 + std::min(5, it->second) * 0.25;
        }
        if (score > 0.0)
            hits.push_back(SearchHit{chunk, score});
    }

    std::sort(hits.begin(), hits.end(), [](const SearchHit& a, const SearchHit& b) {
        return a.score > b.score;
    });
    if (hits.size() > topK)
        hits.resize(topK);
    return hits;
}

} // namespace cutefish::eva
