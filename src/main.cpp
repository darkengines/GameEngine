#define BOOST_DI_CFG_DIAGNOSTICS_LEVEL 2
#define GLM_ENABLE_EXPERIMENTAL

#include <fruit/fruit.h>

#include <nlohmann/json.hpp>

#include "Animations/Extensions.hpp"
#include "Applications/Extentions.hpp"
#include "Assets/AssetExporter.hpp"
#include "Assets/ImportConfig.hpp"
#include "BoundingVolumes/Extensions.hpp"
#include "Cameras/Extensions.hpp"
#include "Configuration/Extensions.hpp"
#include "Controllers/Extensions.hpp"
#include "Devices/Extensions.hpp"
#include "Draws/Systems/IDrawSystem.hpp"
#include "Engine/Extensions.hpp"
#include "Extensions.hpp"
#include "Frustums/Extensions.hpp"
#include "Graphics/Extentions.hpp"
#include "Graphics/Graphics.hpp"
#include "Lights/Extensions.hpp"
#include "Lines/Extensions.hpp"
#include "Loaders/Extensions.hpp"
#include "Materials/Extensions.hpp"
#include "Meshes/Extensions.hpp"
#include "Nodes/Extensions.hpp"
#include "Points/Extensions.hpp"
#include "Relationships/Extensions.hpp"
#include "Scenes/Extensions.hpp"
#include "Spatials/Extensions.hpp"
#include "Spatials/Systems/SpatialSystem.hpp"
#include "Stores/Extensions.hpp"
#include "Systems/IStorageSystem.hpp"
#include "Textures/Extensions.hpp"
#include "UserInterfaces/Extensions.hpp"
#include "Windows/Extensions.hpp"
#include "Physics/PhysicsExtensions.hpp"

#if defined(_MSC_VER)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <csignal>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")

namespace {
	// Temporary crash diagnostics: print a symbolized stack trace on abort/fatal exceptions
	void printStackTrace(const char* reason) {
		fprintf(stderr, "\n=== %s - stack trace ===\n", reason);
		HANDLE process = GetCurrentProcess();
		SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME);
		SymInitialize(process, nullptr, TRUE);
		void* frames[62];
		USHORT frameCount = CaptureStackBackTrace(0, 62, frames, nullptr);
		alignas(SYMBOL_INFO) char symbolBuffer[sizeof(SYMBOL_INFO) + 512];
		auto* symbol = reinterpret_cast<SYMBOL_INFO*>(symbolBuffer);
		symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
		symbol->MaxNameLen = 511;
		IMAGEHLP_LINE64 line{};
		line.SizeOfStruct = sizeof(IMAGEHLP_LINE64);
		for (USHORT i = 0; i < frameCount; ++i) {
			DWORD64 displacement64 = 0;
			DWORD displacement = 0;
			if (SymFromAddr(process, reinterpret_cast<DWORD64>(frames[i]), &displacement64, symbol)) {
				if (SymGetLineFromAddr64(process, reinterpret_cast<DWORD64>(frames[i]), &displacement, &line)) {
					fprintf(stderr, "  #%02u %s (%s:%lu)\n", i, symbol->Name, line.FileName, line.LineNumber);
				} else {
					fprintf(stderr, "  #%02u %s\n", i, symbol->Name);
				}
			} else {
				fprintf(stderr, "  #%02u %p\n", i, frames[i]);
			}
		}
		fflush(stderr);
	}
}
#endif

int main(int argc, char** argv) {
#if defined(_DEBUG) && defined(_MSC_VER)
	// Send debug CRT assertions/errors to stderr instead of a dialog box
	_CrtSetReportMode(_CRT_WARN, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_WARN, _CRTDBG_FILE_STDERR);
	_CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
	_set_invalid_parameter_handler(
		[](const wchar_t* expression, const wchar_t* function, const wchar_t* file, unsigned int line, uintptr_t) {
			fwprintf(stderr,
				L"Invalid parameter: %s in %s (%s:%u)\n",
				expression ? expression : L"?",
				function ? function : L"?",
				file ? file : L"?",
				line);
			fflush(stderr);
			std::exit(3);
		});
	std::signal(SIGABRT, [](int) {
		printStackTrace("SIGABRT");
		_exit(3);
	});
	AddVectoredExceptionHandler(1, [](PEXCEPTION_POINTERS info) -> LONG {
		const auto code = info->ExceptionRecord->ExceptionCode;
		if (code == EXCEPTION_BREAKPOINT || code == EXCEPTION_ACCESS_VIOLATION || code == 0xC0000409u) {
			fprintf(stderr, "\nVEH exception 0x%08lX\n", code);
			printStackTrace("exception");
		}
		return EXCEPTION_CONTINUE_SEARCH;
	});
#endif
	std::set_terminate([]() {
		if (auto exception = std::current_exception()) {
			try {
				std::rethrow_exception(exception);
			} catch (const std::exception& e) {
				std::cerr << "terminate: " << e.what() << std::endl;
			} catch (...) {
				std::cerr << "terminate: unknown exception" << std::endl;
			}
		} else {
			std::cerr << "terminate called without active exception" << std::endl;
		}
		std::abort();
	});

	// --export-asset <sourcePath> <outputDirectory> [--config <path>]:
	// converts an Assimp-supported source file (fbx/gltf/glb/obj/...) into
	// the native directory-tree format AssetManager reads at runtime
	// without Assimp (see NativeAssetFormat.hpp). --config points at a
	// human-authored ImportConfig sidecar (Extremity/AttachmentPoint/
	// TentacleSet intent - see ImportConfig.hpp), not part of the output
	// tree. Import-time only - no window/GPU needed, so this runs before
	// the (heavy, device-owning) Root injector even exists.
	if (argc > 1 && std::string(argv[1]) == "--export-asset") {
		if (argc < 4) {
			std::cerr << "Usage: drk --export-asset <sourcePath> <outputDirectory> [--config <path>]" << std::endl;
			return 1;
		}
		try {
			std::optional<drk::Assets::ImportConfig> importConfig;
			for (int argIndex = 4; argIndex + 1 < argc; argIndex++) {
				if (std::string(argv[argIndex]) == "--config")
					importConfig = drk::Assets::ImportConfig::fromFile(argv[argIndex + 1]);
			}

			drk::Loaders::AssimpLoader assimpLoader;
			drk::Assets::AssetExporter::exportAsset(
				assimpLoader, argv[2], argv[3], importConfig.has_value() ? &*importConfig : nullptr);
			std::cout << "Exported " << argv[2] << " -> " << argv[3] << std::endl;
		} catch (const std::exception &exception) {
			std::cerr << "Export failed: " << exception.what() << std::endl;
			return 1;
		}
		return 0;
	}

	std::optional<std::string> modelPath;
	if (argc > 1)
		modelPath = std::string(argv[1]);

	try {
		fruit::Injector<drk::Applications::Root, entt::registry, drk::Loaders::AssimpLoader> fruitInjector(drk::Applications::addRoot);

		drk::Systems::IStorageSystem::storageSystems = fruitInjector.getMultibindings<drk::Systems::IStorageSystem>();
		drk::Draws::Systems::IDrawSystem::drawSystems = fruitInjector.getMultibindings<drk::Draws::Systems::IDrawSystem>();
		auto& root = fruitInjector.get<drk::Applications::Root&>();

		if (modelPath.has_value()) {
			auto& loader = fruitInjector.get<drk::Loaders::AssimpLoader&>();
			auto& registry = fruitInjector.get<entt::registry&>();
			auto loadResult = loader.Load(*modelPath, registry);
			root.applicationState.loadResults.emplace_back(std::move(loadResult));
		}

		root.run();
	} catch (const std::exception& exception) {
		std::cerr << "Fatal: " << exception.what() << std::endl;
		return 1;
	}

	return 0;
}
