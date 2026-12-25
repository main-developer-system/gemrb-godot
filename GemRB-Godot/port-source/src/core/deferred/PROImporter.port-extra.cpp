#include "SClassID.h"

namespace ie {

// PluginMgr: the PRO class id makes a PROImporter
template<>
PluginHolder<ProjectileMgr> MakePluginHolder<ProjectileMgr>(int classID)
{
	if (classID != IE_PRO_CLASS_ID) return nullptr;
	return std::make_shared<PROImporter>();
}

}
