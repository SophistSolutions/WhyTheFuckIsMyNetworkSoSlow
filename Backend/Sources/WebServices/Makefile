export TOP_ROOT:=$(abspath ../../../)/
StroikaSourceRoot	:=	$(TOP_ROOT)ThirdPartyComponents/Stroika/StroikaRoot/
SrcDir		:=	$(TOP_ROOT)Backend/Sources/WebServices/

include $(StroikaSourceRoot)Build/Lib/Make/SharedMakeVariables-Default.mk

ObjDir		:=	$(StroikaIntermediateFilesRoot)$(CONFIGURATION)/WhyTheFuckIsMyNetworkSoSlow-Backend/WebServices/

include $(StroikaSourceRoot)Build/Lib/Make/SharedBuildRules-Default.mk

CPPFLAGS += -I"$(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$(StroikaIntermediateFilesRoot)$(CONFIGURATION)/WhyTheFuckIsMyNetworkSoSlow)"

vpath %cpp $(SrcDir)

Objs	:=	\
	$(ObjDir)IWSAPI${OBJ_SUFFIX}\
	$(ObjDir)Model${OBJ_SUFFIX}\
	$(ObjDir)WSImpl${OBJ_SUFFIX}\
	$(ObjDir)WebServer${OBJ_SUFFIX}\

all:$(ObjDir) $(Objs)
