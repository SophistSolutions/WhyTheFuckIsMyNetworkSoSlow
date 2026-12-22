# WhyTheFuckIsMyNetworkSoSlow

This project's goal is to allow people (even with modest knowledge of network technology) to
diagnose their own personal networks, to indicate network issues and to provide advice for improving network efficiency.

> **_Note:_** - as of the current release, all you can really do effectively is to explore the devices present on your network (including history) (not doing much monitoring yet, except manually through the web API).

## Try it

On Linux, with Docker:

```bash
docker run -d --name wtf --network host --restart unless-stopped -e WTF_PORT=8080 \
    -v wtf-data:/var/opt/WhyTheFuckIsMyNetworkSoSlow sophistsolutionsinc/whythefuckismynetworksoslow
```

Then open <http://localhost:8080/>. On Windows, run the `.msi` from the newest
[release](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/releases), then open <http://localhost/>.

- **[Getting started](Documentation/Getting-Started.md)** - the rest: Ubuntu without Docker, what to expect in the first
  minutes, settings, logs, upgrading, uninstalling.
- Installers: the [Releases page](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/releases). The Windows
  installer is not signed: if Windows says "Windows protected your PC", click More info, then Run anyway.
- Once installed, WTF runs as a background service, serving its web page and its API over http, on port 80 by default
  (WebServerPort in AppSettings.json), and over https, on port 443 by default (with a certificate it makes itself, unless
  you [give it one](Documentation/Getting-Started.md#https)). In a browser, visit:
  - <http://localhost/> (web-gui)
  - <http://localhost/api> (web-api)

## Issues and plans

- <https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues>

## CI System Integration

- Github Actions - [.github/workflows/build-N-test.yml](.github/workflows/build-N-test.yml)

  | [Branches](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow) | Status |
  | :-------------------------------------------------------------------------- | :----: |
  | **v1-Release** | [![build-N-test](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/actions/workflows/build-N-test.yml/badge.svg?branch=v1-Release)](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/actions/workflows/build-N-test.yml?query=branch%3Av1-Release) |
  | **v1-Dev** | [![build-N-test](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/actions/workflows/build-N-test.yml/badge.svg?branch=v1-Dev)](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/actions/workflows/build-N-test.yml?query=branch%3Av1-Dev) |
