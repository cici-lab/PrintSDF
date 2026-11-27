#pragma once

#include <string>

#include "printsdf/sdf.h"

namespace printsdf {

// Serialise a scene tree. Reader lands in W1 (presets are authored by hand until then).
std::string to_json(const SdfNode& node);

}  // namespace printsdf
