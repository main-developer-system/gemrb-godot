#include "SClassID.h"

namespace ie {

// PluginMgr: the ARE class id makes a AREImporter
template<>
PluginHolder<MapMgr> MakePluginHolder<MapMgr>(int classID)
{
	if (classID != IE_ARE_CLASS_ID) return nullptr;
	return std::make_shared<AREImporter>();
}

}
