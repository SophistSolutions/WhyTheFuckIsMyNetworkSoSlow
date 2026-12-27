# WTF reference

The details that [Getting started](Getting-Started.md) leaves out: [the installs](#the-installs),
[the first few minutes](#the-first-few-minutes), [settings](#settings), [https](#https), [logs](#logs),
[upgrading](#upgrade), [uninstalling](#uninstall), and [reporting a problem](#report-a-problem).

WTF runs as a service on one computer on your network. It finds the networks and devices that computer can see, measures
how well the network and the internet are working from there, keeps the history, and shows it all in a web page.

## The installs

To open WTF's page from another computer, use the name or address of the one WTF runs on in place of `localhost`: e.g.
`http://<that computer>:8080/` with Docker, or `http://<that computer>/`.

### Linux, with Docker

Docker Engine must be installed (on Ubuntu: `sudo apt install docker.io`). Docker starts WTF again with the computer. In
the `docker run` command that [Getting started](Getting-Started.md#linux-with-docker) gives:

- `--network host` is required: without it, WTF sees only Docker's own private network, not your LAN.
- The image's name can end in a version: `:latest`, which is what you get without one, is the newest release; a release's
  version (e.g. `:1.0d22`) keeps you on that one; and `:dev` is the newest development build.
- `WTF_PORT` sets the web page's port (WTF's own default is 80). WTF answers https too, on a port 363 above that one:
  here <https://localhost:8443/>; `WTF_HTTPS_PORT` sets another. Your browser warns you the first time: see
  [HTTPS](#https), below.
- `wtf-data` is a Docker volume that holds the settings and the database across upgrades. Name a different volume for
  each WTF you run.
- **Not with Docker Desktop** (Windows, macOS, or Linux): it runs containers inside a virtual machine, so WTF would
  only see that machine's network. On Windows, use the installer.

### Windows 10 or 11 (64-bit)

- The installer is not signed: that is why Windows may say "Windows protected your PC".
- It installs a Windows service, which starts at once and with Windows, and then opens WTF's page, <http://localhost/>.
- Other computers can open the page too, on a network Windows calls Private (or a domain's): WTF allows itself through
  Windows Firewall there. Not on one Windows calls Public - as it calls a network it does not know - since WTF's page and
  API have no login. To open it to yours, make the network Private: Settings > Network & internet > its Properties >
  Network profile type. (Before 1.0d22 this took a firewall rule added by hand, which is no longer needed; uninstalling
  removes it with WTF's own.)

### Ubuntu 22.04, 24.04 or 26.04, without Docker (64-bit Intel/AMD)

The `.deb` installs a systemd service, which starts at once and at boot.

### macOS

No installer yet ([#60](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues/60)).

## The first few minutes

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
  <http://localhost:8080/api> with Docker.

## Settings

The settings file is `AppSettings.json`, in:

| System  | Folder                                                    |
| :------ | :-------------------------------------------------------- |
| Windows | `C:\ProgramData\WhyTheFuckIsMyNetworkSoSlow\`             |
| Linux   | `/var/opt/WhyTheFuckIsMyNetworkSoSlow/`                   |
| Docker  | the data volume (`wtf-data`)                              |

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

Open `https://<that computer>/` - or, with Docker, `https://<that computer>:8443/`. WTF makes its own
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

## Logs

- Windows: Event Viewer, under **Windows Logs** > **Application**, source `WhyTheFuckIsMyNetworkSoSlow`.
- Linux: `journalctl -t WhyTheFuckIsMyNetworkSoSlow`
- Docker: `docker logs wtf`

## Upgrade

Install the new version over the old one - the settings and the database are kept, unless the release notes say
otherwise. With Docker, get the new image (`docker pull sophistsolutionsinc/whythefuckismynetworksoslow:latest`), stop
and remove the container (`docker stop wtf`, then `docker rm wtf`), and run the same `docker run` command again - with
the same volume.

## Uninstall

- Windows: Settings > Apps > Installed apps > "Why the Fuck is my Network So Slow" > Uninstall.
- Ubuntu: `sudo apt remove whythefuckismynetworksoslow`
- Docker: `docker stop wtf`, then `docker rm wtf` - and `docker volume rm wtf-data` to delete its data too.

Uninstalling leaves the settings and database folder (above); delete it to remove everything. On Windows it removes
WTF's firewall rules.

## Report a problem

Open an issue at <https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues>. Say what you saw and what
you expected; include the version (on the About page), your system, and the log lines from around that time.
