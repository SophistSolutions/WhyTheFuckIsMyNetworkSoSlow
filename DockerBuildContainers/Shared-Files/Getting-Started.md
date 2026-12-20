# Quick-Start Building WhyTheFuckIsMyNetworkSoSlow

```bash
mkdir Sandbox && cd Sandbox
git clone --recurse-submodules https://github.com/SophistSolutions/WhyTheFuckIsMyNetworkSoSlow.git
cd WhyTheFuckIsMyNetworkSoSlow
ThirdPartyComponents/Stroika/StroikaRoot/Build/Scripts/MakeBuildRoot
make all -j10
```

`MakeBuildRoot` makes the build root, `IntermediateFiles/` - once per checkout. `make all -j10` builds all defined
(default) configurations. Building the third-party components needs Conan 2 (`conan` on the PATH): this image has it.

Alternatively, you can replace the last step:

```bash
make all -j10
```

with:

```bash
make default-configurations
```

- review the created configurations in `IntermediateFiles/ConfigurationFiles` - perhaps making more, or different ones.

then

```bash
make CONFIGURATION=YOUR-SELECTED-CONFIGURATION all -j10
```

to build just that one configuration (building one is faster than building many).

OR

```bash
make TAGS=Unix all -j10
```

to build all configurations with the tag Unix

To learn more about Building Stroika-based applications and configurations, see
[StroikaRoot/Documentation/Building-Stroika.md](https://github.com/SophistSolutions/Stroika/blob/v3-Release/Documentation/Building-Stroika.md)
