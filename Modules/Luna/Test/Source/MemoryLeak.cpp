/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file MemoryLeak.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_TEST_API LUNA_EXPORT
#include "../MemoryLeak.hpp"
#include "../Assertion.hpp"
#include "../Formatter.hpp"
#include <Luna/Runtime/Profiler.hpp>
#include <Luna/Runtime/Runtime.hpp>
#include <Luna/Runtime/SpinLock.hpp>
#include <cstdlib>
#include <cstring>

namespace Luna
{
    namespace Test
    {
        namespace
        {
            struct AllocationEntry
            {
                void* ptr = nullptr;
                usize size = 0;
                bool occupied = false;
                bool tombstone = false;
            };

            struct MemoryLeakTracker
            {
                SpinLock lock;
                bool active = false;
                usize handler_id = 0;
                bool registered = false;
                usize total_allocations = 0;
                usize total_deallocations = 0;
                usize live_allocations = 0;
                usize live_bytes = 0;
                AllocationEntry* table = nullptr;
                usize capacity = 0;
                usize used_slots = 0;

                static usize hash_ptr(void* ptr)
                {
                    usize v = reinterpret_cast<usize>(ptr);
                    v ^= v >> 16;
                    v *= static_cast<usize>(0x7FEB352D);
                    v ^= v >> 15;
                    return v;
                }

                void rehash(usize new_capacity)
                {
                    AllocationEntry* new_table = static_cast<AllocationEntry*>(std::calloc(new_capacity, sizeof(AllocationEntry)));
                    if(!new_table) return;
                    usize mask = new_capacity - 1;
                    usize new_used = 0;
                    for(usize i = 0; i < capacity; ++i)
                    {
                        if(table[i].occupied)
                        {
                            usize idx = hash_ptr(table[i].ptr) & mask;
                            while(new_table[idx].occupied)
                            {
                                idx = (idx + 1) & mask;
                            }
                            new_table[idx].ptr = table[i].ptr;
                            new_table[idx].size = table[i].size;
                            new_table[idx].occupied = true;
                            new_table[idx].tombstone = false;
                            ++new_used;
                        }
                    }
                    if(table) std::free(table);
                    table = new_table;
                    capacity = new_capacity;
                    used_slots = new_used;
                }

                void insert(void* ptr, usize size)
                {
                    if(!ptr) return;
                    if(!table || (used_slots + 1) * 10 >= capacity * 7)
                    {
                        usize next_cap = capacity == 0 ? 128 : (live_allocations * 2 >= capacity ? capacity * 2 : capacity);
                        rehash(next_cap);
                    }
                    if(!table) return;
                    usize mask = capacity - 1;
                    usize idx = hash_ptr(ptr) & mask;
                    usize first_tombstone = capacity;
                    while(table[idx].occupied || table[idx].tombstone)
                    {
                        if(table[idx].occupied && table[idx].ptr == ptr)
                        {
                            live_bytes -= table[idx].size;
                            table[idx].size = size;
                            live_bytes += size;
                            return;
                        }
                        if(table[idx].tombstone && first_tombstone == capacity)
                        {
                            first_tombstone = idx;
                        }
                        idx = (idx + 1) & mask;
                    }
                    usize dst = first_tombstone != capacity ? first_tombstone : idx;
                    if(!table[dst].tombstone) ++used_slots;
                    table[dst].ptr = ptr;
                    table[dst].size = size;
                    table[dst].occupied = true;
                    table[dst].tombstone = false;
                    ++live_allocations;
                    live_bytes += size;
                }

                void erase(void* ptr)
                {
                    if(!ptr || !table || capacity == 0) return;
                    usize mask = capacity - 1;
                    usize idx = hash_ptr(ptr) & mask;
                    while(table[idx].occupied || table[idx].tombstone)
                    {
                        if(table[idx].occupied && table[idx].ptr == ptr)
                        {
                            live_bytes -= table[idx].size;
                            --live_allocations;
                            table[idx].ptr = nullptr;
                            table[idx].size = 0;
                            table[idx].occupied = false;
                            table[idx].tombstone = true;
                            return;
                        }
                        idx = (idx + 1) & mask;
                    }
                }

                MemoryLeakStats stats()
                {
                    LockGuard guard(lock);
                    MemoryLeakStats s;
                    s.leaked_allocations = live_allocations;
                    s.leaked_bytes = live_bytes;
                    s.total_allocations = total_allocations;
                    s.total_deallocations = total_deallocations;
                    return s;
                }

                ~MemoryLeakTracker()
                {
                    if(table)
                    {
                        std::free(table);
                        table = nullptr;
                    }
                }
            };

#ifdef LUNA_MEMORY_PROFILER_ENABLED
            static void on_profiler_event(MemoryLeakTracker* tracker, const ProfilerEvent& event)
            {
                if(!tracker || !event.data) return;
                if(event.id == ProfilerEventId::MEMORY_ALLOCATE)
                {
                    const auto* data = static_cast<const ProfilerEventData::MemoryAllocate*>(event.data);
                    LockGuard guard(tracker->lock);
                    if(!tracker->active) return;
                    ++tracker->total_allocations;
                    tracker->insert(data->ptr, data->size);
                }
                else if(event.id == ProfilerEventId::MEMORY_DEALLOCATE)
                {
                    const auto* data = static_cast<const ProfilerEventData::MemoryDeallocate*>(event.data);
                    LockGuard guard(tracker->lock);
                    if(!tracker->active) return;
                    ++tracker->total_deallocations;
                    tracker->erase(data->ptr);
                }
            }
#endif
        }

        bool ScopedMemoryLeakCheck::is_profiler_enabled()
        {
#ifdef LUNA_MEMORY_PROFILER_ENABLED
            return true;
#else
            return false;
#endif
        }

        ScopedMemoryLeakCheck::ScopedMemoryLeakCheck(bool fail_on_leak, const c8* file, u32 line) :
            m_file(file),
            m_line(line),
            m_fail_on_leak(fail_on_leak),
            m_finished(false)
        {
#ifdef LUNA_MEMORY_PROFILER_ENABLED
            if(Luna::is_initialized())
            {
                void* mem = std::malloc(sizeof(MemoryLeakTracker));
                if(mem)
                {
                    MemoryLeakTracker* tracker = new (mem) MemoryLeakTracker();
                    tracker->active = true;
                    tracker->handler_id = register_profiler_callback([tracker](const ProfilerEvent& event) {
                        on_profiler_event(tracker, event);
                    });
                    tracker->registered = true;
                    m_tracker = tracker;
                }
            }
#endif
        }

        ScopedMemoryLeakCheck::~ScopedMemoryLeakCheck()
        {
            if(!m_finished)
            {
                finish();
            }
            if(m_tracker)
            {
                MemoryLeakTracker* tracker = static_cast<MemoryLeakTracker*>(m_tracker);
                tracker->~MemoryLeakTracker();
                std::free(tracker);
                m_tracker = nullptr;
            }
        }

        MemoryLeakStats ScopedMemoryLeakCheck::snapshot() const
        {
            if(!m_tracker) return MemoryLeakStats{};
            return static_cast<MemoryLeakTracker*>(m_tracker)->stats();
        }

        MemoryLeakStats ScopedMemoryLeakCheck::finish()
        {
            if(m_finished) return snapshot();
            m_finished = true;
            MemoryLeakStats stats;
            if(m_tracker)
            {
                MemoryLeakTracker* tracker = static_cast<MemoryLeakTracker*>(m_tracker);
                {
                    LockGuard guard(tracker->lock);
                    tracker->active = false;
                    stats.leaked_allocations = tracker->live_allocations;
                    stats.leaked_bytes = tracker->live_bytes;
                    stats.total_allocations = tracker->total_allocations;
                    stats.total_deallocations = tracker->total_deallocations;
                }
#ifdef LUNA_MEMORY_PROFILER_ENABLED
                if(tracker->registered && Luna::is_initialized())
                {
                    unregister_profiler_callback(tracker->handler_id);
                    tracker->registered = false;
                }
#endif
            }
            if(m_fail_on_leak && stats.leaked_allocations > 0)
            {
                TestString msg;
                append_formatted(msg, "Detected %zu leaked allocation(s) (%zu byte(s)).",
                    stats.leaked_allocations, stats.leaked_bytes);
                record_failure(
                    FailureKind::memory_leak,
                    m_file ? m_file : "",
                    m_line,
                    "memory_leak_check",
                    msg.c_str());
            }
            return stats;
        }

        void ScopedMemoryLeakCheck::dismiss()
        {
            m_fail_on_leak = false;
            finish();
        }
    }
}
