# Making a release

The installers come from the release commit's CI run (build-N-test, on `v1-Release`), attached to a GitHub release
unzipped, one file per platform, named for it - so a tester downloads one file and runs it.

1. **Security warnings**, first, as a fix needs testing: in `html/`, on `v1-Dev`, `npm audit --package-lock-only` lists the
   known security problems of the web UI's packages. Hold the release only for one in code that WTF uses: the pages use few
   of those packages (`dependencies` in `html/package.json`, but not `@quasar/cli`), and the others only build the pages.
   GitHub's own list (Security > Dependabot) is about the default branch, `v1-Release`, so about the last release's
   packages. Neither list covers OpenSSL, libcurl, SQLite and boost: they come with Stroika.

2. **Release notes**: a `### <VER> {<date>}` section at the top of Release-Notes.md's History - from
   `git log --no-merges <previous release's tag>..v1-Dev` and the issues closed since. Its TLDR becomes the GitHub
   release's notes (below), so it is for people trying WTF, and says anything an upgrade loses or changes (the database,
   a setting): Reference.md's Upgrade section promises that. Then Change-Details.

3. **APP_VERSION**: drop the `x` (`1.0d21x` -> `1.0d21`), in the notes' commit ("release 1.0d21"). The build puts it in the
   executable and the installers' names, and CI tags the Docker image with it - and `:latest` for a version without an
   `x` - so it must be right before the push to `v1-Release`.

4. **Build images**: CI builds the release in WTF's build images, so `DockerBuildContainers/Makefile`'s
   `STROIKA_BUILD_IMAGE_TAG` must name a Stroika release, not `v3`, and the images must be rebuilt since it last changed
   (the `build-Dev-Docker-Containers` workflow, on `v1-Dev`).

5. **Push `v1-Dev`**, and wait for its build-N-test run to go green.

6. **Test installs** of that run's installers, before `v1-Release` moves: that push publishes the Docker image as
   `:<VER>` and `:latest`, and `v1-Release` only moves forward. Its ubuntu `.deb` on a Linux machine, and its `.msi` on a
   Windows one - each over the previous release where one is installed, as a user upgrades. On each, `/api/v1/about`
   names the new version, `/api/v1/healthcheck` says ok, and within a few minutes the UI's Devices and Networks pages
   show devices seen since the install. A problem: fix it on `v1-Dev`, and back to 5.

   ```bash
   RUN=<v1-Dev run id>; R=SophistSolutions/WhyTheFuckIsMyNetworkSoSlow   # gh run list -R $R -b v1-Dev -L 3
   gh run download $RUN -R $R -n "ubuntu-26.04 (Release) Installers" -D test-deb
   gh run download $RUN -R $R -n "Installer (windows-vs2k26-x86_64-Release)" -D test-msi
   ```

   On Linux, `sudo apt install ./test-deb/*.deb` - or `sudo dpkg -i`, if that version is already installed.

7. **Push `v1-Release`**: fast-forward it to `v1-Dev` (`git push origin v1-Dev:v1-Release` - `v1-Release` has no commits
   of its own). Wait for that build-N-test run to go green.

8. Take that `v1-Release` run's ID (`gh run list -R SophistSolutions/WhyTheFuckIsMyNetworkSoSlow -b v1-Release -L 3`),
   and in an empty directory:

   ```bash
   RUN=<run id>; VER=<version, e.g. 1.0d21>; R=SophistSolutions/WhyTheFuckIsMyNetworkSoSlow
   gh run download $RUN -R $R -n "Installer (windows-vs2k26-x86_64-Release)" -D win
   mv win/*.msi WhyTheFuckIsMyNetworkSoSlow-Windows-$VER-x86_64.msi
   for u in 22.04 24.04 26.04; do
       gh run download $RUN -R $R -n "ubuntu-$u (Release) Installers" -D u$u
       mv u$u/*.deb whythefuckismynetworksoslow-$VER-ubuntu-${u}_x86_64.deb
   done
   ```

9. Write the release's notes (below) to `notes.md` - one line per paragraph or list item, as GitHub shows each line
   break - then
   `gh release create $VER -R $R --target v1-Release --prerelease --title "$VER {<date>}" --notes-file notes.md *.msi *.deb`

10. The Docker image: CI pushed it with the release commit - check that run's `docker-image` job, and that Docker Hub has
   `sophistsolutionsinc/whythefuckismynetworksoslow:$VER` (and `:latest`). By hand, if need be:
   [Installers/Docker/ReadMe.md](Installers/Docker/ReadMe.md).

11. **Start the next version** on `v1-Dev`: APP_VERSION `1.0d22x` ("start 1.0d22x").

12. **Update the web UI's packages**, as the new version's first change, so that they are in use for all of its
    development: in `html/`, `npm update --package-lock-only` moves `package-lock.json` to the newest versions that
    `package.json` allows. Then build, and look at each page. What `npm audit --package-lock-only` still lists needs a new
    major version of a package, in `package.json`: make each such change by itself, not with `npm audit fix --force`.
    Dependabot's own pull requests are turned off: they go to `v1-Release`, which has no commits of its own.

## The release's notes

The TLDR from Release-Notes.md, then:

```markdown
## Install

- **Linux, with Docker**: `docker run -d --name wtf --network host --restart unless-stopped -e WTF_PORT=8080 -v wtf-data:/var/opt/WhyTheFuckIsMyNetworkSoSlow sophistsolutionsinc/whythefuckismynetworksoslow:<VER>` - then open http://localhost:8080/
- **Windows 10/11**: download [WhyTheFuckIsMyNetworkSoSlow-Windows-<VER>-x86_64.msi](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/releases/download/<VER>/WhyTheFuckIsMyNetworkSoSlow-Windows-<VER>-x86_64.msi) and run it (it is not signed: if Windows says "Windows protected your PC", click More info, then Run anyway). Then open http://localhost/
- **Ubuntu without Docker**: download the `.deb` for your version - [22.04](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/releases/download/<VER>/whythefuckismynetworksoslow-<VER>-ubuntu-22.04_x86_64.deb), [24.04](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/releases/download/<VER>/whythefuckismynetworksoslow-<VER>-ubuntu-24.04_x86_64.deb), [26.04](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/releases/download/<VER>/whythefuckismynetworksoslow-<VER>-ubuntu-26.04_x86_64.deb) - then `sudo apt install ./<that file>`, and open http://localhost/

[Reference](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/blob/<VER>/Documentation/Reference.md) has the details: settings, https, logs, upgrading, uninstalling.

## Details

[Release-Notes.md](https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow/blob/<VER>/Release-Notes.md)
```
