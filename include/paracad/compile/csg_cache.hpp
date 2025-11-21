#pragma once

#include <paracad/assembly/schema.hpp>
#include <paracad/csg/csg.hpp>

#include <cstdint>
#include <functional>
#include <list>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <vector>

namespace paracad::compile {

/// Cache key type - 64-bit content hash
using CSGCacheKey = uint64_t;

/// Compute content hash for a CSGNode subtree (recursive)
/// This excludes the node's own transform but INCLUDES children's transforms
/// because children's transforms affect the final geometry of operations
/// @param node The node to hash
/// @return 64-bit content hash
CSGCacheKey computeCSGNodeHash(const assembly::CSGNode& node);

/// Thread-safe LRU cache for CSG build results
/// Caches CSG objects (containing Manifold) directly - no polygon conversion needed
class CSGCache {
public:
    CSGCache() = default;
    ~CSGCache() = default;

    // Non-copyable, non-movable (owns mutex)
    CSGCache(const CSGCache&) = delete;
    CSGCache& operator=(const CSGCache&) = delete;
    CSGCache(CSGCache&&) = delete;
    CSGCache& operator=(CSGCache&&) = delete;

    /// Look up cached CSG by key
    /// @param key Content hash
    /// @return Cached CSG if found, nullopt if miss
    std::optional<csg::CSG> get(CSGCacheKey key);

    /// Store CSG in cache
    /// @param key Content hash
    /// @param csgObj CSG to cache (will be copied)
    void put(CSGCacheKey key, const csg::CSG& csgObj);

    /// Set maximum memory usage (triggers LRU eviction when exceeded)
    /// @param bytes Maximum memory in bytes (default 512 MB)
    void setMaxMemory(size_t bytes);

    /// Clear all cached entries
    void clear();

    /// Reset hit/miss statistics
    void resetStats();

    // Statistics (thread-safe reads)
    size_t hits() const { return m_hits; }
    size_t misses() const { return m_misses; }
    size_t entryCount() const;
    size_t memoryUsage() const { return m_currentMemory; }
    size_t maxMemory() const { return m_maxMemory; }

    /// Get cache hit rate as percentage (0-100)
    double hitRate() const;

private:
    mutable std::mutex m_mutex;

    // Main cache storage - stores CSG objects directly
    std::unordered_map<CSGCacheKey, csg::CSG> m_entries;

    // LRU tracking: front = most recently used
    std::list<CSGCacheKey> m_lruList;
    std::unordered_map<CSGCacheKey, std::list<CSGCacheKey>::iterator> m_lruMap;

    // Memory tracking
    std::unordered_map<CSGCacheKey, size_t> m_memoryCosts;
    size_t m_maxMemory = 512 * 1024 * 1024;  // 512 MB default
    size_t m_currentMemory = 0;

    // Statistics
    size_t m_hits = 0;
    size_t m_misses = 0;

    /// Evict least-recently-used entries until under memory limit
    void evictLRU();

    /// Estimate memory usage of a CSG object (based on triangle count)
    static size_t estimateMemory(const csg::CSG& csgObj);

    /// Move key to front of LRU list (most recently used)
    void touchLRU(CSGCacheKey key);

    /// Remove key from LRU tracking
    void removeLRU(CSGCacheKey key);

    /// Add key to front of LRU list
    void addLRU(CSGCacheKey key);
};

// Hash utilities (exposed for testing)
namespace hash_detail {

/// Combine two hash values (FNV-1a style)
inline void hashCombine(uint64_t& seed, uint64_t value) {
    // FNV-1a inspired combining
    seed ^= value + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
}

/// Hash a double with tolerance for floating-point stability
/// Rounds to 6 decimal places before hashing
inline uint64_t hashDouble(double value) {
    // Round to avoid floating-point instability
    // Using 1e6 gives us 6 decimal places of precision
    double rounded = std::round(value * 1e6) / 1e6;
    return std::hash<double>{}(rounded);
}

/// Hash a string
inline uint64_t hashString(const std::string& str) {
    return std::hash<std::string>{}(str);
}

/// Hash a Transform matrix (16 doubles)
uint64_t hashTransform(const assembly::Transform& transform);

/// Hash a params map
uint64_t hashParams(const std::map<std::string,
    std::variant<double, int, std::vector<double>>>& params);

} // namespace hash_detail

} // namespace paracad::compile
