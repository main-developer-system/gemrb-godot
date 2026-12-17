// replaces: static EffectDesc* FindEffect(
// our StringView is std::string_view, which has no c_str: the key is copied first
static EffectDesc* FindEffect(StringView effectname)
{
	const std::string name(effectname); // a NUL-terminated key for bsearch
	if (effectname.empty() || effectnames.empty()) {
		return nullptr;
	}

	void* tmp = bsearch(name.c_str(), effectnames.data(), effectnames.size(), sizeof(EffectDesc), [](const void* a, const void* b) {
		return stricmp((const char*) a, ((const EffectDesc*) b)->Name);
	});

	if (!tmp) {
		Log(LogLevel::Warning, "EffectQueue", "Couldn't assign effect: {}", effectname);
	}
	return (EffectDesc*) tmp;
}
