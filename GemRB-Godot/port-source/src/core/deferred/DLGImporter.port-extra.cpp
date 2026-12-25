#include "SClassID.h"

namespace ie {

// PluginMgr: the DLG class id makes a DLGImporter
template<>
PluginHolder<DialogMgr> MakePluginHolder<DialogMgr>(int classID)
{
	if (classID != IE_DLG_CLASS_ID) return nullptr;
	return std::make_shared<DLGImporter>();
}

}
