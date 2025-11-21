#include <paracad/compile/csg_cache.hpp>

namespace paracad::compile {

// ============================================================================
// Hash Utilities Implementation
// ============================================================================

namespace hash_detail {

uint64_t hashTransform(const assembly::Transform& transform) {
    uint64_t seed = 0;
    for (size_t i = 0; i < 16; ++i) {
        hashCombine(seed, hashDouble(transform.matrix[i]));
    }
    return seed;
}

uint64_t hashParams(const std::map<std::string,
    std::variant<double, int, std::vector<double>>>& params) {
    uint64_t seed = 0;

    // Map iteration is already sorted by key
    for (const auto& [key, value] : params) {
        hashCombine(seed, hashString(key));

        if (std::holds_alternative<double>(value)) {
            hashCombine(seed, hashDouble(std::get<double>(value)));
        } else if (std::holds_alternative<int>(value)) {
            hashCombine(seed, std::hash<int>{}(std::get<int>(value)));
        } else if (std::holds_alternative<std::vector<double>>(value)) {
            const auto& vec = std::get<std::vector<double>>(value);
            hashCombine(seed, vec.size());
            for (double d : vec) {
                hashCombine(seed, hashDouble(d));
            }
        }
    }

    return seed;
}

} // namespace hash_detail

// ============================================================================
// CSGNode Hash Computation
// ============================================================================

CSGCacheKey computeCSGNodeHash(const assembly::CSGNode& node) {
    using namespace hash_detail;

    uint64_t seed = 0;

    // Hash primitive info (for leaf nodes)
    if (!node.primitive.empty()) {
        hashCombine(seed, hashString(node.primitive));
        hashCombine(seed, hashParams(node.params));
    }

    // Hash operation info (for internal nodes)
    if (!node.operation.empty()) {
        hashCombine(seed, hashString(node.operation));
    }

    // Recursively hash children AND their transforms
    // Children's transforms affect the geometry of operations
    if (node.left) {
        hashCombine(seed, computeCSGNodeHash(*node.left));
        if (node.left->transform) {
            hashCombine(seed, hashTransform(*node.left->transform));
        } else {
            // Sentinel for no transform
            hashCombine(seed, 0xDEADBEEFULL);
        }
    }

    if (node.right) {
        hashCombine(seed, computeCSGNodeHash(*node.right));
        if (node.right->transform) {
            hashCombine(seed, hashTransform(*node.right->transform));
        } else {
            hashCombine(seed, 0xDEADBEEFULL);
        }
    }

    if (node.child) {
        hashCombine(seed, computeCSGNodeHash(*node.child));
        if (node.child->transform) {
            hashCombine(seed, hashTransform(*node.child->transform));
        } else {
            hashCombine(seed, 0xDEADBEEFULL);
        }
    }

    // NOTE: We intentionally do NOT hash node.transform here
    // The node's own transform is applied AFTER cache lookup
    // This allows the same primitive with different positions to share cache

    return seed;
}

// ============================================================================
// CSGCache Implementation
// ============================================================================

std::optional<csg::CSG> CSGCache::get(CSGCacheKey key) {
    std::lock_guard<std::mutex> lock(m_mutex);

    auto it = m_entries.find(key);
    if (it != m_entries.end()) {
        m_hits++;
        touchLRU(key);
        // Return a copy of the cached CSG
        return it->second;
    }

    m_misses++;
    return std::nullopt;
}

void CSGCache::put(CSGCacheKey key, const csg::CSG& csgObj) {
    std::lock_guard<std::mutex> lock(m_mutex);

    // Check if already exists
    auto it = m_entries.find(key);
    if (it != m_entries.end()) {
        // Already cached, just touch LRU
        touchLRU(key);
        return;
    }

    // Estimate memory cost
    size_t cost = estimateMemory(csgObj);

    // Evict if needed to make room
    while (m_currentMemory + cost > m_maxMemory && !m_lruList.empty()) {
        evictLRU();
    }

    // Insert new entry
    m_entries[key] = csgObj;
    m_memoryCosts[key] = cost;
    m_currentMemory += cost;
    addLRU(key);
}

void CSGCache::setMaxMemory(size_t bytes) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_maxMemory = bytes;

    // Evict if now over limit
    while (m_currentMemory > m_maxMemory && !m_lruList.empty()) {
        evictLRU();
    }
}

void CSGCache::clear() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_entries.clear();
    m_lruList.clear();
    m_lruMap.clear();
    m_memoryCosts.clear();
    m_currentMemory = 0;
}

void CSGCache::resetStats() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_hits = 0;
    m_misses = 0;
}

size_t CSGCache::entryCount() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_entries.size();
}

double CSGCache::hitRate() const {
    size_t total = m_hits + m_misses;
    if (total == 0) return 0.0;
    return 100.0 * static_cast<double>(m_hits) / static_cast<double>(total);
}

void CSGCache::evictLRU() {
    // Called with mutex held
    if (m_lruList.empty()) return;

    // Remove least recently used (back of list)
    CSGCacheKey oldest = m_lruList.back();
    m_lruList.pop_back();
    m_lruMap.erase(oldest);

    // Update memory tracking
    auto costIt = m_memoryCosts.find(oldest);
    if (costIt != m_memoryCosts.end()) {
        m_currentMemory -= costIt->second;
        m_memoryCosts.erase(costIt);
    }

    // Remove from main cache
    m_entries.erase(oldest);
}

size_t CSGCache::estimateMemory(const csg::CSG& csgObj) {
    // Estimate based on triangle count
    // Each triangle in Manifold uses roughly:
    // - 3 vertex positions (3 * 3 * 8 = 72 bytes)
    // - 3 vertex normals (3 * 3 * 8 = 72 bytes)
    // - Index data (3 * 8 = 24 bytes)
    // Plus some overhead for Manifold's internal structures
    constexpr size_t bytesPerTriangle = 200;  // Conservative estimate
    constexpr size_t baseOverhead = 256;      // Base object overhead

    return baseOverhead + csgObj.size() * bytesPerTriangle;
}

void CSGCache::touchLRU(CSGCacheKey key) {
    // Called with mutex held
    auto it = m_lruMap.find(key);
    if (it != m_lruMap.end()) {
        // Move to front
        m_lruList.erase(it->second);
        m_lruList.push_front(key);
        it->second = m_lruList.begin();
    }
}

void CSGCache::removeLRU(CSGCacheKey key) {
    // Called with mutex held
    auto it = m_lruMap.find(key);
    if (it != m_lruMap.end()) {
        m_lruList.erase(it->second);
        m_lruMap.erase(it);
    }
}

void CSGCache::addLRU(CSGCacheKey key) {
    // Called with mutex held
    m_lruList.push_front(key);
    m_lruMap[key] = m_lruList.begin();
}

} // namespace paracad::compile
