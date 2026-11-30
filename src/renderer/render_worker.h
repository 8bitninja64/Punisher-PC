// Render worker (PUNISHER_RENDER_WORKER=1): the executor's renderer calls run,
// in order, on a thread of their own instead of the pushbuffer walk's thread.
//
// The walk thread is the frame-rate limit, and about a quarter of its time was
// renderer work (draw packing, texture and target lookups, syncs) that does not
// decide anything the walk needs. Here each such call is copied -- every
// borrowed pointer deep-copied into the slot's own buffer -- into a
// single-producer/single-consumer ring and run by the worker under the same
// renderer lock. Calls whose result the walk needs (sync, zpass, copies, the
// first draw of each program) wait for the worker. Slots keep their buffers,
// so the steady state allocates nothing.
#pragma once
#include <windows.h>
#include <atomic>
#include <cstring>
#include <vector>
#pragma comment(lib, "Synchronization.lib")
extern "C" {
#include "nv2a_backend.h"
}

namespace render_worker {

enum Kind : uint32_t {
    Draw, Clear, Program, Fixed, Flip, Submit, Sync, PresentSync, Zpass,
    Release, Event, DrainReleases, PrepareCopy, NoteWrite, Present, Report
};

struct Item {
    Kind kind{};
    uint32_t args[4]{};
    int expect = 0;          // Program/Fixed: 1 predicted accepted, -1 learn (caller waits)
    int result = 0;          // written by the worker
    Nv2aSurface s{};
    Nv2aBatch b{};
    Nv2aRenderState state{}, rs{};
    Nv2aCombiner combiner{};
    Nv2aTexture texture{}, textures[4]{};
    Nv2aProgramBatch p{};
    Nv2aFixedBatch f{};
    std::vector<unsigned char> blob;
    uint64_t fp[6]{};       // PUNISHER_RENDER_WORKER_VERIFY fingerprint at enqueue
};

// Offsets in a slot's buffer, 16-byte aligned.
struct Layout {
    size_t size = 0;
    size_t add(size_t bytes) { size_t at = (size + 15) & ~size_t(15); size = at + bytes; return at; }
};

// Deep copy of a batch's render state. Vertices (plain draws only) go in the
// buffer at vertex_at, which the caller reserved.
inline void copy_batch(Item &it, const Nv2aBatch &b) {
    it.b = b;
    it.b.vertices = nullptr;
    if (b.state) { it.state = *b.state; it.b.state = &it.state; }
    if (b.combiner) { it.combiner = *b.combiner; it.b.combiner = &it.combiner; }
    if (b.textures) { std::memcpy(it.textures, b.textures, sizeof it.textures); it.b.textures = it.textures; }
    if (b.texture) {
        if (b.textures && b.texture >= b.textures && b.texture < b.textures + 4)
            it.b.texture = it.textures + (b.texture - b.textures);
        else { it.texture = *b.texture; it.b.texture = &it.texture; }
    }
}

class Ring {
public:
    static constexpr uint64_t N = 1024;
    std::vector<Item> items = std::vector<Item>(N);
    std::atomic<uint64_t> head{0}, tail{0};
    std::atomic<uint32_t> consumer_waiting{0}, producer_waiting{0};

    // Producer: the next free slot (waits while the worker is a full ring behind).
    Item &reserve() {
        uint64_t h = head.load(std::memory_order_relaxed);
        if (h - tail.load(std::memory_order_acquire) >= N) wait_done(h - N);
        return items[h % N];
    }
    // Producer: hand the reserved slot over; returns its id.
    uint64_t publish() {
        uint64_t id = head.load(std::memory_order_relaxed);
        head.store(id + 1, std::memory_order_seq_cst);
        if (consumer_waiting.load(std::memory_order_seq_cst)) WakeByAddressSingle(&head);
        return id;
    }
    // Producer: wait until the worker has finished item `id`.
    void wait_done(uint64_t id) {
        for (unsigned spin = 0; tail.load(std::memory_order_acquire) <= id; ++spin) {
            if (spin < 256) { YieldProcessor(); continue; }
            producer_waiting.store(1, std::memory_order_seq_cst);
            uint64_t t = tail.load(std::memory_order_seq_cst);
            if (t <= id) WaitOnAddress(&tail, &t, sizeof t, 1);
            producer_waiting.store(0, std::memory_order_relaxed);
        }
    }
    // Consumer: the next item, or nullptr after `idle` (called when empty).
    template <class Idle> Item *next(Idle &&idle) {
        uint64_t t = tail.load(std::memory_order_relaxed);
        if (head.load(std::memory_order_acquire) != t) return &items[t % N];
        // Spin a little first: the walk usually queues more within microseconds,
        // and waking a sleeping worker costs a system call per item.
        for (unsigned spin = 0; spin < 4000; ++spin) {
            if (head.load(std::memory_order_acquire) != t) return &items[t % N];
            YieldProcessor();
        }
        idle();
        consumer_waiting.store(1, std::memory_order_seq_cst);
        if (head.load(std::memory_order_seq_cst) == t) WaitOnAddress(&head, &t, sizeof t, 1);
        consumer_waiting.store(0, std::memory_order_relaxed);
        return nullptr;
    }
    void done() {
        tail.store(tail.load(std::memory_order_relaxed) + 1, std::memory_order_seq_cst);
        if (producer_waiting.load(std::memory_order_seq_cst)) WakeByAddressAll(&tail);
    }
};

} // namespace render_worker
