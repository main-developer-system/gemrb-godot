#include "SClassID.h"

namespace ie {

// PluginMgr: the STO class id makes a STOImporter
template<>
PluginHolder<StoreMgr> MakePluginHolder<StoreMgr>(int classID)
{
	if (classID != IE_STO_CLASS_ID) return nullptr;
	return std::make_shared<STOImporter>();
}

}
