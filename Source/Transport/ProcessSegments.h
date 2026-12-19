/*
  ==============================================================================
    ProcessSegments.h
    Named shared blocks that live in this process, for a sandboxed host.

    A sandboxed macOS app (GarageBand) may open POSIX shared memory only under
    an app group the app itself holds, which a plugin can't add. An Audio
    Unit runs inside the host's process, though, so Scope's Pre and Post there
    share one process and one copy of this binary. Under the sandbox,
    SharedRegion opens its segments from this store instead: the same names,
    sizes and zeroed start, and each kept for the life of the process, as a
    POSIX name is never unlinked. Everything above SharedRegion is unchanged.
  ==============================================================================
*/

#pragma once

#include <atomic>
#include <cstddef>
#include <cstring>
#include <map>
#include <memory>
#include <new>
#include <string>
#include <JuceHeader.h>

namespace scope
{

class ProcessSegments
{
public:
    // Whether this process's segments are its own: true under the macOS app
    // sandbox, false anywhere else. Decided once per process, so every Scope
    // in it agrees. Tests may force it (ScopedUse).
    static bool inUse()
    {
        const int forced = forcedUse().load (std::memory_order_acquire);
        if (forced != kAuto) return forced == kOn;
        static const bool sandboxed = hostIsSandboxed();
        return sandboxed;
    }

    // The block named `name`, at least `bytes` long and zeroed when made.
    // `created` says whether this call made it. Null if one of that name is
    // already here but smaller, as a short POSIX segment is refused.
    static void* open (const juce::String& name, size_t bytes, bool& created)
    {
        auto& s = store();
        const juce::ScopedLock sl (s.lock);
        auto it = s.blocks.find (name.toStdString());
        created = it == s.blocks.end();
        if (created)
            it = s.blocks.emplace (name.toStdString(), Block (bytes)).first;
        return it->second.size >= bytes ? it->second.data.get() : nullptr;
    }

    // The block named `name` if it is here and at least `bytes` long; never
    // makes one.
    static const void* find (const juce::String& name, size_t bytes)
    {
        auto& s = store();
        const juce::ScopedLock sl (s.lock);
        const auto it = s.blocks.find (name.toStdString());
        return it != s.blocks.end() && it->second.size >= bytes ? it->second.data.get() : nullptr;
    }

    // Tests: forces the store on or off while it lives.
    struct ScopedUse
    {
        explicit ScopedUse (bool on) : previous (forcedUse().exchange (on ? kOn : kOff)) {}
        ~ScopedUse() { forcedUse().store (previous); }
        ScopedUse (const ScopedUse&) = delete;
        ScopedUse& operator= (const ScopedUse&) = delete;
        const int previous;
    };

    // Whether the host process holds the app sandbox entitlement: JUCE's
    // answer, the one its save dialog goes by too.
    static bool hostIsSandboxed()
    {
       #if JUCE_MAC
        return juce::SystemStats::isAppSandboxEnabled();
       #else
        return false;
       #endif
    }

private:
    enum : int { kAuto = -1, kOff = 0, kOn = 1 };

    // Aligned as the shared headers are (alignas (64)), and zeroed, as a new
    // system segment is.
    static constexpr std::align_val_t kAlign { 64 };
    struct Free { void operator() (std::byte* p) const { ::operator delete (p, kAlign); } };
    struct Block
    {
        explicit Block (size_t bytes)
            : data (static_cast<std::byte*> (::operator new (bytes, kAlign))), size (bytes)
        {
            std::memset (data.get(), 0, bytes);
        }
        std::unique_ptr<std::byte, Free> data;
        size_t size;
    };
    struct Store
    {
        juce::CriticalSection lock;
        std::map<std::string, Block> blocks;
    };

    // Never destroyed: an audio thread or a late destructor may still write
    // to a block while the binary's statics are torn down at quit.
    static Store& store() { static Store& s = *new Store; return s; }
    static std::atomic<int>& forcedUse() { static std::atomic<int> f { kAuto }; return f; }
};

} // namespace scope
