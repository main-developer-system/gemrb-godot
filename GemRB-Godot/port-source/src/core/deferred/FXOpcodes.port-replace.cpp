// replaces: static void RegisterCoreOpcodes(
// GemRB loads this plugin at startup and its initializer registers the opcodes; there is
// no plugin manager here, so Interface::Init calls it (CoreSettings is not used)
void ie::RegisterCoreOpcodes()
{
	EffectQueue_RegisterOpcodes(sizeof(effectnames) / sizeof(EffectDesc) - 1, effectnames);
	default_spell_hit.SequenceFlags |= IE_VVC_BAM;
}
