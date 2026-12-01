/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _WhyTheFuckIsMyNetworkSoSlow_BackendApp_Common_SynchronizedTimedCache_h_
#define _WhyTheFuckIsMyNetworkSoSlow_BackendApp_Common_SynchronizedTimedCache_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include <mutex>
#include <optional>

#include "Stroika/Foundation/Cache/TimedCache.h"
#include "Stroika/Foundation/Common/StroikaVersion.h"

/**
 *  Stroika's Cache::SynchronizedTimedCache, without two races Stroika 3.0d25 has (both fixed for 3.0d26):
 *      o   https://github.com/SophistSolutions/Stroika/issues/1305 - the keyless Lookup (maxAge) reads the cached value
 *          with no lock, while another thread's Add stores one
 *      o   https://github.com/SophistSolutions/Stroika/issues/1306 - the non-const keyed Lookup (key) erases an expired
 *          entry under a shared lock, so two threads can erase it at once
 *
 *  With a later Stroika, this is Stroika's own: once WTF is past 3.0d25, use Cache::SynchronizedTimedCache again and delete
 *  this file.
 */

namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::Common {

#if qStroika_Version_FullVersion <= Stroika_Make_FULL_VERSION(3, 0, qStroika_Version_Stage_Dev, 25, 1)
    /**
     *  Keyed: LookupValue looks up through the const Lookup (key), which leaves an expired entry alone; Add replaces it.
     */
    template <typename KEY, typename VALUE>
    class SynchronizedTimedCache {
    private:
        using StroikaCache_ = Stroika::Foundation::Cache::SynchronizedTimedCache<KEY, VALUE>;

    public:
        using TimeStampDifferenceType = typename StroikaCache_::TimeStampDifferenceType;

    public:
        explicit SynchronizedTimedCache (TimeStampDifferenceType maxAge);

    public:
        nonvirtual std::optional<VALUE> Lookup (const KEY& key) const;

    public:
        nonvirtual void Add (const KEY& key, const VALUE& value);

    public:
        template <Stroika::Foundation::Common::invocable_r<VALUE, KEY> CACHE_FILLER_T>
        nonvirtual VALUE LookupValue (const KEY& key, CACHE_FILLER_T&& cacheFiller);

    private:
        StroikaCache_ fCache_;
    };

    /**
     *  Keyless: fMutex_ is held around Lookup (maxAge) and Add, not across the fill - a fill may look up another such cache
     *  (https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/23).
     */
    template <typename VALUE>
    class SynchronizedTimedCache<void, VALUE> {
    private:
        using StroikaCache_ = Stroika::Foundation::Cache::SynchronizedTimedCache<void, VALUE>;

    public:
        using TimeStampDifferenceType = typename StroikaCache_::TimeStampDifferenceType;

    public:
        template <Stroika::Foundation::Common::invocable_r<VALUE> CACHE_FILLER_T>
        nonvirtual VALUE LookupValue (TimeStampDifferenceType maxAge, CACHE_FILLER_T&& cacheFiller);

    public:
        nonvirtual void Add (const VALUE& value);

    private:
        std::mutex    fMutex_;
        StroikaCache_ fCache_;
    };
#else
    template <typename KEY, typename VALUE>
    using SynchronizedTimedCache = Stroika::Foundation::Cache::SynchronizedTimedCache<KEY, VALUE>;
#endif

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "SynchronizedTimedCache.inl"

#endif /*_WhyTheFuckIsMyNetworkSoSlow_BackendApp_Common_SynchronizedTimedCache_h_*/
