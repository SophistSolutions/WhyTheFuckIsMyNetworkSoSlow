export TOP_ROOT=$(abspath ../../../../)/
StroikaSourceRoot=$(TOP_ROOT)ThirdPartyComponents/Stroika/StroikaRoot/
SrcDir				:=	$(TOP_ROOT)Backend/Sources/IntegratedModel/Private_/

include $(StroikaSourceRoot)Build/Lib/Make/SharedMakeVariables-Default.mk

ObjDir				=	$(StroikaIntermediateFilesRoot)$(CONFIGURATION)/WhyTheFuckIsMyNetworkSoSlow-Backend/IntegratedModel/Private_/

include $(StroikaSourceRoot)Build/Lib/Make/SharedBuildRules-Default.mk

vpath %cpp $(SrcDir)

CXXFLAGS += -I"$(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$(StroikaIntermediateFilesRoot)$(CONFIGURATION)/WhyTheFuckIsMyNetworkSoSlow)"


Objs	=	\
	$(ObjDir)DBAccess${OBJ_SUFFIX}\
	$(ObjDir)FromDiscovery${OBJ_SUFFIX}\
	$(ObjDir)RolledUpDevices${OBJ_SUFFIX}\
	$(ObjDir)RolledUpNetworkInterfaces${OBJ_SUFFIX}\
	$(ObjDir)RolledUpNetworks${OBJ_SUFFIX}\

all:$(ObjDir) $(Objs)
