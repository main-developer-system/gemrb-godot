// replaces: void Actor::IncrementDeathVariable(Game::kaputz_t& vars, const char* format,
// GemRB formats with fmt at run time; std::format needs RuntimeFormat for a format that is not a literal
void Actor::IncrementDeathVariable(Game::kaputz_t& vars, const char* format, StringView name) const
{
	if (!name.empty()) {
		ieVariable varname;
		if (!varname.Format(RuntimeFormat { format }, name)) {
			Log(LogLevel::Error, "Actor", "Scriptname {} (name: {}) is too long for generating death globals!", name, fmt::WideToChar { GetName() });
		}

		IncrementOrCreateVariable(vars, varname, 1);
	}
}
