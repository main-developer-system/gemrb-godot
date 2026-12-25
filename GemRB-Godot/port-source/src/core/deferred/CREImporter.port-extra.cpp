#include "SClassID.h"

namespace ie {

// PluginMgr: the CRE class id makes a CREImporter
template<>
PluginHolder<ActorMgr> MakePluginHolder<ActorMgr>(int classID)
{
	if (classID != IE_CRE_CLASS_ID) return nullptr;
	return std::make_shared<CREImporter>();
}

}
