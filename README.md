# WhyTheFuckIsMyNetworkSoSlow

WTF ("Why The Fuck Is My Network So Slow") tells you which part of your network is slow - your internet connection, your
router or your Wi-Fi - and when. It also finds the devices on your network, and keeps their history. It runs on one
computer, and you look at it in a browser.

The project's goal is to allow people (even with modest knowledge of network technology) to diagnose their own personal
networks, to indicate network issues and to provide advice for improving network efficiency.

> **_Note:_** WTF is early work. As of the current release it says what is slow, but not yet
> [what to do about it](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/116).

## Try it

- **[Getting started](Documentation/Getting-Started.md)**: install it with Docker on Linux (the simplest), on Windows,
  or on Ubuntu without Docker.
- [Reference](Documentation/Reference.md): settings, https, logs, upgrading, uninstalling.
- [Releases](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/releases): the installers, and
  [what is new](Release-Notes.md).

## Issues and plans

- <https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues>

## CI System Integration

- Github Actions - [.github/workflows/build-N-test.yml](.github/workflows/build-N-test.yml)

  | [Branches](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow) | Status |
  | :-------------------------------------------------------------------------- | :----: |
  | **v1-Release** | [![build-N-test](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/actions/workflows/build-N-test.yml/badge.svg?branch=v1-Release)](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/actions/workflows/build-N-test.yml?query=branch%3Av1-Release) |
  | **v1-Dev** | [![build-N-test](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/actions/workflows/build-N-test.yml/badge.svg?branch=v1-Dev)](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/actions/workflows/build-N-test.yml?query=branch%3Av1-Dev) |
