#include "SClassID.h"

namespace ie {

// PluginMgr: the WED class id makes a WEDImporter
template<>
PluginHolder<TileMapMgr> MakePluginHolder<TileMapMgr>(int classID)
{
	if (classID != IE_WED_CLASS_ID) return nullptr;
	return std::make_shared<WEDImporter>();
}

}
