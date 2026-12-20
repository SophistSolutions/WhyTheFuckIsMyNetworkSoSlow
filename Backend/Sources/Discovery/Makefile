export TOP_ROOT:=$(abspath ../../../)/
StroikaSourceRoot :=	$(TOP_ROOT)ThirdPartyComponents/Stroika/StroikaRoot/
SrcDir		:=	$(TOP_ROOT)Backend/Sources/Discovery/

include $(StroikaSourceRoot)Build/Lib/Make/SharedMakeVariables-Default.mk

ObjDir		:=	$(StroikaIntermediateFilesRoot)$(CONFIGURATION)/WhyTheFuckIsMyNetworkSoSlow-Backend/Discovery/

include $(StroikaSourceRoot)Build/Lib/Make/SharedBuildRules-Default.mk

CPPFLAGS += -I"$(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$(StroikaIntermediateFilesRoot)$(CONFIGURATION)/WhyTheFuckIsMyNetworkSoSlow)"

vpath %cpp $(SrcDir)

Objs	:=	\
	$(ObjDir)Devices${OBJ_SUFFIX}\
	$(ObjDir)Measurements${OBJ_SUFFIX}\
	$(ObjDir)NetworkInterfaces${OBJ_SUFFIX}\
	$(ObjDir)Networks${OBJ_SUFFIX}\
	$(ObjDir)PortScanner${OBJ_SUFFIX}\

all:$(ObjDir) $(Objs)


