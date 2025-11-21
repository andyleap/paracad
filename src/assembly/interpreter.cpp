#include <paracad/assembly/interpreter.hpp>
#include <paracad/compile/csg_cache.hpp>

namespace paracad::assembly {

csg::CSG Interpreter::buildCSG(const CSGNode& node, CSGProgressCallback progressCallback,
                                compile::CSGCache* cache) {
    CSGBuildState state;
    state.totalNodes = countCSGNodes(node);
    state.callback = progressCallback;
    state.cache = cache;

    csg::CSG result = buildCSGRecursiveWithProgress(node, state);

    // Apply transform if present (unless cancelled)
    if (!state.cancelled && node.transform) {
        result = applyTransform(result, *node.transform);
    }

    return result;
}

csg::CSG Interpreter::buildCSGRecursiveWithProgress(const CSGNode& node, CSGBuildState& state) {
    // Check if cancelled
    if (state.cancelled) {
        return csg::CSG();
    }

    // Try cache lookup if cache is available
    if (state.cache) {
        compile::CSGCacheKey key = compile::computeCSGNodeHash(node);
        auto cached = state.cache->get(key);
        if (cached) {
            // Cache hit! Skip all nodes in this subtree for progress
            size_t subtreeSize = countCSGNodes(node);
            state.nodesProcessed += subtreeSize;

            // Report progress for the cache hit
            if (state.callback) {
                std::string nodeDesc = node.primitive.empty() ? node.operation : node.primitive;
                if (!state.callback(state.nodesProcessed, state.totalNodes, "cached: " + nodeDesc)) {
                    state.cancelled = true;
                }
            }

            return *cached;
        }

        // Cache miss - build and cache the result
        csg::CSG result = buildCSGRecursiveWithProgressImpl(node, state);

        if (!state.cancelled) {
            state.cache->put(key, result);
        }

        return result;
    }

    // No cache - use non-caching implementation
    return buildCSGRecursiveWithProgressImpl(node, state);
}

} // namespace paracad::assembly
