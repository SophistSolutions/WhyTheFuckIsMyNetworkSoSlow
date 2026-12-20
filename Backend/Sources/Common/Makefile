export TOP_ROOT:=$(abspath ../../../)/
StroikaSourceRoot	:=	$(TOP_ROOT)ThirdPartyComponents/Stroika/StroikaRoot/
SrcDir		:=	$(TOP_ROOT)Backend/Sources/Common/

include $(StroikaSourceRoot)Build/Lib/Make/SharedMakeVariables-Default.mk

ObjDir		:=	$(StroikaIntermediateFilesRoot)$(CONFIGURATION)/WhyTheFuckIsMyNetworkSoSlow-Backend/Common/

include $(StroikaSourceRoot)Build/Lib/Make/SharedBuildRules-Default.mk

CPPFLAGS += -I"$(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$(StroikaIntermediateFilesRoot)$(CONFIGURATION)/WhyTheFuckIsMyNetworkSoSlow)"

vpath %cpp $(SrcDir)

Objs	:=	\
	$(ObjDir)AppConfiguration${OBJ_SUFFIX}\
	$(ObjDir)BLOBMgr${OBJ_SUFFIX}\
	$(ObjDir)DB${OBJ_SUFFIX}\
	$(ObjDir)EthernetMACAddressOUIPrefixes${OBJ_SUFFIX}\
	$(ObjDir)GeoLocAndISPLookup${OBJ_SUFFIX}\
	$(ObjDir)GeoLocation${OBJ_SUFFIX}\
	$(ObjDir)InternetServiceProvider${OBJ_SUFFIX}\
	$(ObjDir)OperationalStatistics${OBJ_SUFFIX}\

all:$(ObjDir) $(Objs)


