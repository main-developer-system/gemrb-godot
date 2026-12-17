#include "SClassID.h"

namespace ie {

// PluginMgr: the SAV class id makes a SAVImporter
template<>
PluginHolder<ArchiveImporter> MakePluginHolder<ArchiveImporter>(int classID)
{
	if (classID != IE_SAV_CLASS_ID) return nullptr;
	return std::make_shared<SAVImporter>();
}

}
