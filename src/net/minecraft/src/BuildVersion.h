#pragma once

#include <string>

// Build label displayed by the title screen (and the welcome modal). The label
// is read at runtime from the data/.version file staged beside each build,
// instead of being compiled into the executable. OCH-EX uses the same scheme.
namespace BuildVersion
{
const std::string &label();
}
