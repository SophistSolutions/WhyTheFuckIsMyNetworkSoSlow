/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_RolledUpDevices_h_
#define _WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_RolledUpDevices_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include <map>
#include <optional>

#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Time/Realtime.h"

#include "../../WebServices/Model.h"

#include "DBAccess.h"
#include "RolledUpNetworks.h"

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

    using WebServices::Model::DeviceCollection;
    using WebServices::Model::NetworkAttachmentInfo;

    /**
     *  Data structure representing a copy of currently rolled up devices data (copyable).
     *
     *  This data MAYBE invalidated due to changes in Network::UserOverridesType settings (even historical database data
     *  cuz changes in rollup rules could cause how the historical data was rolled up to change).
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
     */
    struct RolledUpDevices {
    public:
        RolledUpDevices (DBAccess::Mgr* dbAccessMgr, const Iterable<Device>& devices2MergeIn,
                         const Mapping<GUID, DBAccess::DeviceAnchor>& anchors, const Mapping<GUID, Device::UserOverridesType>& userOverrides,
                         const RolledUpNetworks& useRolledUpNetworks, const RolledUpNetworkInterfaces& useNetworkInterfaceRollups);
        RolledUpDevices (const RolledUpDevices&)            = default;
        RolledUpDevices (RolledUpDevices&&)                 = default;
        RolledUpDevices& operator= (const RolledUpDevices&) = default;
        RolledUpDevices& operator= (RolledUpDevices&&)      = default;

    public:
        /**
         *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
         */
        static RolledUpDevices GetCached (DBAccess::Mgr* dbAccessMgr, Time::DurationSeconds allowedStaleness = 10.0s);

    public:
        /**
         *  Call after a change of user settings, or of what Discovery knows of a device a client is waiting to see: a GetCached
         *  that starts after this returns does not return a rollup from before the change (whatever its allowedStaleness), so a
         *  GET after an edit shows it. Cheap: it only counts the change, and that GetCached recomputes the rollup with the new
         *  settings, on its own copy, holding no lock.
         *
         *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
         */
        static void InvalidateCache ();

    public:
        /**
         *  This returns the current rolled up device objects.
         */
        nonvirtual DeviceCollection GetDevices () const;

    public:
        /**
         *  Given an aggregated device id, map to the corresponding rollup ID, or nullopt if this rollup has not merged that
         *  device (yet) - one the database stored after this rollup was computed, say.
         */
        nonvirtual auto MapAggregatedID2ItsRollupID (const GUID& aggregatedDeviceID) const -> optional<GUID>;

    public:
        /**
         *  The device with this ID as this rollup merged it in - nullopt if it merged none with it
         */
        nonvirtual optional<Device> GetAggregatedDevice (const GUID& aggregatedDeviceID) const;

    public:
        /**
         *  The devices rolled into this rollup's device rollupID, as it merged them in, but naming the rollups of their
         *  networks and interfaces - its history. nullopt if it has no device rollupID.
         */
        nonvirtual optional<Sequence<Device>> GetAggregatedDevices (const GUID& rollupID) const;

    public:
        nonvirtual void MergeIn (DBAccess::Mgr* dbAccessMgr, const Iterable<Device>& devices2MergeIn);

    private:
        enum class PassFailType_ {
            ePass,
            eFail
        };
        void ResetAnchorsAndUserOverrides_ (DBAccess::Mgr* dbAccessMgr, const Mapping<GUID, DBAccess::DeviceAnchor>& anchors,
                                            const Mapping<GUID, Device::UserOverridesType>& userOverrides);
        // if fails simple merge, returns false, so must call recomputeall
        PassFailType_ MergeIn_ (DBAccess::Mgr* dbAccessMgr, const Device& d2MergeIn);
        void          MergeInUpdate_ (const Device& rollupDevice, const Device& newDevice2MergeIn);
        void          MergeInNew_ (DBAccess::Mgr* dbAccessMgr, const Device& d2MergeIn);
        void          RecomputeAll_ (DBAccess::Mgr* dbAccessMgr);
        void          SetNames_ (Device* rollup, const Device& newDevice2MergeIn);
        static void   DetectPhoneOrTablet_ (Device* rollup);
        auto MapAggregatedAttachments2Rollups_ (const Mapping<GUID, NetworkAttachmentInfo>& nats) const -> Mapping<GUID, NetworkAttachmentInfo>;
        bool ShouldRollup_ (const Device& exisingRolledUpDevice, const Device& d2PotentiallyMergeIn) const;

    private:
        Mapping<GUID, DBAccess::DeviceAnchor> fAnchors_;
        // for a rollup, each name (with its priority) that the devices rolled into it have had, and when one that had it was last seen
        using NamesSeen_ = map<pair<unsigned int, Characters::String>, optional<Time::DateTime>>;
        // an empty rollup for each anchor and user-settings record, with its ID and user settings: one becomes a rolled up
        // device (in fRolledUpDevices) when a device rolls into it - so one that none does is never listed
        DeviceCollection          fStarterRollups_;
        DeviceCollection          fRolledUpDevices;
        DeviceCollection          fRawDevices_;
        Mapping<GUID, GUID>       fRaw2RollupIDMap_; // each aggregate deviceid is mapped to at most one rollup id)
        Mapping<GUID, NamesSeen_> fNamesSeen_;       // by rollup ID
        RolledUpNetworks          fUseRolledUpNetworks;
        RolledUpNetworkInterfaces fUseNetworkInterfaceRollups;
        unsigned int              fUserSettingsGeneration_{}; // the count of InvalidateCache calls its user settings are from
        // sRolledUpDevicesSoFar_: keep a cache of the rolled up devices so far, just
        // as a slight performance tweek
        static Synchronized<optional<RolledUpDevices>> sRolledUpDevicesSoFar_;
    };
    inline Synchronized<optional<RolledUpDevices>> RolledUpDevices::sRolledUpDevicesSoFar_;

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "RolledUpDevices.inl"

#endif /*_WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_RolledUpDevices_h_*/
