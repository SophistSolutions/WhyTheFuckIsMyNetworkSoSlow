/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_DBAccess_inl_
#define _WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_DBAccess_inl_ 1

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Stroika/Foundation/Debug/TimingTrace.h"

namespace WhyTheFuckIsMyNetworkSoSlow::BackendApp::IntegratedModel::Private_::DBAccess {

    template <typename OBJECT>
    Sequence<OBJECT> GetSnapshotObjects (const Mapping<GUID, Snapshot<OBJECT>>& snapshots)
    {
        return snapshots.MappedValues ().template Map<Sequence<OBJECT>> ([] (const Snapshot<OBJECT>& s) -> OBJECT { return s; });
    }

    /*
     ********************************************************************************
     ****************** IntegratedModel::Private_::DBAccess::Mgr ********************
     ********************************************************************************
     */
    inline Mapping<GUID, DeviceAnchor> Mgr::GetDeviceAnchors () const
    {
        return fCachedDeviceAnchors_.load ();
    }
    inline Mapping<GUID, NetworkAnchor> Mgr::GetNetworkAnchors () const
    {
        return fCachedNetworkAnchors_.load ();
    }
    inline Mapping<GUID, NetworkInterfaceAnchor> Mgr::GetNetworkInterfaceAnchors () const
    {
        return fCachedNetworkInterfaceAnchors_.load ();
    }
    inline Mapping<GUID, Device::UserOverridesType> Mgr::GetDeviceUserSettings () const
    {
        Debug::TimingTrace ttrc{L"IntegratedModel...GetDeviceUserSettings ()", 1ms};
        return fCachedDeviceUserSettings_.cget ().cref ();
    }
    inline optional<Device::UserOverridesType> Mgr::LookupDevicesUserSettings (const GUID& guid) const
    {
        Debug::TimingTrace ttrc{L"IntegratedModel...LookupDevicesUserSettings ()", 1ms};
        return fCachedDeviceUserSettings_.cget ().cref ().Lookup (guid);
    }
    inline Mapping<GUID, Network::UserOverridesType> Mgr::GetNetworkUserSettings () const
    {
        Debug::TimingTrace ttrc{L"IntegratedModel...GetNetworkUserSettings ()", 1ms};
        return fCachedNetworkUserSettings_.cget ().cref ();
    }
    inline optional<Network::UserOverridesType> Mgr::LookupNetworkUserSettings (const GUID& guid) const
    {
        Debug::TimingTrace ttrc{L"IntegratedModel...LookupNetworkUserSettings ()", 1ms};
        return fCachedNetworkUserSettings_.cget ().cref ().Lookup (guid);
    }
    inline Mapping<GUID, Event> Mgr::GetEvents () const
    {
        return fCachedEvents_.load ();
    }
    inline GUID Mgr::GetInstanceID () const
    {
        return fInstance_.fID;
    }
    inline GUID Mgr::GetRunID () const
    {
        return fRunID_;
    }
    inline Mapping<GUID, NetworkInterfaceSnapshot> Mgr::GetNetworkInterfaceSnapshots () const
    {
        return fDBNetworkInterfaceSnapshots_.load ();
    }
    inline Mapping<GUID, NetworkSnapshot> Mgr::GetNetworkSnapshots () const
    {
        return fDBNetworkSnapshots_.load ();
    }
    inline Mapping<GUID, DeviceSnapshot> Mgr::GetDeviceSnapshots () const
    {
        return fDBDeviceSnapshots_.load ();
    }
    inline Sequence<NetworkInterface> Mgr::GetCurrentNetworkInterfaceSnapshots ()
    {
        return GetCurrentSnapshots_ (SnapshotKind_::eNetworkInterfaces).fNetworkInterfaces;
    }
    inline Sequence<Network> Mgr::GetCurrentNetworkSnapshots ()
    {
        return GetCurrentSnapshots_ (SnapshotKind_::eNetworks).fNetworks;
    }
    inline Sequence<Device> Mgr::GetCurrentDeviceSnapshots ()
    {
        return GetCurrentSnapshots_ (SnapshotKind_::eDevices).fDevices;
    }

}

#endif /*_WhyTheFuckIsMyNetworkSoSlow_BackendApp_IntegratedModel_Private_DBAccess_inl_*/
