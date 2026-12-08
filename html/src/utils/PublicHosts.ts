/**
 *  The public hosts WTF probes by default (as Model.h's Settings), and who runs them
 */
export const kDefaultPublicHosts = ['1.1.1.1', '8.8.8.8', '9.9.9.9'];

export const kPublicHostOperators: Record<string, string> = {
  '1.1.1.1': 'Cloudflare',
  '8.8.8.8': 'Google',
  '9.9.9.9': 'Quad9',
};

export const kDefaultPublicHostsIPv6 = [
  '2606:4700:4700::1111',
  '2001:4860:4860::8888',
  '2620:fe::fe',
];
