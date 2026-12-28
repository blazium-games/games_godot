#include "clean_text.h"
#include "crash.h"
#include "launcher.h"

#include "docs.h"

#include <gdextension_interface.h>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>

#include <cstring>

using namespace godot;

static GDExtensionInterfaceGetProcAddress get_proc_address = nullptr;
static BlaziumCrash *crash = nullptr;
static BlaziumLauncher *launcher = nullptr;

// Godot 4.3 and newer show the help of an extension in the editor.
static void load_docs() {
	const Dictionary version = Engine::get_singleton()->get_version_info();
	if (int(version["major"]) == 4 && int(version["minor"]) < 3) {
		return;
	}
	using LoadDocs = void (*)(const char *);
	const LoadDocs load = reinterpret_cast<LoadDocs>(get_proc_address("editor_help_load_xml_from_utf8_chars"));
	for (const char *text = DOCS; load && *text; text += strlen(text) + 1) {
		load(text);
	}
}

static void initialize(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		load_docs();
	}
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	GDREGISTER_CLASS(BlaziumCrash);
	GDREGISTER_CLASS(BlaziumLauncher);
	BlaziumCrash::register_settings();
	crash = memnew(BlaziumCrash);
	launcher = memnew(BlaziumLauncher);
	Engine::get_singleton()->register_singleton("BlaziumCrash", crash);
	Engine::get_singleton()->register_singleton("BlaziumLauncher", launcher);
	crash->start();
}

static void terminate(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE || !crash) {
		return;
	}
	Engine::get_singleton()->unregister_singleton("BlaziumLauncher");
	Engine::get_singleton()->unregister_singleton("BlaziumCrash");
	memdelete(launcher);
	memdelete(crash);
	launcher = nullptr;
	crash = nullptr;
	CleanText::release();
}

extern "C" GDExtensionBool GDE_EXPORT blazium_games_native_init(GDExtensionInterfaceGetProcAddress p_get_proc_address, GDExtensionClassLibraryPtr p_library, GDExtensionInitialization *r_initialization) {
	get_proc_address = p_get_proc_address;
	GDExtensionBinding::InitObject init(p_get_proc_address, p_library, r_initialization);
	init.register_initializer(initialize);
	init.register_terminator(terminate);
	init.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
	return init.init();
}
