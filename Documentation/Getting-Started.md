# Getting started with WTF

WTF ("Why The Fuck Is My Network So Slow") tells you which part of your network is slow: your internet connection, your
router or your Wi-Fi. Install it on one computer that stays on, and look at it in a browser.

## Linux, with Docker

The simplest way: one command.

1. Run this - with `sudo` in front, unless you are in the `docker` group:

   ```bash
   docker run -d --name wtf --network host --restart unless-stopped -e WTF_PORT=8080 \
       -v wtf-data:/var/opt/WhyTheFuckIsMyNetworkSoSlow sophistsolutionsinc/whythefuckismynetworksoslow
   ```

2. Open <https://localhost:8443/> - or, from another computer, `https://<that computer>:8443/`. Your browser warns you the
   first time, because WTF made its own certificate: click **Advanced**, then **Proceed** (in Edge, **Continue**; in
   Firefox, **Accept the Risk and Continue**).

   Or, with no warning, but not encrypted: <http://localhost:8080/>

Docker Desktop will not do: it hides your network from WTF. On Windows, use the installer.

## Windows 10 or 11

1. Download the `.msi` file from the newest [release](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/releases)
   (under **Assets**), and run it.
2. If Windows says "Windows protected your PC", click **More info**, then **Run anyway**.
3. WTF's page opens by itself. Later, find it in the Start menu: **Why the Fuck is my Network So Slow**.

## Ubuntu 22.04, 24.04 or 26.04, without Docker

1. Download the `.deb` file for your Ubuntu version from the newest
   [release](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/releases) (under **Assets**).
2. Run `sudo apt install ./<that file>`
3. Open <http://localhost/>

## What you will see

- Your devices appear over the first few minutes.
- After about 5 minutes, the home page starts to say how your network is doing.
- After about a day, WTF knows what is usual for your network, and says which part is slower than that.

## More

- [Reference](Reference.md): opening WTF from another computer, settings, https, logs, upgrading, uninstalling.
- Something wrong? [Tell us](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues).
