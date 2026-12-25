import { OperatingSystem } from '../../models/OperatingSystem';
import { IDevice } from './IDevice';

/*
 *  Return an array of image-url/label pairs, for the given operating system object
 */
export function ComputeOSIconURLList(t: OperatingSystem): Array<{
  url?: string;
  label: string;
}> {
  const result: Array<{
    url?: string;
    label: string;
  }> = [];
  if (t) {
    switch (t?.majorOSCategory) {
      case 'Windows':
        result.push({
          url: 'images/WindowsOS.ico',
          label: t.fullVersionedName ?? t.majorOSCategory,
        });
        break;
      case 'Linux':
        result.push({
          url: 'images/Linux.png',
          label: t.fullVersionedName ?? t.majorOSCategory,
        });
        break;
      case 'MacOS':
      case 'Darwin':
      case 'iOS':
        result.push({
          url: 'images/Apple.png',
          label: t.fullVersionedName ?? t.majorOSCategory,
        });
        break;
      case 'Android':
        result.push({
          url: 'images/Android.png',
          label: t.fullVersionedName ?? t.majorOSCategory,
        });
        break;
      case 'BSD':
        // Could add another icon, but who cares...
        result.push({
          url: 'images/UnixOSIcon.png',
          label: t.fullVersionedName ?? t.majorOSCategory,
        });
        break;
      case 'Unix':
        result.push({
          url: 'images/UnixOSIcon.png',
          label: t.fullVersionedName ?? t.majorOSCategory,
        });
        break;
      default: {
        result.push({
          label: t.fullVersionedName ?? t.majorOSCategory,
        });
      }
    }
  }
  return result;
}

/*
 *  A device type as shown: its name in the API, but for a WTF agent's.
 */
export function DeviceTypeLabel(type: string): string {
  return type === 'WTFIMNSS-Collector' ? 'WTF agent' : type;
}

/*
 *  Return an array of image-url/label pairs, for the given array of device types.
 */
export function ComputeDeviceTypeIconURLs(t: string[] | null): Array<{
  url?: string | null;
  label: string;
}> {
  const result: Array<{
    url?: string | null;
    label: string;
  }> = [];
  if (t) {
    t.forEach((ti: string) => {
      switch (ti) {
        case 'Network-Attached-Storage':
          result.push({
            url: 'images/NAS.png',
            label: ti,
          });
          break;
        case 'Network-Infrastructure':
          result.push({
            url: 'images/network-infrastructure.ico',
            label: ti,
          });
          break;
        case 'Media-Player':
          result.push({
            url: 'images/Media-Player-Icon.png',
            label: ti,
          });
          break;
        case 'Personal-Computer':
          result.push({
            url: 'images/PC-Device.png',
            label: ti,
          });
          break;
        case 'Phone':
          result.push({
            url: 'images/Phone.png',
            label: ti,
          });
          break;
        case 'Printer':
          result.push({
            url: 'images/Printer.ico',
            label: ti,
          });
          break;
        case 'Router':
          result.push({
            url: 'images/RouterDevice.ico',
            label: ti,
          });
          break;
        case 'Speaker':
          result.push({
            url: 'images/SpeakerDeviceIcon.png',
            label: ti,
          });
          break;
        case 'Tablet':
          result.push({
            url: 'images/Tablet.png',
            label: ti,
          });
          break;
        case 'TV':
          result.push({
            url: 'images/TV-Icon.png',
            label: ti,
          });
          break;
        case 'Virtual-Machine':
          result.push({
            url: 'images/Virtual-Machine.png',
            label: ti,
          });
          break;
        case 'WTFIMNSS-Collector':
          result.push({
            url: 'images/WTFCollector.png',
            label: DeviceTypeLabel(ti),
          });
          break;
        default:
          result.push({
            label: ti,
          });
          break;
      }
    });
  }
  return result;
}

// Of a locally administered hardware address (0x02 of the first byte set) - one software chose, not the device's maker: all but
// docker's (02:42) and QEMU virtual machines' (52:54), which are not random
function IsRandomHardwareAddress_(a: string): boolean {
  return (
    (parseInt(a.substring(0, 2), 16) & 0x02) !== 0 &&
    !/^(02.?42|52.?54)/.test(a)
  );
}

/*
 *  Whether a device of no known type is likely a phone or tablet: all WTF can see of it is a random hardware address. Phones,
 *  tablets and watches use one, and mostly tell nothing else about themselves; a laptop can too, but mostly has a name.
 */
export function IsProbablyPhoneOrTablet(d: IDevice): boolean {
  const hardwareAddresses = Object.values(d.attachedNetworks ?? {}).flatMap(
    (n) => n.hardwareAddresses ?? []
  );
  return (
    !d.type?.length &&
    !d.names?.some((n) => n.priority > 1) &&
    !d.openPorts?.some((p) => p.startsWith('tcp:')) &&
    hardwareAddresses.length > 0 &&
    hardwareAddresses.every(IsRandomHardwareAddress_)
  );
}
export const kProbablyPhoneOrTablet =
  'Probably a phone or tablet: it has no name, and a random hardware address, as they use';

/*
 *  Returnimage-url/label for the given service type.
 */
export function ComputeServiceTypeIconURL(t: string): {
  url?: string | null;
  label: string;
} {
  switch (t) {
    case 'print':
      return {
        url: 'images/Printer.ico',
        label: t,
      };
    case 'rdp':
      return {
        url: 'images/rdp.png',
        label: t,
      };
    case 'ssh':
      return {
        url: 'images/ssh.png',
        label: t,
      };
    case 'smb':
      return {
        url: 'images/SMB.png',
        label: t,
      };
    case 'vnc':
      return {
        url: 'images/vnc.png',
        label: t,
      };
    case 'web':
      return {
        url: 'images/web-page.png',
        label: t,
      };
    default:
      return {
        label: t,
      };
  }
}

export function ComputeServiceTypeIconURLs(t: string[] | null): Array<{
  url?: string | null;
  label: string;
}> {
  const result: Array<{
    url?: string | null;
    label: string;
  }> = [];
  if (t) {
    t.forEach((ti: string) => {
      result.push(ComputeServiceTypeIconURL(ti));
    });
  }
  return result;
}
