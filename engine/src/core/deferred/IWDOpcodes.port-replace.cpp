// replaces: static void RegisterIWDOpcodes(
// GemRB loads this plugin at startup and its initializer registers the opcodes; there is
// no plugin manager here, so Interface::Init calls it (CoreSettings is not used)
void ie::RegisterIWDOpcodes()
{
	EffectQueue_RegisterOpcodes(sizeof(effectnames) / sizeof(EffectDesc) - 1, effectnames);
}
