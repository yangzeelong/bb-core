#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <utility>

namespace bbcore {

// Block-based bump allocator. Memory is carved out of heap blocks in LIFO
// order (the newest block is filled first); a request larger than the block
// size gets its own block. Nothing is recycled until reset(), which destroys
// the objects registered through create() in reverse creation order and then
// releases every block, after which the arena is usable again.
class Arena {
public:
    explicit Arena(std::size_t blockSize = 4096)
        : m_head(nullptr), m_destructors(nullptr), m_blockSize(blockSize == 0 ? 1 : blockSize),
          m_blockCount(0), m_bytesAllocated(0) {}

    ~Arena() { reset(); }

    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;
    Arena(Arena&&) = delete;
    Arena& operator=(Arena&&) = delete;

    // Returns storage aligned to `alignment` (any positive alignment, typically
    // a power of two, including alignments larger than max_align_t). A
    // zero-sized request still returns a valid aligned address. Throws
    // std::bad_alloc when the underlying block cannot be allocated.
    void* allocate(std::size_t size, std::size_t alignment = alignof(std::max_align_t)) {
        if (alignment == 0) {
            alignment = 1;
        }
        const std::size_t effectiveSize = size == 0 ? 1 : size;
        if (m_head != nullptr) {
            const std::uintptr_t cursor = alignUp(m_head->cursor, alignment);
            if (cursor != 0 && cursor <= m_head->end &&
                effectiveSize <= m_head->end - cursor) {
                m_head->cursor = cursor + effectiveSize;
                m_bytesAllocated += size;
                return reinterpret_cast<void*>(cursor);
            }
        }
        Block* block = createBlock(effectiveSize, alignment);
        void* result = reinterpret_cast<void*>(block->cursor);
        block->cursor += effectiveSize;
        m_bytesAllocated += size;
        return result;
    }

    // Constructs a T in the arena and registers its destructor so reset() and
    // the Arena destructor call it in reverse creation order. If T's
    // constructor throws nothing is registered; if registering the destructor
    // throws the object is destroyed before the exception is rethrown. A
    // failed create() still counts its bytes in bytesAllocated(), which tracks
    // requested bytes rather than live objects.
    template <typename T, typename... Args>
    T* create(Args&&... args) {
        void* storage = allocate(sizeof(T), alignof(T));
        T* object = ::new (storage) T(std::forward<Args>(args)...);
        try {
            registerDestructor(object, &destroyObject<T>);
        } catch (...) {
            object->~T();
            throw;
        }
        return object;
    }

    // Destroys every object registered through create() (most recent first) and
    // releases all blocks. The arena stays usable afterwards.
    void reset() noexcept {
        DestructorNode* node = m_destructors;
        m_destructors = nullptr;
        while (node != nullptr) {
            DestructorNode* next = node->next;
            node->destroy(node->object);
            node = next;
        }
        Block* block = m_head;
        m_head = nullptr;
        while (block != nullptr) {
            Block* next = block->next;
            ::operator delete(static_cast<void*>(block));
            block = next;
        }
        m_blockCount = 0;
        m_bytesAllocated = 0;
    }

    // Number of heap blocks currently owned by the arena.
    std::size_t blockCount() const noexcept { return m_blockCount; }

    // Total number of bytes requested through allocate() since construction or
    // the last reset().
    std::size_t bytesAllocated() const noexcept { return m_bytesAllocated; }

private:
    struct Block {
        Block* next;
        std::uintptr_t cursor;
        std::uintptr_t end;
    };

    struct DestructorNode {
        DestructorNode* next;
        void (*destroy)(void*);
        void* object;
    };

    template <typename T>
    static void destroyObject(void* object) {
        static_cast<T*>(object)->~T();
    }

    // Works for any positive alignment, not only powers of two. Returns 0 when
    // rounding up would overflow uintptr_t.
    static std::uintptr_t alignUp(std::uintptr_t value, std::size_t alignment) noexcept {
        const std::uintptr_t step = static_cast<std::uintptr_t>(alignment);
        if (step == 0) {
            return 0;
        }
        const std::uintptr_t remainder = value % step;
        if (remainder == 0) {
            return value;
        }
        const std::uintptr_t delta = step - remainder;
        if (delta > (std::numeric_limits<std::uintptr_t>::max)() - value) {
            return 0;
        }
        return value + delta;
    }

    Block* createBlock(std::size_t size, std::size_t alignment) {
        const std::size_t capacity = size > m_blockSize ? size : m_blockSize;
        const std::size_t extra = alignment > 1 ? alignment - 1 : 0;
        const std::size_t maxSize = (std::numeric_limits<std::size_t>::max)();
        // The extra (alignment - 1) bytes let the payload be aligned to
        // `alignment` even when it is larger than max_align_t.
        if (capacity > maxSize - sizeof(Block)) {
            throw std::bad_alloc();
        }
        if (extra > maxSize - sizeof(Block) - capacity) {
            throw std::bad_alloc();
        }
        const std::size_t total = sizeof(Block) + extra + capacity;
        void* raw = ::operator new(total);
        Block* block = static_cast<Block*>(raw);
        const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(block);
        const std::uintptr_t headerEnd = base + sizeof(Block);
        if (headerEnd < base) {
            ::operator delete(raw);
            throw std::bad_alloc();
        }
        const std::uintptr_t payload = alignUp(headerEnd, alignment == 0 ? 1 : alignment);
        const std::uintptr_t maxAddress = (std::numeric_limits<std::uintptr_t>::max)();
        if (payload == 0 || payload < headerEnd || capacity > maxAddress - payload) {
            ::operator delete(raw);
            throw std::bad_alloc();
        }
        block->next = m_head;
        block->cursor = payload;
        block->end = payload + capacity;
        m_head = block;
        ++m_blockCount;
        return block;
    }

    void registerDestructor(void* object, void (*destroy)(void*)) {
        DestructorNode* node =
            static_cast<DestructorNode*>(allocate(sizeof(DestructorNode), alignof(DestructorNode)));
        node->destroy = destroy;
        node->object = object;
        node->next = m_destructors;
        m_destructors = node;
    }

    Block* m_head;
    DestructorNode* m_destructors;
    std::size_t m_blockSize;
    std::size_t m_blockCount;
    std::size_t m_bytesAllocated;
};

} // namespace bbcore
