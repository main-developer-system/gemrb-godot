// SPDX-FileCopyrightText: 2006 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ProjectileServer.h"

#include "GameData.h"
#include "Interface.h"

#include "Log.h"

namespace ie {

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

#define MAX_PROJ_IDX 0x1fff


std::unique_ptr<Projectile> ProjectileServer::CreateDefaultProjectile(size_t idx)
{
	auto pro = std::make_unique<Projectile>();

	//take care, this projectile is not freed up by the server
	if (idx == (unsigned int) ~0) {
		return pro;
	}

	pro->SetIdentifiers(projectiles[idx].resname, idx);
	projectiles[idx].projectile = std::make_unique<Projectile>(*pro);

	return pro;
}

//this function can return only projectiles listed in projectl.ids
std::unique_ptr<Projectile> ProjectileServer::GetProjectileByName(const ResRef& resname)
{
	if (!core->IsAvailable(IE_PRO_CLASS_ID)) {
		return nullptr;
	}
	size_t idx = GetHighestProjectileNumber();
	while (idx--) {
		if (resname == projectiles[idx].resname) {
			return GetProjectile(idx);
		}
	}
	return nullptr;
}

std::unique_ptr<Projectile> ProjectileServer::GetProjectileByIndex(size_t idx)
{
	if (!core->IsAvailable(IE_PRO_CLASS_ID)) {
		return nullptr;
	}
	if (idx >= GetHighestProjectileNumber()) {
		return GetProjectile(0);
	}

	return GetProjectile(idx);
}

std::unique_ptr<Projectile> ProjectileServer::ReturnCopy(size_t idx)
{
	auto pro = std::make_unique<Projectile>(*projectiles[idx].projectile);
	pro->SetIdentifiers(projectiles[idx].resname, idx);
	return pro;
}


size_t ProjectileServer::PrepareSymbols(const PluginHolder<SymbolMgr>& projlist) const
{
	size_t count = 0;

	size_t rows = projlist->GetSize();
	while (rows--) {
		unsigned int value = projlist->GetValueIndex(rows);
		if (value > MAX_PROJ_IDX) {
			Log(LogLevel::Warning, "ProjectileServer", "Too high projectilenumber");
			continue; // ignore
		}
		if (value > count) {
			count = value;
		}
	}

	return count;
}

void ProjectileServer::AddSymbols(const PluginHolder<SymbolMgr>& projlist)
{
	size_t rows = projlist->GetSize();
	while (rows--) {
		unsigned int value = projlist->GetValueIndex(rows);
		if (value > MAX_PROJ_IDX) {
			continue;
		}
		projectiles[value].resname = ResRef(projlist->GetStringIndex(rows));
	}
}

size_t ProjectileServer::GetHighestProjectileNumber() const
{
	return projectiles.size();
}

ResRef ProjectileServer::GetExplosion(size_t idx, int type)
{
	if (idx >= explosions.size()) {
		return ResRef();
	}
	ResRef const ret = explosions[idx].resources[type];
	if (ret.IsEmpty() || IsStar(ret)) return ResRef();

	return ret;
}

}
