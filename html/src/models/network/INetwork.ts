import { IGeographicLocation } from '../network/IGeographicLocation';
import { IInternetServiceProvider } from '../network/IInternetServiceProvider';
import { IDateTimeRange } from '../common/IDateTimeRange';
import { IHistoryRowFields } from '../common/IHistoryRow';

export interface INetwork_UserOverridesType {
  name?: string;
  tags?: string[];
  notes?: string;
  aggregateNetworks?: string[]; // the IDs of networks merged into this one
  aggregateGatewayHardwareAddresses?: string[];
  aggregateNetworkInterfaces?: string[]; // network interface IDs: a network seen only through them is merged into this one
}

export interface INetwork {
  id: string;
  aggregatesReversibly?: string[];
  aggregatesIrreversibly?: string[];
  identifiedBy?: string; // Model.h's Network::IdentifiedBy: 'Gateway-Hardware-Address', 'Address-Range-And-Gateway', ...
  DNSServers: string[];
  attachedInterfaces: string[]; // MOSTLY IGNORED - but keep around cuz maybe handy in debugging
  externalAddresses: string[];
  gateways: string[];
  gatewayHardwareAddresses: string[];
  geographicLocation?: IGeographicLocation;
  internetServiceProvider: IInternetServiceProvider;
  networkAddresses: string[];
  names: { name: string; priority: number }[];
  seen?: IDateTimeRange;
  userOverrides?: INetwork_UserOverridesType;
  debugProps?: object;
}

export interface INetworkHistoryRow extends INetwork, IHistoryRowFields {}
