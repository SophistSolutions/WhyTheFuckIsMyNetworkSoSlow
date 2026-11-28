# Getting started with WTF

WTF ("Why The Fuck Is My Network So Slow") runs as a service on one computer on your network. It finds the networks
and devices that computer can see, keeps their history, and shows them in a web page. It is early work: today it is a
good map of what is on your network, but it does little monitoring yet.

## Quick start

**Linux, with Docker:**

```bash
docker run -d --name wtf --network host --restart unless-stopped -e WTF_PORT=8080 \
    -v wtf-data:/var/opt/WhyTheFuckIsMyNetworkSoSlow sophistsolutionsinc/whythefuckismynetworksoslow
```

Then open <http://localhost:8080/> - or `http://<that computer>:8080/` from another one.

**Windows 10 or 11:** from the newest release on the
[Releases page](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/releases), download the `.msi` (under
**Assets**) and run it. Then open <http://localhost/>.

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
- `WTF_PORT` sets the web page's port (WTF's own default is 80).
- `wtf-data` is a Docker volume that holds the settings and the database across upgrades. Name a different volume for
  each WTF you run.
- **Not with Docker Desktop** (Windows, macOS, or Linux): it runs containers inside a virtual machine, so WTF would
  only see that machine's network. On Windows, use the installer.

### Windows 10 or 11 (64-bit)

1. On the [Releases page](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/releases), open the newest
   release (the top one), and under **Assets** download `WhyTheFuckIsMyNetworkSoSlow-Windows-<version>-x86_64.msi`. Run
   it.
2. Windows may say "Windows protected your PC": the installer is not signed. Click **More info**, then **Run anyway**.
3. It installs a Windows service, which starts at once and with Windows. Open <http://localhost/>.
4. Only this computer can open the page: Windows Firewall blocks WTF's port to the others, and neither WTF nor its
   installer opens it. To open it to your network - one Windows calls Private (Settings > Network & internet) - run this
   in an administrator PowerShell, with your `WebServerPort` in place of 80 if you set one:
   ```powershell
   New-NetFirewallRule -DisplayName "WhyTheFuckIsMyNetworkSoSlow Web Page" -Direction Inbound -Protocol TCP -LocalPort 80 -Action Allow -Profile Private,Domain
   ```
   Then open `http://<that computer's name or address>/` from another computer.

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

### The port

WTF serves its web page and API on one port, 80 unless `WebServerPort` says otherwise:

```json
{
    "WebServerPort": 8080
}
```

(keep the other settings in the file as they are). Pick a port nothing else on that computer uses - a web server, say.
To see what is using a port: `netstat -ano | findstr :80` on Windows, `sudo ss -ltnp | grep :80` on Linux. On Windows,
move a firewall rule you added (Install, above) to the new port, in an administrator PowerShell:
`Set-NetFirewallRule -DisplayName "WhyTheFuckIsMyNetworkSoSlow Web Page" -LocalPort 8080`

If the port is taken, WTF logs an error ending "while binding to INADDR_ANY:80, while constructing webserver" - "Address
already in use" on Linux, "Only one usage of each socket address ..." on Windows - and stops, within a minute; on Linux,
systemd tries again every few seconds.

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

Uninstalling leaves the settings and database folder (above); delete it to remove everything. On Windows it also leaves
a firewall rule you added (Install, above): `Remove-NetFirewallRule -DisplayName "WhyTheFuckIsMyNetworkSoSlow Web Page"`,
in an administrator PowerShell, removes it.

## 7. Report a problem

Open an issue at <https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/issues>. Say what you saw and what
you expected; include the version (on the About page), your system, and the log lines from around that time.
