// SPDX-License-Identifier: GPL-3.0-only
// TheSuperHackers @feature glTF materials on the engine's existing Vulkan device.
#pragma once
#include "gltfmodel.h"
#include "vk8_core.h"
#include <memory>

namespace Gltf
{
struct DrawContext
{
	Matrix world, viewProjection;
	Vec3 eye = {0, -5, 3}, ambient = {0.2f, 0.2f, 0.2f};
	Vec3 lightDirection = {0.4f, -0.5f, 0.75f}, lightColor = {1, 1, 1};
	VK8_Viewport viewport = {};
	// Same pass bits as RA3Render. Shadow maps store z/w in a colour target.
	unsigned pass = 3, outline = 0;
	float opacity = 1;
	bool gammaOutput = true;
	const std::vector<uint8_t> *hiddenParts = nullptr;
};
class Renderer
{
public:
	explicit Renderer(std::shared_ptr<const Scene> scene);
	~Renderer();
	Renderer(const Renderer &) = delete;
	Renderer &operator=(const Renderer &) = delete;
	bool draw(const VK8_ProgramApi *api, const Pose &pose, const DrawContext &context, std::string &error);
	void release(); // before shutting down the graphics device
private:
	std::shared_ptr<const Scene> scene;
	const VK8_ProgramApi *device = nullptr;
	VK8_Program program = 0;
	std::vector<VK8_Texture> images;
	bool prepare(const VK8_ProgramApi *api, std::string &error);
};
}
