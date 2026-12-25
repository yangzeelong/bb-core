#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace bbcore {

// Disjoint-set forest (union-find) over the indices 0..count-1, using union by
// rank plus path compression. find() is iterative, so a long chain can never
// overflow the stack, and it is amortised near O(1) after compression.
class UnionFind {
public:
    using size_type = std::size_t;

    // Every index starts in its own singleton set.
    explicit UnionFind(size_type count) : m_parent(count), m_rank(count, 0), m_count(count) {
        for (size_type index = 0; index < count; ++index) {
            m_parent[index] = index;
        }
    }

    // Returns the representative of the set holding index and compresses the
    // path on the way. Precondition: index < size().
    size_type find(size_type index) {
        assert(index < m_parent.size());
        size_type root = index;
        while (m_parent[root] != root) {
            root = m_parent[root];
        }
        while (m_parent[index] != root) {
            const size_type next = m_parent[index];
            m_parent[index] = root;
            index = next;
        }
        return root;
    }

    // Const overload: returns the representative without compressing the path,
    // so it is safe to call through a const reference (and on a shared
    // instance). Precondition: index < size().
    size_type find(size_type index) const {
        assert(index < m_parent.size());
        size_type root = index;
        while (m_parent[root] != root) {
            root = m_parent[root];
        }
        return root;
    }

    // Merges the sets holding a and b. Returns false when they were already
    // connected (nothing changes in that case).
    bool unite(size_type a, size_type b) {
        size_type rootA = find(a);
        size_type rootB = find(b);
        if (rootA == rootB) {
            return false;
        }
        if (m_rank[rootA] < m_rank[rootB]) {
            const size_type tmp = rootA;
            rootA = rootB;
            rootB = tmp;
        }
        m_parent[rootB] = rootA;
        if (m_rank[rootA] == m_rank[rootB]) {
            ++m_rank[rootA];
        }
        --m_count;
        return true;
    }

    bool connected(size_type a, size_type b) { return find(a) == find(b); }
    bool connected(size_type a, size_type b) const { return find(a) == find(b); }

    // Number of disjoint sets currently present.
    size_type count() const noexcept { return m_count; }

    // Number of elements the structure was built for.
    size_type size() const noexcept { return m_parent.size(); }

private:
    std::vector<size_type> m_parent;
    std::vector<std::uint8_t> m_rank;
    size_type m_count;
};

} // namespace bbcore
