/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_RollupCache_inl_
#define _WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_RollupCache_inl_ 1

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */

namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::IntegratedModel::Private_ {

    /*
     ********************************************************************************
     ******************* IntegratedModel::Private_::RollupCache *********************
     ********************************************************************************
     */
    template <typename ROLLUP>
    ROLLUP RollupCache<ROLLUP>::LookupValue (Time::DurationSeconds allowedStaleness, const function<bool (const ROLLUP&)>& isCurrent,
                                             const function<ROLLUP ()>& make)
    {
        auto lookup = [&] () -> optional<ROLLUP> {
            optional<ROLLUP> last = fLast_.Lookup (allowedStaleness);
            return last and isCurrent (*last) ? last : nullopt;
        };
        if (optional<ROLLUP> last = lookup ()) {
            return *last;
        }
        [[maybe_unused]] lock_guard making{fMaking_};
        if (optional<ROLLUP> last = lookup ()) {
            return *last; // made by another thread while this one waited
        }
        ROLLUP result = make ();
        Ensure (isCurrent (result));
        fLast_.Add (result);
        return result;
    }

}

#endif /*_WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_RollupCache_inl_*/
