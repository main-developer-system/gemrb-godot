#include "SClassID.h"

namespace ie {

// PluginMgr: the SPL class id makes an SPLImporter
template<>
PluginHolder<SpellMgr> MakePluginHolder<SpellMgr>(int classID)
{
	if (classID != IE_SPL_CLASS_ID) return nullptr;
	return std::make_shared<SPLImporter>();
}

}
