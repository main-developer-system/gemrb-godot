namespace ie {

// Interface::Init: "abilityTables = std::make_unique<AbilityTables>(MaximumAbility);"
void Interface::InitAbilityTables()
{
	abilityTables = std::make_unique<AbilityTables>(MaximumAbility);
}

}
