/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2021.  All rights reserved
 */
#ifndef _WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_RolledUpNetworkInterfaces_h_
#define _WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_RolledUpNetworkInterfaces_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include <optional>

#include "Stroika/Foundation/Containers/Association.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Time/Realtime.h"

#include "../../WebServices/Model.h"

#include "DBAccess.h"

/**
 */
namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::IntegratedModel::Private_ {

    using namespace std;

    using namespace Stroika::Foundation;
    using Stroika::Foundation::Common::GUID;
    using Stroika::Foundation::Containers::Association;
    using Stroika::Foundation::Containers::Mapping;
    using Stroika::Foundation::Containers::Set;
    using Stroika::Foundation::Execution::Synchronized;
    using Stroika::Foundation::Traversal::Iterable;

    using WebServices::Model::Device;
    using WebServices::Model::NetworkInterface;
    using WebServices::Model::NetworkInterfaceCollection;

    /**
     *  Data structure representing a copy of currently rolled up network interfaces data (copyable).
     *
     *  An interface is identified by its attributes (Documentation/Design.md's Matching rules: Match_ in the .cpp file), and
     *  a rollup's ID is its anchor's (DBAccess::NetworkInterfaceAnchor).
     *
     *  Unlike most othter rollup structures, we have no USER_SETTINGS here, so we ALWAYS rollup the same
     *  way. That means there is no ResetUserSettings, and no need to ever INVALIDATE the network interface settings.
     *  (note this refers something computed from historical database data, not something where dynaic data still rolling in).
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
     */
    struct RolledUpNetworkInterfaces {
    public:
        RolledUpNetworkInterfaces (DBAccess::Mgr* dbAccessMgr, const Iterable<Device>& devices, const Iterable<NetworkInterface>& nets2MergeIn,
                                   const Mapping<GUID, DBAccess::NetworkInterfaceAnchor>& anchors);
        RolledUpNetworkInterfaces (const RolledUpNetworkInterfaces&)            = default;
        RolledUpNetworkInterfaces (RolledUpNetworkInterfaces&&)                 = default;
        RolledUpNetworkInterfaces& operator= (RolledUpNetworkInterfaces&&)      = default;
        RolledUpNetworkInterfaces& operator= (const RolledUpNetworkInterfaces&) = default;

    public:
        /**
         *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
         */
        static RolledUpNetworkInterfaces GetCached (DBAccess::Mgr* dbAccessMgr, Time::DurationSeconds allowedStaleness = 5.0s);

    public:
        /**
         *  This returns the current rolled up network interface objects.
         */
        nonvirtual NetworkInterfaceCollection GetNetworkInterfacess () const;

    public:
        /*
         *  Given a rollup network interface id, return all the matching concrete interfaces.
         *      \req rollupID is contained in this rollup object as a valid rollup id
         */
        nonvirtual Set<GUID> GetConcreteIDsForRollup (const GUID& rollupID) const;

    public:
        /**
         *  Argument networkInterfaceID must be aggregated network interfaceid, and returns aggrateged deviceids.
         */
        nonvirtual optional<Set<GUID>> GetAttachedToDeviceIDs (const GUID& aggregatedNetworkInterfaceID) const;

    public:
        /**
         *  \brief return the actual (concrete not rollup) NetworkInterface objects associated with the argument ids
         * 
         *      \req each concreteIDs is a valid concrete id contains in this rollup.
         */
        nonvirtual NetworkInterfaceCollection GetConcreteNeworkInterfaces (const Set<GUID>& concreteIDs) const;

    public:
        /**
         */
        nonvirtual NetworkInterface GetRollupNetworkInterface (const GUID& id) const;

    public:
        /**
         */
        nonvirtual NetworkInterfaceCollection GetRollupNetworkInterfaces (const Set<GUID>& rollupIDs) const;

    public:
        /**
         */
        nonvirtual NetworkInterfaceCollection GetRawNetworkInterfaces () const;
        nonvirtual NetworkInterfaceCollection GetRawNetworkInterfaces (const Set<GUID>& rawIDs) const;

    public:
        /**
         *  Given an aggregated (device) network interface id, map to the corresponding rollup ID, or nullopt if this rollup has
         *  not merged that interface (yet): the device, network and network interface rollups are cached separately, so can be
         *  slightly out of sync.
         */
        nonvirtual auto MapAggregatedID2ItsRollupID (const GUID& aggregatedNetInterfaceID) const -> optional<GUID>;
        nonvirtual auto MapAggregatedID2ItsRollupID (const Set<GUID>& aggregatedNetInterfaceIDs) const -> Set<GUID>; ///< \brief the rollup IDs of those it has merged

    private:
        enum class PassFailType_ {
            ePass,
            eFail
        };
        // the interfaces of the device forDeviceID (nullopt: of none known)
        nonvirtual void MergeIn_ (DBAccess::Mgr* dbAccessMgr, const optional<GUID>& forDeviceID, const Iterable<NetworkInterface>& netInterfaces2MergeIn);
        // eFail: net2MergeIn was in a rollup it no longer matches, so all must be recomputed
        nonvirtual PassFailType_ MergeIn_ (DBAccess::Mgr* dbAccessMgr, const optional<GUID>& forDeviceID, const NetworkInterface& net2MergeIn);
        nonvirtual PassFailType_ RollIn_ (DBAccess::Mgr* dbAccessMgr, const NetworkInterface& net2MergeIn);
        // the rollup (or anchor none has rolled into yet) an interface with this identity belongs in: by the Matching rules, the
        // one with most in common with it - on a tie, the one with the oldest anchor. nullopt if none matches.
        nonvirtual optional<GUID> FindRollup_ (const DBAccess::NetworkInterfaceIdentity& sighting) const;
        nonvirtual void AddIn_ (const GUID& rollupID, const NetworkInterface& net2MergeIn, const DBAccess::NetworkInterfaceIdentity& sighting);
        // each rollup's fStatus, from its members this machine has now (current): what they report together - so Running if
        // any is - or unknown if none reports one; an empty set (neither connected nor running) for a rollup with none
        nonvirtual void SetStatus_ (const Iterable<NetworkInterface>& current);
        nonvirtual void RecomputeAll_ (DBAccess::Mgr* dbAccessMgr);

    private:
        Mapping<GUID, DBAccess::NetworkInterfaceAnchor> fAnchors_;
        // each rollup's (and each anchor's) identity: its anchor's, with those of the interfaces rolled into it added
        Mapping<GUID, DBAccess::NetworkInterfaceIdentity> fIdentities_;
        NetworkInterfaceCollection                        fRawNetworkInterfaces_; // used for RecomputeAll_
        NetworkInterfaceCollection                        fRolledUpNetworkInterfaces_;
        Mapping<GUID, GUID> fMapAggregatedNetInterfaceID2RollupID_; // each aggregate net interface id is mapped to at most one rollup id)
        Association<GUID, GUID> fAssociateAggregatedNetInterface2OwningDeviceID_;

    private:
        static Synchronized<optional<RolledUpNetworkInterfaces>> sRolledUpNetworksInterfaces_;
    };
    inline Synchronized<optional<RolledUpNetworkInterfaces>> RolledUpNetworkInterfaces::sRolledUpNetworksInterfaces_;

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "RolledUpNetworkInterfaces.inl"

#endif /*_WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_RolledUpNetworkInterfaces_h_*/
