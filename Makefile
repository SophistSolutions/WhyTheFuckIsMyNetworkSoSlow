export TOP_ROOT	:=	$(abspath ./)/
StroikaSourceRoot	:=	$(TOP_ROOT)ThirdPartyComponents/Stroika/StroikaRoot/

ifeq (,$(wildcard $(StroikaSourceRoot)Makefile))
$(warning "*** Submodules missing: perhaps you should run `git submodule update --init --recursive` ***")
endif

include $(StroikaSourceRoot)Build/Lib/Make/SharedMakeVariables-Default.mk


#not parallel because submakefiles use parallelism, but generally best to sequence these top level requests. Like if you say
# make clobber all you don't want those to happen at the same time. And make libraries samples wouldn't really work since all the libraries
# have to be built before the samples etc...
.NOTPARALLEL:

#Handy shortcut
CONFIGURATION_TAGS?=$(TAGS)

APPLY_CONFIGS=$(or \
				$(CONFIGURATION), \
				$(if $(CONFIGURATION_TAGS), \
					$(shell $(StroikaDirectoryLayoutEnv) $(StroikaSourceRoot)Build/Scripts/GetConfigurations --config-tags "$(CONFIGURATION_TAGS)"),\
					$(if $(filter clobber, $(MAKECMDGOALS)),\
						$(shell $(StroikaDirectoryLayoutEnv) $(StroikaSourceRoot)Build/Scripts/GetConfigurations --all --quiet),\
						$(shell $(StroikaDirectoryLayoutEnv) $(StroikaSourceRoot)Build/Scripts/GetConfigurations --all-default)\
					)\
				)\
			)

all:
	@$(StroikaSourceRoot)Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "Building WhyTheFuckIsMyNetworkSoSlow all{$(CONFIGURATION)}:"
	@$(MAKE) -silent $(StroikaIntermediateFilesRoot)ASSURE_DEFAULT_CONFIGURATIONS_BUILT MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1))
ifeq ($(CONFIGURATION),)
	@#Cannot use APPLY_CONFIGS here because ConfigurationFiles may have changed and evaluated before here
	@for i in `$(StroikaSourceRoot)Build/Scripts/GetConfigurations --config-tags "$(CONFIGURATION_TAGS)" --all-default` ; do\
		$(MAKE) --no-print-directory --silent all CONFIGURATION=$$i MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) || exit $$?;\
	done
else
	@# Stroika's libraries for the configuration - which applies it, writing its preset here (CMakeUserPresets.json) - the
	@# web UI, then the service (Backend), by that preset (CMakeLists.txt)
	@$(MAKE) --directory=ThirdPartyComponents --no-print-directory all MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1))
	@$(StroikaSourceRoot)/Build/Scripts/CheckValidConfiguration $(CONFIGURATION)
	@$(MAKE) --directory=html --no-print-directory  MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) all
	@$(StroikaSourceRoot)Build/Scripts/PrintProgressLine $$(($(MAKE_INDENT_LEVEL)+1)) "Building WhyTheFuckIsMyNetworkSoSlow/Backend {$(CONFIGURATION)}:"
	@$(StroikaCDResolvingSymbolicLinks) && $(StroikaFindCMake) && "$$cmake_" --preset $(CONFIGURATION)
	@$(StroikaCDResolvingSymbolicLinks) && $(StroikaFindCMake) && $(StroikaFindJobs) && env -u MAKEFLAGS -u MFLAGS $${jobs_:+CMAKE_BUILD_PARALLEL_LEVEL=$$jobs_} "$$cmake_" --build --preset $(CONFIGURATION)
	@$(MAKE) --silent installers MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1))
endif


$(StroikaIntermediateFilesRoot)ASSURE_DEFAULT_CONFIGURATIONS_BUILT:
ifeq ($(shell $(StroikaDirectoryLayoutEnv) $(StroikaSourceRoot)Build/Scripts/GetConfigurations --quiet),)
	@$(MAKE) -silent default-configurations MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1))
endif


### WTF uses no MongoDB (its database is a LocalDocumentDB or SQLite): so no mongo-cxx-driver, one of the slowest
### third-party components to build
STROIKA_CONFIG_PARAMS_COMMON=--mongo-cxx-driver no

STROIKA_CONFIG_PARAMS_DEBUG=--apply-default-debug-flags
STROIKA_CONFIG_PARAMS_RELEASE=--apply-default-release-flags
ifneq ($(filter Windows,$(StroikaHostOSNames)),)
### address sanitizer on Windows produces lots of non-obvious errors (probably false positive).
### anyhow, disable for a little bit until we have time to look into it
### 	- Opened MSFT issue - https://developercommunity.visualstudio.com/t/https:developercommunityvisualstudio/1470855?entry=myfeedback
###		ASAN works, so you can re-enable it occasionally, but it really slows things down alot and pollutes the debug log
###		with TONS of spurrious nonsense, so best to leave disabled.
### 		-- LGP 2021-07-08
STROIKA_CONFIG_PARAMS_DEBUG += --sanitize none
### WTF is an application, not a library, so it targets only the newest Visual Studio: fail if it is missing, rather
### than build with an older one
STROIKA_CONFIG_PARAMS_COMMON += --build-platform VisualStudio.Net-2026
endif



### Stroika fixes WTF carries until a Stroika release has them - ThirdPartyComponents/Stroika/Patches - applied before
### Stroika's scripts or sources are used
.PHONY: apply-stroika-patches
apply-stroika-patches:
	@$(MAKE) --directory=ThirdPartyComponents/Stroika --no-print-directory apply-patches MAKE_INDENT_LEVEL=$(MAKE_INDENT_LEVEL)


.PHONY: default-configurations
default-configurations:	apply-stroika-patches
	@$(StroikaSourceRoot)Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) Configuring...
ifeq ($(DETECTED_HOST_OS), Darwin)
	@(export MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) && cd $(StroikaSourceRoot) && ./configure Debug --build-by-default $(DETECTED_HOST_OS) --config-tag Unix $(STROIKA_CONFIG_PARAMS_COMMON) $(STROIKA_CONFIG_PARAMS_DEBUG));
	@(export MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) && cd $(StroikaSourceRoot) && ./configure Release --build-by-default $(DETECTED_HOST_OS) --config-tag Unix $(STROIKA_CONFIG_PARAMS_COMMON) $(STROIKA_CONFIG_PARAMS_RELEASE));
else ifneq ($(filter Windows,$(StroikaHostOSNames)),)
	@(export MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) && cd $(StroikaSourceRoot) && ./configure Debug --arch x86_64 --build-by-default never --config-tag Windows --config-tag x86_64 $(STROIKA_CONFIG_PARAMS_COMMON) $(STROIKA_CONFIG_PARAMS_DEBUG));
	@(export MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) && cd $(StroikaSourceRoot) && ./configure Release --arch x86_64 --build-by-default never --config-tag Windows --config-tag x86_64 $(STROIKA_CONFIG_PARAMS_COMMON) $(STROIKA_CONFIG_PARAMS_RELEASE));
	@(export MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) && cd $(StroikaSourceRoot) && ./configure Release-Logging --arch x86_64 --build-by-default Windows --config-tag Windows --config-tag x86_64 --trace2file enable $(STROIKA_CONFIG_PARAMS_COMMON) $(STROIKA_CONFIG_PARAMS_RELEASE));
	@(export MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) && cd $(StroikaSourceRoot) && ./configure Debug-x86 --arch x86 --build-by-default never --config-tag Windows --config-tag x86 $(STROIKA_CONFIG_PARAMS_COMMON) $(STROIKA_CONFIG_PARAMS_DEBUG));
	@(export MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) && cd $(StroikaSourceRoot) && ./configure Debug-x86_64 --arch x86_64 --build-by-default Windows --config-tag Windows --config-tag x86_64 $(STROIKA_CONFIG_PARAMS_COMMON) $(STROIKA_CONFIG_PARAMS_DEBUG));
	@(export MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) && cd $(StroikaSourceRoot) && ./configure Release-x86 --arch x86 --build-by-default Windows --config-tag Windows --config-tag x86 $(STROIKA_CONFIG_PARAMS_COMMON) $(STROIKA_CONFIG_PARAMS_RELEASE));
	@(export MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) && cd $(StroikaSourceRoot) && ./configure Release-x86_64 --arch x86_64 --build-by-default Windows --config-tag Windows --config-tag x86_64 $(STROIKA_CONFIG_PARAMS_COMMON) $(STROIKA_CONFIG_PARAMS_RELEASE));
	@(export MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) && cd $(StroikaSourceRoot) && ./configure Profile --arch x86_64 --build-by-default never --config-tag Windows --config-tag x86_64 --append-extra-suffix-linker-args -PROFILE $(STROIKA_CONFIG_PARAMS_COMMON) $(STROIKA_CONFIG_PARAMS_RELEASE));
else
	@#each distro's default g++, and ARM cross g++ - name a version only when one is needed (a compiler bug, say)
	@(export MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) && cd $(StroikaSourceRoot) && ./configure Debug --build-by-default $(DETECTED_HOST_OS) --config-tag Unix --only-if-has-compiler --compiler-driver 'g++' $(STROIKA_CONFIG_PARAMS_COMMON) $(STROIKA_CONFIG_PARAMS_DEBUG));
	@(export MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) && cd $(StroikaSourceRoot) && ./configure Release --build-by-default $(DETECTED_HOST_OS) --config-tag Unix --only-if-has-compiler --compiler-driver 'g++' $(STROIKA_CONFIG_PARAMS_COMMON) $(STROIKA_CONFIG_PARAMS_RELEASE));
	@(export MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) && cd $(StroikaSourceRoot) && ./configure Release-Logging --config-tag Unix --only-if-has-compiler --compiler-driver 'g++' $(STROIKA_CONFIG_PARAMS_COMMON) --trace2file enable $(STROIKA_CONFIG_PARAMS_RELEASE));
	@(export MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) && cd $(StroikaSourceRoot) && ./configure raspberrypi-release --build-by-default $(DETECTED_HOST_OS) --config-tag Unix --config-tag raspberrypi --apply-default-release-flags --only-if-has-compiler --compiler-driver 'arm-linux-gnueabihf-g++' --cross-compiling true);
	@(export MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) && cd $(StroikaSourceRoot) && ./configure raspberrypi-debug --build-by-default $(DETECTED_HOST_OS) --config-tag Unix --config-tag raspberrypi --apply-default-debug-flags --only-if-has-compiler --trace2file enable --compiler-driver 'arm-linux-gnueabihf-g++' --cross-compiling true --append-CXXFLAGS -Wno-psabi);
endif
	@$(StroikaSourceRoot)Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "Applying configuration(s) to vscode:"
	@for i in `$(StroikaSourceRoot)Build/Scripts/GetConfigurations --all` ; do\
		$(StroikaSourceRoot)Build/Scripts/ApplyConfiguration --only-vscode $$i;\
	done

apply-configurations-to-vscode:
	@$(StroikaSourceRoot)Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "Applying configuration(s) to vscode:"
	@for i in $(APPLY_CONFIGS) ; do\
		MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) $(StroikaSourceRoot)Build/Scripts/ApplyConfiguration --only-vscode $$i;\
	done

list-configurations list-configuration-tags:
	@$(MAKE) --directory $(StroikaSourceRoot) --silent CONFIGURATION_TAGS="$(CONFIGURATION_TAGS)" $@

apply-configuration apply-configurations-if-needed reconfigure:	apply-stroika-patches
	@$(MAKE) --directory $(StroikaSourceRoot) --silent CONFIGURATION_TAGS="$(CONFIGURATION_TAGS)" $@

# each configuration applied - WTF's default configurations made first, if there are none: what it implies written - its
# CMake preset, and VS Code's settings. Run it before opening an IDE
apply-configurations:	apply-stroika-patches $(StroikaIntermediateFilesRoot)ASSURE_DEFAULT_CONFIGURATIONS_BUILT
	@$(MAKE) --directory $(StroikaSourceRoot) --silent CONFIGURATION_TAGS="$(CONFIGURATION_TAGS)" $@

# DEPRECATED (Stroika v3.0d26): make apply-configurations
project-files:	apply-configurations

distclean:
	@$(StroikaSourceRoot)/Build/Scripts/PrintProgressLine $(MAKE_INDENT_LEVEL) "WhyTheFuckIsMyNetworkSoSlow $(call FUNCTION_CAPITALIZE_WORD,$@):"
ifneq ($(CONFIGURATION),)
	$(error "make distclean applies to all configurations - and deletes all configurations")
endif
	@# first: every make here needs the build root, which Stroika's distclean deletes
	@$(MAKE) --directory=ThirdPartyComponents/Stroika --no-print-directory unapply-patches MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1))
	@$(MAKE) --no-print-directory clobber MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1))
	-@$(MAKE) --no-print-directory --directory $(StroikaSourceRoot) --silent $@ MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1))
	@# last: the makes above need the build root; ConfigurationFiles/ is where the configurations were before Stroika v3.0d26
	@rm -rf $(patsubst %/,%,$(StroikaBuildsRoot) $(StroikaIntermediateFilesRoot)) $(TOP_ROOT)ConfigurationFiles

clean clobber:
ifeq ($(CONFIGURATION),)
	@$(StroikaSourceRoot)/Build/Scripts/PrintProgressLine $(MAKE_INDENT_LEVEL) "WhyTheFuckIsMyNetworkSoSlow $(call FUNCTION_CAPITALIZE_WORD,$@):"
ifeq ($(CONFIGURATION_TAGS),)
	@if [ "$@" = "clobber" ] ; then \
		$(StroikaClobberIntermediateFiles); rm -rf $(StroikaBuildsRoot)*;\
	fi
	@if [ "$@" = "clean" ] ; then \
		rm -rf $(StroikaIntermediateFilesRoot)*/WhyTheFuckIsMyNetworkSoSlow* $(StroikaIntermediateFilesRoot)*/CMake/App;\
	fi
	@$(MAKE) --silent --directory html $@ MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1));
	@$(MAKE) --silent --directory ThirdPartyComponents $@ MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1));
else
	@for i in $(APPLY_CONFIGS) ; do\
		$(MAKE) --no-print-directory $@ CONFIGURATION=$$i MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1));\
	done
endif
else
	@$(StroikaSourceRoot)/Build/Scripts/PrintProgressLine $(MAKE_INDENT_LEVEL) "WhyTheFuckIsMyNetworkSoSlow $(call FUNCTION_CAPITALIZE_WORD,$@) {$(CONFIGURATION)}:"
	@# the service's CMake build (its preset's build directory), then the web UI's, then Stroika's
	@rm -rf $(StroikaIntermediateFilesRoot)$(CONFIGURATION)/CMake/App
	@$(MAKE) --directory html --no-print-directory $@ MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1))
	@$(MAKE) --directory ThirdPartyComponents --no-print-directory $@ MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1))
endif

.PHONY: installers installer-deb installer-rpm installer-wix
installers installer-deb installer-rpm installer-wix:   $(TARGETEXE)
	@$(StroikaSourceRoot)/Build/Scripts/PrintProgressLine $(MAKE_INDENT_LEVEL) "Building Installers:"
	@$(MAKE) --no-print-directory --directory Installers MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) $@


update-submodules:
	git submodule update --init --recursive


STROIKA_COMMIT?=v3-Release
latest-submodules:
	@$(StroikaSourceRoot)/Build/Scripts/PrintProgressLine $(MAKE_INDENT_LEVEL) "WTF $(call FUNCTION_CAPITALIZE_WORD,$@):"
	@$(MAKE) --directory=ThirdPartyComponents/Stroika --no-print-directory unapply-patches MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1))
	@$(StroikaSourceRoot)/Build/Scripts/PrintProgressLine $$(($(MAKE_INDENT_LEVEL)+1)) "Checkout Latest Stroika (STROIKA_COMMIT=${STROIKA_COMMIT})"
	@(cd $(StroikaSourceRoot) && git checkout $(STROIKA_COMMIT) --quiet && git pull --quiet)


format-code:
	@$(StroikaSourceRoot)Build/Scripts/FormatCode Backend/Sources '*.h' '*.inl' '*.cpp'


INSTALLER_TAG=$(shell $(StroikaSourceRoot)/Build/Scripts/ExtractVersionInformation APP_VERSION FullVersionString)
define CopyFileIf_
	if [ -e $(StroikaBuildsRoot)${1}/WhyTheFuckIsMyNetworkSoSlow/${2} ] ; then\
    	cp $(StroikaBuildsRoot)${1}/WhyTheFuckIsMyNetworkSoSlow/${2} Release-$(INSTALLER_TAG)/${3};\
		echo "Added Release-$(INSTALLER_TAG)/${3}";\
	else\
		echo "Skipped Release-$(INSTALLER_TAG)/${3}";\
	fi
endef
release-directory:
	@rm -rf Release-$(INSTALLER_TAG) && mkdir Release-$(INSTALLER_TAG)
	@$(call CopyFileIf_,Debug,whythefuckismynetworksoslow-$(INSTALLER_TAG).Linux.x86_64.deb,whythefuckismynetworksoslow-$(INSTALLER_TAG)-Debug.Linux.x86_64.deb)
	@$(call CopyFileIf_,Release,whythefuckismynetworksoslow-$(INSTALLER_TAG).Linux.x86_64.deb,whythefuckismynetworksoslow-$(INSTALLER_TAG).Linux.x86_64.deb)
	@$(call CopyFileIf_,raspberrypi-debug,whythefuckismynetworksoslow-$(INSTALLER_TAG).Linux.armhf.deb,whythefuckismynetworksoslow-$(INSTALLER_TAG)-Debug.Linux.armhf.deb)
	@$(call CopyFileIf_,raspberrypi-release,whythefuckismynetworksoslow-$(INSTALLER_TAG).Linux.armhf.deb,whythefuckismynetworksoslow-$(INSTALLER_TAG).Linux.armhf.deb)
	@$(call CopyFileIf_,Debug-U-64,WhyTheFuckIsMyNetworkSoSlow-Windows-x86_64-Debug-U-64.msi,WhyTheFuckIsMyNetworkSoSlow-$(INSTALLER_TAG)-Debug.Windows.x86_64.msi)
	@$(call CopyFileIf_,Release-U-32,WhyTheFuckIsMyNetworkSoSlow-Windows-x86-Release-U-32.msi,WhyTheFuckIsMyNetworkSoSlow-$(INSTALLER_TAG).Windows.x86.msi)
	@$(call CopyFileIf_,Release-U-64,WhyTheFuckIsMyNetworkSoSlow-Windows-x86_64-Release-U-64.msi,WhyTheFuckIsMyNetworkSoSlow-$(INSTALLER_TAG).Windows.x86_64.msi)
