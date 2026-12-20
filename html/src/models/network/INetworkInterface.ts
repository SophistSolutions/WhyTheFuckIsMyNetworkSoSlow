import { IHistoryRowFields } from '../common/IHistoryRow';

export interface IWirelessInfo {
  SSID?: string;
  state?: string;
  connectionMode?: string;
  profileName?: string;
  BSSType?: string;
  MACAddress?: string;
  physicalConnectionType?: string;
  signalQuality?: number;
  securityEnabled?: boolean;
  x8021Enabled?: boolean;
  authAlgorithm?: string;
  cipher?: string;
}

export interface INetworkInterface {
  platformInterfaceID: string;
  id: string;
  friendlyName: string;
  description?: string;
  type: string;
  hostInternal?: boolean;
  hardwareAddress?: string;
  transmitSpeedBaud?: number;
  receiveLinkSpeedBaud?: number;
  wirelessInformation?: IWirelessInfo;
  boundAddressRanges?: string[];
  boundAddresses?: string[];
  gateways?: string[];
  DNSServers?: string[];
  status?: string[];
  attachedToDevices?: string[];
  aggregatesReversibly?: string[];
  aggregatesIrreversibly?: string[];
  debugProps?: object;
}

export interface INetworkInterfaceHistoryRow
  extends INetworkInterface,
    IHistoryRowFields {}
