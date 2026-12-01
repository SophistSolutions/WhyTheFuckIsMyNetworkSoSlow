/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _WhyTheFuckIsMyNetworkSoSlow_BackendApp_Common_SynchronizedTimedCache_inl_
#define _WhyTheFuckIsMyNetworkSoSlow_BackendApp_Common_SynchronizedTimedCache_inl_ 1

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */

namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::Common {

#if qStroika_Version_FullVersion <= Stroika_Make_FULL_VERSION(3, 0, qStroika_Version_Stage_Dev, 25, 1)
    /*
     ********************************************************************************
     ************** SynchronizedTimedCache<KEY, VALUE> (keyed) **********************
     ********************************************************************************
     */
    template <typename KEY, typename VALUE>
    inline SynchronizedTimedCache<KEY, VALUE>::SynchronizedTimedCache (TimeStampDifferenceType maxAge)
        : fCache_{maxAge}
    {
    }
    template <typename KEY, typename VALUE>
    inline std::optional<VALUE> SynchronizedTimedCache<KEY, VALUE>::Lookup (const KEY& key) const
    {
        return fCache_.Lookup (key); // the const overload: a shared lock, and it erases nothing
    }
    template <typename KEY, typename VALUE>
    inline void SynchronizedTimedCache<KEY, VALUE>::Add (const KEY& key, const VALUE& value)
    {
        fCache_.Add (key, value); // an exclusive lock
    }
    template <typename KEY, typename VALUE>
    template <Stroika::Foundation::Common::invocable_r<VALUE, KEY> CACHE_FILLER_T>
    VALUE SynchronizedTimedCache<KEY, VALUE>::LookupValue (const KEY& key, CACHE_FILLER_T&& cacheFiller)
    {
        if (std::optional<VALUE> o = Lookup (key)) {
            return *o;
        }
        VALUE v = std::forward<CACHE_FILLER_T> (cacheFiller) (key);
        Add (key, v);
        return v;
    }

    /*
     ********************************************************************************
     ************** SynchronizedTimedCache<void, VALUE> (keyless) *******************
     ********************************************************************************
     */
    template <typename VALUE>
    template <Stroika::Foundation::Common::invocable_r<VALUE> CACHE_FILLER_T>
    VALUE SynchronizedTimedCache<void, VALUE>::LookupValue (TimeStampDifferenceType maxAge, CACHE_FILLER_T&& cacheFiller)
    {
        {
            std::lock_guard critSec{fMutex_};
            if (std::optional<VALUE> o = fCache_.Lookup (maxAge)) {
                return *o;
            }
        }
        VALUE v = std::forward<CACHE_FILLER_T> (cacheFiller) ();
        Add (v);
        return v;
    }
    template <typename VALUE>
    inline void SynchronizedTimedCache<void, VALUE>::Add (const VALUE& value)
    {
        std::lock_guard critSec{fMutex_};
        fCache_.Add (value);
    }
#endif

}

#endif /*_WhyTheFuckIsMyNetworkSoSlow_BackendApp_Common_SynchronizedTimedCache_inl_*/
