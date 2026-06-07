#pragma once

/**
 * @brief Single include point for the generated wlr-layer-shell client header.
 *
 * The protocol XML uses `namespace` as a parameter name, which is a C++
 * reserved keyword.  This header works around that by renaming it to
 * `shell_namespace` via the preprocessor.
 *
 * Include this instead of `layer-shell-client-protocol.h` directly.
 */
#define namespace shell_namespace
extern "C" {
#include "layer-shell-client-protocol.h"
}
#undef namespace
