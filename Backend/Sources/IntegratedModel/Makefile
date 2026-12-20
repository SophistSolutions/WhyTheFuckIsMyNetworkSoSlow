export TOP_ROOT:=$(abspath ../../../)/
StroikaSourceRoot:=$(TOP_ROOT)ThirdPartyComponents/Stroika/StroikaRoot/
SrcDir		:=	$(TOP_ROOT)Backend/Sources/IntegratedModel/

include $(StroikaSourceRoot)Build/Lib/Make/SharedMakeVariables-Default.mk

ObjDir		:=	$(StroikaIntermediateFilesRoot)$(CONFIGURATION)/WhyTheFuckIsMyNetworkSoSlow-Backend/IntegratedModel/

include $(StroikaSourceRoot)Build/Lib/Make/SharedBuildRules-Default.mk

vpath %cpp $(SrcDir)

CPPFLAGS += -I"$(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$(StroikaIntermediateFilesRoot)$(CONFIGURATION)/WhyTheFuckIsMyNetworkSoSlow)"


SubDirs=\
	Private_		\

Objs	=	\
	$(ObjDir)Mgr${OBJ_SUFFIX}\

all:$(ObjDir) $(Objs)
