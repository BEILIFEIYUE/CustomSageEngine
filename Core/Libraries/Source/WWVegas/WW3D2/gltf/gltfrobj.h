// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <string>
class PrototypeClass;
// TheSuperHackers @feature A native WW3D resource, with independent animation
// state per clone and shared geometry/material resources.
PrototypeClass *CreateGltfPrototype(const char *name, std::string &error);
