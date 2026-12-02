export TOP_ROOT		?=	$(shell realpath ../../)/
export StroikaRoot	?=	$(shell realpath StroikaRoot)/

include $(StroikaRoot)Build/Lib/Make/SharedMakeVariables-Default.mk

all:	apply-patches
	@$(StroikaRoot)/Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "ThirdPartyComponents/Stroika-Import Build {$(CONFIGURATION)}:"
	@$(StroikaRoot)/Build/Scripts/CheckValidConfiguration $(CONFIGURATION)
	@$(MAKE) --directory=StroikaRoot --no-print-directory libraries CONFIGURATION=$(CONFIGURATION) MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1)) QUICK_BUILD=1
	@$(StroikaRoot)/Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "ThirdPartyComponents/Stroika-Import Build Stroika CONFIGURATION=$(CONFIGURATION)...done"


### Patches/<V>/*.patch: fixes WTF needs in Stroika V (StroikaRoot's STROIKA_VERSION) until a Stroika release has them,
### each applied to StroikaRoot's sources once. A directory for another version is not applied: the Stroika upgrade that
### passed it deletes it (AGENTS.md, Upgrading Stroika). A header edit rebuilds nothing, so a configuration whose
### Stroika libraries were built before a patch was applied needs make CONFIGURATION=<C> clobber.
### (safe.directory: in a build container, the mounted checkout's owner is another user, whose repository git would
### otherwise refuse)
PATCHES_DIR_	:=	Patches/$(shell cat $(StroikaRoot)STROIKA_VERSION)
GIT_STROIKA_	:=	git -c safe.directory='*' -C $(StroikaRoot)

.PHONY:	apply-patches unapply-patches
apply-patches:
	@for d in $(filter-out $(PATCHES_DIR_)/,$(wildcard Patches/*/)) ; do \
		$(StroikaRoot)Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "WARNING: ThirdPartyComponents/Stroika/$$d is for another Stroika version: not applied";\
	done
	@for p in $(wildcard $(PATCHES_DIR_)/*.patch) ; do \
		if $(GIT_STROIKA_) apply --cached --reverse --check $(CURDIR)/$$p 2> /dev/null ; then \
			$(StroikaRoot)Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "WARNING: ThirdPartyComponents/Stroika/$$p is in Stroika's own sources now: delete it";\
		elif $(GIT_STROIKA_) apply --reverse --check $(CURDIR)/$$p 2> /dev/null ; then \
			: ;\
		elif $(GIT_STROIKA_) apply $(CURDIR)/$$p ; then \
			$(StroikaRoot)Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "Applied Stroika patch ThirdPartyComponents/Stroika/$$p (a configuration built before it needs make clobber)";\
		else \
			$(StroikaRoot)Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "ERROR: ThirdPartyComponents/Stroika/$$p does not apply to StroikaRoot";\
			exit 1;\
		fi;\
	done

### Removes the patches applied (none of Stroika's own sources): for make distclean, and so the submodule can move
unapply-patches:
	@for p in $(wildcard $(PATCHES_DIR_)/*.patch) ; do \
		if ! $(GIT_STROIKA_) apply --cached --reverse --check $(CURDIR)/$$p 2> /dev/null && $(GIT_STROIKA_) apply --reverse --check $(CURDIR)/$$p 2> /dev/null ; then \
			$(GIT_STROIKA_) apply --reverse $(CURDIR)/$$p && $(StroikaRoot)Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "Removed Stroika patch ThirdPartyComponents/Stroika/$$p";\
		fi;\
	done


clean clobber:
	@$(StroikaRoot)/Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "ThirdPartyComponents/Stroika-Import $(call FUNCTION_CAPITALIZE_WORD,$@) {$(CONFIGURATION)}:"
	@# For make clobber, do recursively, but for make clean, don't do anything, because the current stroika make clean afterwards requires a full rebuild
	@# (buggy IMHO) - so don't aggravate that - but avoid it for now (isuse is make depend related) -- LGP 2019-01-20
	@#    BUT - make clean of thirdpartycomponents works fine
	@if [ "$@" = "clean" ] ; then \
		$(MAKE) --directory=StroikaRoot/ThirdPartyComponents --no-print-directory --silent $@ CONFIGURATION=$(CONFIGURATION) MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1));\
	fi
	@if [ "$@" = "clobber" ] ; then \
		$(MAKE) --directory=StroikaRoot --no-print-directory --silent $@ CONFIGURATION=$(CONFIGURATION) MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1));\
	fi
