// SPDX-License-Identifier: GPL-2.0-or-later
#include "Interface.h"
#include "GodotSound.h"
#include "IEActor.h"
#include "IEArea.h"
#include "IEResources.h"
#include "Log.h"
#include "Recorder.h"

#include <gdextension_interface.h>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

static void initialize_gemrb(ModuleInitializationLevel level)
{
	if (level != MODULE_INITIALIZATION_LEVEL_SCENE) return;
	ie::SetLogSink([](ie::LogLevel l, const std::string& owner, const std::string& msg) {
		static const char* const kinds[] = { "FATAL", "ERROR", "warn", "log", "combat", "debug" };
		Recorder::Get().Note(kinds[int(l)], "[" + owner + "] " + msg);
		String line = String("[") + owner.c_str() + "] " + String::utf8(msg.c_str());
		if (l <= ie::LogLevel::Error) {
			UtilityFunctions::push_error(line);
		} else if (l == ie::LogLevel::Warning) {
			UtilityFunctions::push_warning(line);
		} else {
			UtilityFunctions::print(line);
		}
	});
	GDREGISTER_INTERNAL_CLASS(IESoundPlayback);
	GDREGISTER_INTERNAL_CLASS(IESoundStream);
	GDREGISTER_CLASS(IEResources);
	GDREGISTER_CLASS(IEArea);
	GDREGISTER_CLASS(IEActor);
}

static void uninitialize_gemrb(ModuleInitializationLevel level)
{
	if (level != MODULE_INITIALIZATION_LEVEL_SCENE) return;
	Recorder::Get().Stop();
	IEActor::release_shared();
	IEArea::release_shared();
	ie::core->Shutdown(); // joins the path scheduler threads
	ie::SetLogSink(nullptr);
}

extern "C" {
GDExtensionBool GDE_EXPORT gemrb_library_init(GDExtensionInterfaceGetProcAddress get_proc_address,
					      GDExtensionClassLibraryPtr library,
					      GDExtensionInitialization* initialization)
{
	GDExtensionBinding::InitObject init_obj(get_proc_address, library, initialization);
	init_obj.register_initializer(initialize_gemrb);
	init_obj.register_terminator(uninitialize_gemrb);
	init_obj.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
	return init_obj.init();
}
}
