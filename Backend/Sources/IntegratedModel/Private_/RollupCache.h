/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_RollupCache_h_
#define _WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_RollupCache_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include <functional>
#include <mutex>
#include <optional>

#include "Stroika/Foundation/Cache/TimedCache.h"
#include "Stroika/Foundation/Time/Realtime.h"

/**
 */
namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::IntegratedModel::Private_ {

    using namespace std;

    using namespace Stroika::Foundation;

    /**
     *  \brief The last rollup made of one kind - ROLLUP, e.g. RolledUpDevices - for the callers of its GetCached ()
     *
     *  Making a rollup can take long - over a minute for the first one after WTF starts, in a Debug build with a big database. So
     *  only one is made at a time: callers that need a new one meanwhile wait for it, and use it.
     *
     *  TimedCache's own way to do that, kHoldWriteLockDuringCacheFill, does not suit here: with it, callers wait even where the
     *  last rollup is new enough for them, and it knows only a rollup's age, not whether user settings changed since (isCurrent).
     *
     *  Once Stroika #1393 is fixed, a SynchronizedTimedCache and its Invalidate () can replace this class.
     *
     *  \note   Making a rollup can use the cache of another kind, but only in this order, or two threads could deadlock:
     *          devices, then networks, then network interfaces.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     */
    template <typename ROLLUP>
    class RollupCache {
    public:
        /**
         *  The last rollup made, if it is no older than allowedStaleness and isCurrent (it) - else a new one, from make, which
         *  must return one that isCurrent.
         */
        nonvirtual ROLLUP LookupValue (Time::DurationSeconds allowedStaleness, const function<bool (const ROLLUP&)>& isCurrent,
                                       const function<ROLLUP ()>& make);

    private:
        Cache::SynchronizedTimedCache<void, ROLLUP> fLast_;
        mutex                                       fMaking_; // held while making one
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "RollupCache.inl"

#endif /*_WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_RollupCache_h_*/
