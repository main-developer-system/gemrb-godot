#include "SClassID.h"

namespace ie {

// PluginMgr: the GAM class id makes a GAMImporter
template<>
PluginHolder<SaveGameMgr> MakePluginHolder<SaveGameMgr>(int classID)
{
	if (classID != IE_GAM_CLASS_ID) return nullptr;
	return std::make_shared<GAMImporter>();
}

}
