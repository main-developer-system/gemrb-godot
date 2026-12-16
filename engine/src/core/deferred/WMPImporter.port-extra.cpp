#include "SClassID.h"

namespace ie {

// PluginMgr: the WMP class id makes a WMPImporter
template<>
PluginHolder<WorldMapMgr> MakePluginHolder<WorldMapMgr>(int classID)
{
	if (classID != IE_WMP_CLASS_ID) return nullptr;
	return std::make_shared<WMPImporter>();
}

}
