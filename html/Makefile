### MAKEFILE TODO
###		@todo	dont rebuild if not needed (so add dependencies)
###		@todo	use files to track various things so we can skip steps making this build faster - like if we did check
###				for preqequisites, or more importantly already built html
export TOP_ROOT		:=	$(abspath ../)/
StroikaSourceRoot			:=	$(TOP_ROOT)ThirdPartyComponents/Stroika/StroikaRoot/

include $(StroikaSourceRoot)Build/Lib/Make/SharedMakeVariables-Default.mk

PER_CONFIGURATION_BUILDS_DIR:=$(shell realpath --canonicalize-missing $(StroikaBuildsRoot)$(CONFIGURATION)/WhyTheFuckIsMyNetworkSoSlow/html)/
#lose trailing / on PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_ because on macos make THATDIR doesn't work with trailing slash (old WEIRD_MACOS_MAKEFILE_DIR_BUG -  MacOS XCode 10 - GNU Make 3.81)
PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_:=$(shell realpath --canonicalize-missing $(StroikaIntermediateFilesRoot)$(CONFIGURATION)/WhyTheFuckIsMyNetworkSoSlow/html)

all:
	@$(StroikaSourceRoot)/Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "WhyTheFuckIsMyNetworkSoSlow/HTML Build:"
ifeq ($(CONFIGURATION),)
	@echo "Cannot complete build without a configuraiton" && exit 1;
endif
	@$(MAKE) --silent MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) $(PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_)
	@$(MAKE) --silent MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) $(PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_)/TOOLS_CHECKED
	@${MAKE} --silent MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) $(PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_)/dist

clean clobber:
	@$(StroikaSourceRoot)/Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "WhyTheFuckIsMyNetworkSoSlow/HTML $(call FUNCTION_CAPITALIZE_WORD,$@) {$(CONFIGURATION)}:"
ifeq ($(CONFIGURATION),)
	@rm -rf $(StroikaIntermediateFilesRoot)*/WhyTheFuckIsMyNetworkSoSlow/html
	@if [ "$@" = "clobber" ] ; then \
		rm -rf $(StroikaBuildsRoot)*/WhyTheFuckIsMyNetworkSoSlow/html;\
	fi
endif
ifneq ($(CONFIGURATION),)
	@#rm -f src/*.js
	@rm -rf $(PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_)
	@if [ "$@" = "clobber" ] ; then \
		rm -rf $(PER_CONFIGURATION_BUILDS_DIR);\
	fi
endif

check-prerequisites:
	@$(StroikaSourceRoot)/Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "Checking HTML prerequisites:"
	@#todo - check if right version of node/npm installed?
	@$(StroikaSourceRoot)/Build/Scripts/PrintLevelLeader $$(($(MAKE_INDENT_LEVEL)+1)) && sh -c "(type node 2> /dev/null) || ($(StroikaSourceRoot)/Build/Scripts/GetMessageForMissingTool node && exit 1)"
	@$(StroikaSourceRoot)Build/Scripts/PrintLevelLeader $$(($(MAKE_INDENT_LEVEL)+1)) && sh -c "(type npm 2> /dev/null) || ($(StroikaSourceRoot)Build/Scripts/GetMessageForMissingTool npm && exit 1)"

$(PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_)/dist: $(PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_)
	@$(StroikaSourceRoot)/Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "npm install ( log2 "`$(StroikaSourceRoot)Build/Scripts/SubstituteBackVariables ${PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_}`"/NPM-Install.txt ) ..."
	@cd $(PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_) && npm i > ${PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_}/NPM-Install.txt 2>&1
	@# the Quasar build only strips the types; a type error fails the build, showing the errors
	@$(StroikaSourceRoot)Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "Type checking ( log2 "`$(StroikaSourceRoot)Build/Scripts/SubstituteBackVariables ${PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_}`"/Typecheck.txt ) ..."
	@cd $(PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_) && npm run typecheck > ${PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_}/Typecheck.txt 2>&1 || (cat ${PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_}/Typecheck.txt; exit 1)
	@$(StroikaSourceRoot)Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "Building ( log2 "`$(StroikaSourceRoot)Build/Scripts/SubstituteBackVariables ${PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_}`"/Build.txt ) ..."
	@cd $(PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_) && npm run build > ${PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_}/Build.txt 2>&1
	@$(StroikaSourceRoot)Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "Copying to:" `$(StroikaSourceRoot)Build/Scripts/SubstituteBackVariables ${PER_CONFIGURATION_BUILDS_DIR}` "..."
	@rm -rf ${PER_CONFIGURATION_BUILDS_DIR} && mkdir -p ${PER_CONFIGURATION_BUILDS_DIR} && cp -r $(PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_)/dist/spa/* ${PER_CONFIGURATION_BUILDS_DIR}


SRC_FILES2Link_:=
SRC_FILES2Link_ += $(wildcard .env*)
SRC_FILES2Link_ += public
SRC_FILES2Link_ += src
SRC_FILES2Link_ += Makefile
SRC_FILES2Link_ += $(wildcard *.js *.ts)
SRC_FILES2Link_ += $(wildcard *.json)
SRC_FILES2Link_ += $(wildcard *.html)
SRC_FILES2Link_ += .eslintignore .eslintrc.js .prettierrc


$(PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_)/TOOLS_CHECKED:
	@$(MAKE) check-prerequisites --no-print-directory
	@touch $(PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_)/TOOLS_CHECKED


$(PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_):
	@$(StroikaSourceRoot)Build/Scripts/PrintProgressLine $(MAKE_INDENT_LEVEL) "Preparing symbolic links for "`$(StroikaSourceRoot)Build/Scripts/SubstituteBackVariables $@` "... "
	@rm -rf $@ && mkdir -p $@
	@for i in ${SRC_FILES2Link_}; do cp -r `pwd`/$$i $(PER_CONFIGURATION_THIS_INTERMEDIATEFILES_DIR_NOSLASH_)/$$i; done

