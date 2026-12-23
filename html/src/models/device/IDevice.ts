import { DeviceTypeEnum } from './DeviceTypeEnum';
import { OperatingSystem } from '../OperatingSystem';
import { IDateTimeRange } from '../common/IDateTimeRange';
import { IHistoryRowFields } from '../common/IHistoryRow';

export interface INetworkAttachmentInfo {
  hardwareAddresses: string[];
  localAddresses: string[];
}

export interface IManufacturer {
  shortName?: string;
  fullName?: string;
  webSiteURL?: string;
}

// How a device is on the network. Both: a wire and Wi-Fi, each with its own address. An access point gives out the Wi-Fi
export type DeviceConnection = 'Wired' | 'Wi-Fi' | 'Both' | 'Access-Point';

export interface IDevice_UserOverridesType {
  name?: string;
  tags?: string[];
  notes?: string;
  watch?: boolean; // probed with every measurement burst (Settings' watchedDevices): true, or missing
  connection?: DeviceConnection; // what the user says it is: missing, WTF guesses
  aggregateDevices?: string[];
  aggregateDeviceHardwareAddresses?: string[];
}

export interface IDevice {
  id: string;
  aggregatesReversibly?: string[];
  aggregatesIrreversibly?: string[];
  attachedNetworks: { [key: string]: INetworkAttachmentInfo };
  attachedNetworkInterfaces: string[];
  name: string;
  names: { name: string; priority: number }[];
  seen?: { [key: string]: IDateTimeRange };
  openPorts?: string[];
  icon?: URL;
  manufacturer?: IManufacturer;
  type: Array<DeviceTypeEnum | string>;
  presentationURL?: string;
  operatingSystem?: OperatingSystem;
  userOverrides?: IDevice_UserOverridesType;
  debugProps?: object;
}

export interface IDeviceHistoryRow extends IDevice, IHistoryRowFields {}
