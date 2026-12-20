#pragma once

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <iostream>

#if defined(_MSC_VER)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <csignal>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
// windows.h defines these as (empty) macros; engine structs have members
// named near/far (Cameras::Components::Camera).
#undef near
#undef far
#endif

namespace drk::Applications {
#if defined(_MSC_VER)
	// In-process symbolized stack trace on stderr. Some crashes in this
	// engine (Taskflow first-touch entt-storage races, see
	// Engine/ComponentStorageWarmup.hpp) reproduce reliably in Release but
	// are masked under an attached debugger, whose overhead changes the
	// scheduling - in-process instrumentation is the only reliable way to
	// see where they land. Needs a PDB next to the executable for names.
	inline void printStackTrace(const char *reason) {
		fprintf(stderr, "\n=== %s - stack trace ===\n", reason);
		HANDLE process = GetCurrentProcess();
		SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME);
		SymInitialize(process, nullptr, TRUE);
		void *frames[62];
		USHORT frameCount = CaptureStackBackTrace(0, 62, frames, nullptr);
		alignas(SYMBOL_INFO) char symbolBuffer[sizeof(SYMBOL_INFO) + 512];
		auto *symbol = reinterpret_cast<SYMBOL_INFO *>(symbolBuffer);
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
#endif

	// Call first thing in main(): prints a stack trace on abort / access
	// violation / fastfail, and the exception message on std::terminate,
	// instead of dying silently. Installed unconditionally (not only in
	// debug builds): the crashes worth diagnosing happen in Release.
	inline void installCrashDiagnostics() {
#if defined(_MSC_VER)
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
				} catch (const std::exception &e) {
					std::cerr << "terminate: " << e.what() << std::endl;
				} catch (...) {
					std::cerr << "terminate: unknown exception" << std::endl;
				}
			} else {
				std::cerr << "terminate called without active exception" << std::endl;
			}
			std::abort();
		});
	}
}  // namespace drk::Applications
