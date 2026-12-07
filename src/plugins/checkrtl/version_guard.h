// checkrtl: refuse to run in a yosys the plugin was not built for.
//
// A yosys plugin is compiled against the headers of one yosys, and the
// layout of its data structures changes between versions.  A plugin built
// for another one loads, answers `help`, and then crashes or, worse, reads
// the design wrongly.  The build records the version line of its yosys
// (yosys_built_for.inc, see version_guard.cmake); a command of the plugin
// compares it with the yosys it runs in before it touches the design.
//
// Built without that file (by hand, with `yosys-config --build` alone)
// there is no check.
#ifndef CHECKRTL_VERSION_GUARD_H
#define CHECKRTL_VERSION_GUARD_H

#include "kernel/yosys.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace checkrtl_guard {

inline void require_matching_yosys(const char *command)
{
#if __has_include("yosys_built_for.inc")
	static const char built_for[] =
#include "yosys_built_for.inc"
		;
	if (std::strcmp(built_for, Yosys::yosys_version_str) == 0)
		return;
	// CHECKRTL_ANY_YOSYS=1: run all the same (a rebuild of the same sources
	// with another compiler changes the line and nothing else).
	const char *any = std::getenv("CHECKRTL_ANY_YOSYS");
	if (any != nullptr && std::strcmp(any, "1") == 0)
		return;
	// Written directly: the logging functions of a yosys that does not
	// match cannot be relied on.
	std::fprintf(stderr,
		     "\nERROR: %s: this plugin was built for another yosys and cannot run in this one.\n"
		     "  built for: %s\n"
		     "  running:   %s\n"
		     "Rebuild the plugin with the yosys-config of the yosys that loads it.\n",
		     command, built_for, Yosys::yosys_version_str);
	std::fflush(stderr);
	std::_Exit(1);
#else
	(void)command;
#endif
}

} // namespace checkrtl_guard

#endif
