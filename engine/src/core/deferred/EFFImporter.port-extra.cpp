#include "SClassID.h"

namespace ie {

// PluginMgr: the EFF class id makes an EFFImporter
template<>
PluginHolder<EffectMgr> MakePluginHolder<EffectMgr>(int classID)
{
	if (classID != IE_EFF_CLASS_ID) return nullptr;
	return std::make_shared<EFFImporter>();
}

}
