export TOP_ROOT	:=	$(abspath ../../)/
StroikaSourceRoot		:=	$(TOP_ROOT)ThirdPartyComponents/Stroika/StroikaRoot/
SrcDir			:=	$(TOP_ROOT)Backend/Sources/

include $(StroikaSourceRoot)Build/Lib/Make/SharedMakeVariables-Default.mk

ObjDir			:=	$(StroikaIntermediateFilesRoot)$(CONFIGURATION)/WhyTheFuckIsMyNetworkSoSlow-Backend/

include $(StroikaSourceRoot)Build/Lib/Make/SharedBuildRules-Default.mk

CPPFLAGS += -I"$(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$(StroikaIntermediateFilesRoot)$(CONFIGURATION)/WhyTheFuckIsMyNetworkSoSlow)"


TARGETEXEDir	:=	$(StroikaBuildsRoot)$(CONFIGURATION)/WhyTheFuckIsMyNetworkSoSlow/
TARGETEXE		:=	$(TARGETEXEDir)WhyTheFuckIsMyNetworkSoSlow-Backend${EXE_SUFFIX}


SubDirs=\
	Common 			\
	Discovery 		\
	IntegratedModel	\
	WebServices		\


# @todo not clear why MAKEFLAGS= line here eliminates 'warning: jobserver unavailable: using -j1.  Add '+' to parent make rule.' warning
SUBDIR_OBJS= $(foreach dir, $(SubDirs), $(shell MAKEFLAGS= $(MAKE) CONFIGURATION=$(CONFIGURATION) --directory $(dir) -s list-objs))

Objs	:=	\
	$(ObjDir)Main${OBJ_SUFFIX}\
	$(ObjDir)Service${OBJ_SUFFIX}\


VERSION_FILE_IN=$(TOP_ROOT)APP_VERSION
VERSION_FILE_OUT=$(StroikaIntermediateFilesRoot)$(CONFIGURATION)/WhyTheFuckIsMyNetworkSoSlow/AppVersion.h
$(VERSION_FILE_OUT):	$(VERSION_FILE_IN)
	@$(StroikaSourceRoot)Build/Scripts/PrintProgressLine $(MAKE_INDENT_LEVEL) "Building $(shell $(StroikaSourceRoot)Build/Scripts/SubstituteBackVariables $(abspath $@))"
	@mkdir -p $(StroikaIntermediateFilesRoot)$(CONFIGURATION)/WhyTheFuckIsMyNetworkSoSlow
	@$(StroikaSourceRoot)Build/Scripts/MakeVersionFile $(VERSION_FILE_IN) $(VERSION_FILE_OUT) AppCPlusPlusVersion AppVersion


all:
	@$(StroikaSourceRoot)/Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "Building WhyTheFuckIsMyNetworkSoSlow/Backend:"
	@mkdir -p $(TARGETEXEDir)
	@$(MAKE) --silent $(VERSION_FILE_OUT) MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1))
	@for s in ${SubDirs}; do $(MAKE) --directory $${s} -s MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) all; done
	@$(MAKE) --silent $(TARGETEXE) MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1))


Objs += $(SUBDIR_OBJS)

$(TARGETEXE):	$(Objs) $(StroikaLibs)
	@$(StroikaSourceRoot)Build/Scripts/PrintProgressLine $(MAKE_INDENT_LEVEL) "Linking `$(StroikaSourceRoot)Build/Scripts/SubstituteBackVariables $@`" "... "
	@if [ $(ECHO_BUILD_LINES) -eq 1 ]; then\
	    $(StroikaSourceRoot)Build/Scripts/PrintProgressLine $$(($(MAKE_INDENT_LEVEL)+1)) '$(call DEFAULT_LINK_LINE,$@, stroika-frameworks)';\
	fi
	@$(call DEFAULT_LINK_LINE,$@, stroika-frameworks)


clean::
	@rm -f $(SUBDIR_OBJS) $(VERSION_FILE_OUT)
