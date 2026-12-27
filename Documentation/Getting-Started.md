# Getting started with WTF

WTF ("Why The Fuck Is My Network So Slow") runs as a service on one computer on your network. It finds the networks
and devices that computer can see, measures how well the network and the internet are working from there, keeps the
history, and shows it all in a web page. It is early work, but it can already tell you whether your router, your internet
connection or your Wi-Fi is the slow part - and when.

## Quick start

**Linux, with Docker:**

```bash
docker run -d --name wtf --network host --restart unless-stopped -e WTF_PORT=8080 \
    -v wtf-data:/var/opt/WhyTheFuckIsMyNetworkSoSlow sophistsolutionsinc/whythefuckismynetworksoslow
```

Then open <http://localhost:8080/> - or `http://<that computer>:8080/` from another one.

**Windows 10 or 11:** from the newest release on the
[Releases page](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/releases), download the `.msi` (under
**Assets**) and run it. WTF's page opens once it is installed, and is in the Start menu.

Devices appear over the first few minutes. The rest of this page is the detail.

## 1. Install

### Linux, with Docker

Docker Engine must be installed (on Ubuntu: `sudo apt install docker.io`). Then run - with `sudo` in front, unless you
are in the `docker` group:

```bash
docker run -d --name wtf --network host --restart unless-stopped \
    -e WTF_PORT=8080 -v wtf-data:/var/opt/WhyTheFuckIsMyNetworkSoSlow \
    sophistsolutionsinc/whythefuckismynetworksoslow:latest
```

Docker downloads WTF and starts it - and starts it again with the computer. Open <http://localhost:8080/> (from another
computer, `http://<its name or address>:8080/`).

- `--network host` is required: without it, WTF sees only Docker's own private network, not your LAN.
- `latest` is the newest release. A release's version (`1.0d21`, say) keeps you on that one; `dev` is the newest
  development build.
- `WTF_PORT` sets the web page's port (WTF's own default is 80). WTF answers https too, on a port 363 above that one:
  here <https://localhost:8443/>; `WTF_HTTPS_PORT` sets another. Your browser warns you the first time: see
  [HTTPS](#https), below.
- `wtf-data` is a Docker volume that holds the settings and the database across upgrades. Name a different volume for
  each WTF you run.
- **Not with Docker Desktop** (Windows, macOS, or Linux): it runs containers inside a virtual machine, so WTF would
  only see that machine's network. On Windows, use the installer.

### Windows 10 or 11 (64-bit)

1. On the [Releases page](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/releases), open the newest
   release (the top one), and under **Assets** download `WhyTheFuckIsMyNetworkSoSlow-Windows-<version>-x86_64.msi`. Run
   it.
2. Windows may say "Windows protected your PC": the installer is not signed. Click **More info**, then **Run anyway**.
3. It installs a Windows service, which starts at once and with Windows, and then opens WTF's page, <http://localhost/>. To
   open it again: **Why the Fuck is my Network So Slow**, in the Start menu.
4. Other computers can open it too, at `http://<that computer's name or address>/`, on a network Windows calls Private
   (or a domain's): WTF allows itself through Windows Firewall there. Not on one Windows calls Public - as it calls a
   network it does not know - since WTF's page and API have no login. To open it to yours, make the network Private:
   Settings > Network & internet > its Properties > Network profile type. (A firewall rule added by hand for an earlier
   WTF, as this step said before 1.0d22, is no longer needed; uninstalling removes it with WTF's own.)

### Ubuntu 22.04, 24.04 or 26.04, without Docker (64-bit Intel/AMD)

1. From the newest release's **Assets** (as for Windows, above), download the `.deb` for your Ubuntu version.
2. Install it: `sudo apt install ./whythefuckismynetworksoslow-<...>.deb`
3. It installs a systemd service, which starts at once and at boot. Open <http://localhost/>, or
   `http://<that computer's name or address>/` from another computer.

### macOS

No installer yet ([#60](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/60)).

## 2. The first few minutes

- Right after it starts, the page may say the service is unavailable while WTF loads its database - give it a few
  seconds, and reload.
- The **Networks** page shows your network almost at once. Devices appear on the **Devices** page over the next few
  minutes, as WTF hears from them and scans your network; open ports and other details follow later.
- The **home** page says how your network is doing, now and over the last 24 hours, and names the part that is slow or
  loses pings, e.g. "Your Wi-Fi is the slow part". It needs a few minutes for its first measurements, and about a day to
  learn what is usual for your network: until then it says "Normal so far".
- When you change something that may matter to the network, e.g. a setting of your router, add an **event** - with
  **+ Add event** on the Measurements page, or in the **...** menu there or on the home page. Their strips and graphs mark
  it, so you can see whether things got better after it.
- Click a device or network for its details. You can name devices, tag them, and add notes.
- The **About** page shows the version, and how WTF itself is doing.
- The JSON API that the web page uses is at `/api` on the same address: <http://localhost/api>, or
  <http://localhost:8080/api> with Docker as above.

## 3. Settings

The settings file is `AppSettings.json`, in:

| System  | Folder                                                    |
| :------ | :-------------------------------------------------------- |
| Windows | `C:\ProgramData\WhyTheFuckIsMyNetworkSoSlow\`             |
| Linux   | `/var/opt/WhyTheFuckIsMyNetworkSoSlow/`                   |
| Docker  | the data volume (`wtf-data` above)                        |

The database is in the same folder. To change a setting, edit the file, then restart WTF:

- Windows: `Restart-Service WhyTheFuckIsMyNetworkSoSlow` in an administrator PowerShell, or restart "Why the Fuck is my
  Network So Slow" in the Services app.
- Linux: `sudo systemctl restart whythefuckismynetworksoslow`
- Docker: `docker restart wtf` (or run it again with a new `WTF_PORT`).

### The ports

WTF serves its web page and API over http, on port 80 unless `WebServerPort` says otherwise - and over https, on port
443, or 363 above `WebServerPort` if you change that (so 8443 for 8080):

```json
{
    "WebServerPort": 8080
}
```

(keep the other settings in the file as they are). Pick a port nothing else on that computer uses - e.g. a web server.
To see what is using a port: `netstat -ano | findstr :80` on Windows, `sudo ss -ltnp | grep :80` on Linux. On Windows,
WTF's firewall rule needs no change: it allows WTF's program, whatever its ports.

If one of the two ports is taken, WTF runs with the other, and says why on the **Settings** page (under This WTF agent)
and in its log: "Not answering http" (or https), with "Address already in use" on Linux, "Only one usage of each socket
address ..." on Windows. Once the port is free, restart WTF. If both are taken, WTF stops; on Linux, systemd starts it
again every few seconds.

### HTTPS

Open `https://<that computer>/` - or, with Docker as above, `https://<that computer>:8443/`. WTF makes its own
certificate the first time it starts, so your browser warns that the connection is not private: nobody the browser
trusts vouches for that certificate, so it cannot tell that the other end really is your WTF. Go on anyway - in Chrome
or Edge, **Advanced** > **Proceed** (or **Continue**); in Firefox, **Advanced** > **Accept the Risk and Continue** - and
the connection is encrypted.

To be rid of the warning, give WTF a certificate your browsers trust - one from Let's Encrypt, or from an authority of
your own (e.g. made with [mkcert](https://github.com/FiloSottile/mkcert)). Save it, followed by its chain if it has one,
as `https-cert.pem`, and its private key as `https-key.pem`, in the settings folder (above), then restart WTF. Both are
PEM files, and the key must have no password. Let nobody else read the key: on Linux, `chmod 600 https-key.pem`. With
Docker:

```bash
docker cp fullchain.pem wtf:/var/opt/WhyTheFuckIsMyNetworkSoSlow/https-cert.pem
docker cp privkey.pem wtf:/var/opt/WhyTheFuckIsMyNetworkSoSlow/https-key.pem
docker restart wtf
```

WTF reads the certificate only as it starts: restart it when you renew the certificate.

`HTTPS` in `AppSettings.json` changes the rest - each part is optional:

```json
{
    "HTTPS": {
        "Port": 8443,
        "CertificateFile": "/etc/letsencrypt/live/wtf.example.com/fullchain.pem",
        "PrivateKeyFile": "/etc/letsencrypt/live/wtf.example.com/privkey.pem"
    }
}
```

`"HTTPS": { "Enabled": false }` turns it off. Either way, WTF goes on answering http too, and has no login.

## 4. Logs

- Windows: Event Viewer, under **Windows Logs** > **Application**, source `WhyTheFuckIsMyNetworkSoSlow`.
- Linux: `journalctl -t WhyTheFuckIsMyNetworkSoSlow`
- Docker: `docker logs wtf`

## 5. Upgrade

Install the new version over the old one - the settings and the database are kept, unless the release notes say
otherwise. With Docker, get the new image (`docker pull sophistsolutionsinc/whythefuckismynetworksoslow:latest`), stop
and remove the container (`docker stop wtf`, then `docker rm wtf`), and run the same `docker run` command again - with
the same volume.

## 6. Uninstall

- Windows: Settings > Apps > Installed apps > "Why the Fuck is my Network So Slow" > Uninstall.
- Ubuntu: `sudo apt remove whythefuckismynetworksoslow`
- Docker: `docker stop wtf`, then `docker rm wtf` - and `docker volume rm wtf-data` to delete its data too.

Uninstalling leaves the settings and database folder (above); delete it to remove everything. On Windows it removes
WTF's firewall rules.

## 7. Report a problem

Open an issue at <https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues>. Say what you saw and what
you expected; include the version (on the About page), your system, and the log lines from around that time.
