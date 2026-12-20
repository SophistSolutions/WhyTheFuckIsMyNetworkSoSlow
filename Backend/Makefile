export TOP_ROOT	:=	$(abspath ../)/
StroikaSourceRoot		:=	$(TOP_ROOT)ThirdPartyComponents/Stroika/StroikaRoot/
SrcDir			:=	$(TOP_ROOT)Backend/


include $(StroikaSourceRoot)Build/Lib/Make/SharedMakeVariables-Default.mk

include $(StroikaSourceRoot)Build/Lib/Make/SharedBuildRules-Default.mk


SHELL=/bin/bash


all:
	@$(StroikaSourceRoot)/Build/Scripts/CheckValidConfiguration $(CONFIGURATION)
	@### NO IDEA WHY MAKEFLAGS= is needed - @todo - DEBUG - but get link error otherwise
	@$(MAKE) --directory=Sources --no-print-directory all
	@mkdir -p $(StroikaBuildsRoot)$(CONFIGURATION)/WhyTheFuckIsMyNetworkSoSlow/data/
	@cp $(StroikaBuildsRoot)$(CONFIGURATION)/ThirdPartyComponents/share/OSI-MAC-PREFIXES.txt $(StroikaBuildsRoot)$(CONFIGURATION)/WhyTheFuckIsMyNetworkSoSlow/data/


clean clobber::
	@$(StroikaSourceRoot)/Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "WhyTheFuckIsMyNetworkSoSlow/Backend $(call FUNCTION_CAPITALIZE_WORD,$@) {$(CONFIGURATION)}:"
	@$(StroikaSourceRoot)/Build/Scripts/CheckValidConfiguration $(CONFIGURATION)
	@$(MAKE) --directory=Sources --silent $@


format-code:
	@$(StroikaSourceRoot)/Build/Scripts/FormatCode Sources '*.h' '*.inl' '*.cpp'
