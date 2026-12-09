/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2021.  All rights reserved
 */
#ifndef _WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_RolledUpNetworks_h_
#define _WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_RolledUpNetworks_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include <optional>

#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Time/Realtime.h"

#include "../../WebServices/Model.h"

#include "DBAccess.h"
#include "RolledUpNetworkInterfaces.h"

/**
 */
namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::IntegratedModel::Private_ {

    using namespace std;

    using namespace Stroika::Foundation;
    using Stroika::Foundation::Common::GUID;
    using Stroika::Foundation::Containers::Mapping;
    using Stroika::Foundation::Containers::Sequence;
    using Stroika::Foundation::Containers::Set;
    using Stroika::Foundation::Execution::Synchronized;
    using Stroika::Foundation::Traversal::Iterable;

    using WebServices::Model::Network;
    using WebServices::Model::NetworkCollection;

    /**
     *  Data structure representing a copy of currently rolled up networks data (copyable).
     * 
     *  This data MAYBE invalidated due to changes in Network::UserOverridesType settings (even historical database data
     *  cuz changes in rollup rules could cause how the historical data was rolled up to change).
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
     */
    struct RolledUpNetworks {
    public:
        RolledUpNetworks (DBAccess::Mgr* dbAccessMgr, const Iterable<Network>& nets2MergeIn, const Mapping<GUID, DBAccess::NetworkAnchor>& anchors,
                          const Mapping<GUID, Network::UserOverridesType>& userOverrides, const RolledUpNetworkInterfaces& useNetworkInterfaceRollups);
        RolledUpNetworks (const RolledUpNetworks&)            = default;
        RolledUpNetworks (RolledUpNetworks&&)                 = default;
        RolledUpNetworks& operator= (RolledUpNetworks&&)      = default;
        RolledUpNetworks& operator= (const RolledUpNetworks&) = default;

    public:
        /**
         * INVALIDATE IF 'UserSettings' change, which might cause different rollups
         *
         *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
         */
        static RolledUpNetworks GetCached (DBAccess::Mgr* dbAccessMgr, Time::DurationSeconds allowedStaleness = 5.0s);

    public:
        /**
         *  Call after a change of user settings: a GetCached that starts after this returns does not return a rollup from
         *  before the change (whatever its allowedStaleness), so a GET after an edit shows it. Cheap: it only counts the change,
         *  and that GetCached recomputes the rollup with the new settings, on its own copy, holding no lock.
         *
         *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
         */
        static void InvalidateCache ();

    public:
        /**
         *  This returns the current rolled up network objects.
         */
        nonvirtual NetworkCollection GetNetworks () const;

    public:
        /**
         *  Given an aggregated network id, map to the corresponding rollup ID, or nullopt if this rollup has not merged that
         *  network (yet): the device, network and network interface rollups are cached separately, so can be slightly out of sync.
         */
        nonvirtual auto MapAggregatedID2ItsRollupID (const GUID& netID) const -> optional<GUID>;

    public:
        /**
         *  The ID of the rolled up network that rollupID names: rollupID itself, unless the user merged that network into
         *  another (Network::UserOverridesType::fAggregateNetworks) - then that one's, so a link holding it still works.
         */
        nonvirtual GUID ResolveMergedID (const GUID& rollupID) const;

    public:
        /**
         *  The networks rolled into the network rollupID names (ResolveMergedID), as this rollup merged them in, but naming
         *  the rollups of their interfaces - its history. nullopt if it has no such network.
         */
        nonvirtual optional<Sequence<Network>> GetAggregatedNetworks (const GUID& rollupID) const;

    public:
        /**
         *  The ID of the rolled up network a measurement series was measured on: where a network seen as the series labels it
         *  (its address ranges, gateways and their hardware addresses, the interfaces with the IDs it names) would be rolled
         *  up - by user settings, then the Matching rules (Documentation/Design.md) - the user's merges followed. So a merge,
         *  or a change of the rules, regroups measurements as it regroups networks. nullopt if no rollup would take it (MergeIn
         *  would make it a new one), or the series was measured on no network (this host's TCP retransmits).
         */
        nonvirtual optional<GUID> FindMeasuredNetworkID (const WebServices::Model::Measurements::Series& series) const;

    public:
        /**
         *  Modify this set of rolled up networks with this net2MergeIn. If we've seen this network before (by ID)
         *  possibly remove it from some rollup, and possibly even remove that (if now empty) rollup.
         *
         *  But typically this will just update the record for an existing rollup.
         */
        nonvirtual void MergeIn (DBAccess::Mgr* dbAccessMgr, const Iterable<Network>& nets2MergeIn);

    private:
        enum class PassFailType_ {
            ePass,
            eFail
        };
        void ResetAnchorsAndUserOverrides_ (DBAccess::Mgr* dbAccessMgr, const Mapping<GUID, DBAccess::NetworkAnchor>& anchors,
                                            const Mapping<GUID, Network::UserOverridesType>& userOverrides);
        // eFail: net2MergeIn was in a rollup it no longer matches, so all must be recomputed
        PassFailType_ MergeIn_ (DBAccess::Mgr* dbAccessMgr, const Network& net2MergeIn);
        // what identifies net2MergeIn, as the Matching rules compare it; \pre the interface rollup has all its interfaces
        DBAccess::NetworkIdentity GetIdentity_ (const Network& net2MergeIn) const;
        /*
         *  The rollup (or starter rollup) net2MergeIn belongs in: one whose user settings claim it; else, by the Matching rules
         *  (Documentation/Design.md), the one with most in common with it - on a tie, the one with the oldest anchor. nullopt
         *  if none matches.
         */
        optional<Network> FindRollup_ (const Network& net2MergeIn, const DBAccess::NetworkIdentity& sighting) const;
        // rollup, or the network the user merged it into
        Network GetMergeTarget_ (const Network& rollup) const;
        Network GetRollupOrStarter_ (const GUID& mergeTargetID) const;
        bool    UserSettingsClaim_ (const Network& targetRollup, const Network& net2MergeIn) const;
        // Is net2MergeIn seen through some of these rolled up interfaces, and no others?
        bool SeenOnlyThrough_ (const Network& net2MergeIn, const Set<GUID>& interfaceRollupIDs) const;
        void AddUpdateIn_ (const Network& addNet2MergeFromThisRollup, const Network& net2MergeIn, const DBAccess::NetworkIdentity& sighting);
        void AddNewIn_ (DBAccess::Mgr* dbAccessMgr, const Network& net2MergeIn, const DBAccess::NetworkIdentity& sighting);
        void RecomputeAll_ (DBAccess::Mgr* dbAccessMgr);

    private:
        RolledUpNetworkInterfaces              fUseNetworkInterfaceRollups;
        Mapping<GUID, DBAccess::NetworkAnchor> fAnchors_;
        // an empty rollup for each anchor and user-settings record, with its ID and user settings: one becomes a rolled up
        // network (in fRolledUpNetworks_) when a network rolls into it - so one that none does is never listed
        NetworkCollection fStarterRollups_;
        // each network the user merged into another, to that other (from fAggregateNetworks)
        Mapping<GUID, GUID> fMergedInto_;
        // each rollup's (and starter rollup's) identity: its anchor's, with those of the networks rolled into it added
        Mapping<GUID, DBAccess::NetworkIdentity> fIdentities_;
        NetworkCollection                        fRawNetworks_; // used for RecomputeAll_
        NetworkCollection                        fRolledUpNetworks_;
        Mapping<GUID, GUID>                      fMapAggregatedNetID2RollupID_; // each aggregate netid is mapped to at most one rollup id)
        unsigned int fUserSettingsGeneration_{}; // the count of InvalidateCache calls its user settings are from
    private:
        static Synchronized<optional<RolledUpNetworks>> sRolledUpNetworks_;
    };
    inline Synchronized<optional<RolledUpNetworks>> RolledUpNetworks::sRolledUpNetworks_;

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "RolledUpNetworks.inl"

#endif /*_WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_RolledUpNetworks_h_*/
