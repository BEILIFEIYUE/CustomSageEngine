// SPDX-License-Identifier: GPL-3.0-only
#include "gltfmodel.h"

#define CGLTF_IMPLEMENTATION
#include "cgltf.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <numeric>
#include <set>
#include <stdexcept>

namespace Gltf
{
namespace
{
constexpr size_t MAX_FILE_BYTES = 512u * 1024u * 1024u;
constexpr size_t MAX_ELEMENTS = 16u * 1024u * 1024u;

void require(bool ok, const char *message)
{
	if (!ok) throw std::runtime_error(message);
}
float dot(const Vec3 &a, const Vec3 &b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }
Vec3 cross(const Vec3 &a, const Vec3 &b)
{
	return {a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]};
}
Vec3 normalized(Vec3 v)
{
	const float n = std::sqrt(dot(v, v));
	if (n > 1e-20f) for (float &x : v) x /= n;
	return v;
}
Vec4 normalizedQuaternion(Vec4 q)
{
	const float n = std::sqrt(q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3]);
	if (n <= 1e-20f) return {0,0,0,1};
	for (float &x : q) x /= n;
	return q;
}
Vec4 slerp(Vec4 a, Vec4 b, float t)
{
	float d = 0;
	for (unsigned k=0; k<4; ++k) d += a[k]*b[k];
	if (d < 0) { d = -d; for (float &x : b) x = -x; }
	float x = 1-t, y = t;
	if (d < 0.9995f)
	{
		const float angle = std::acos(std::clamp(d, -1.0f, 1.0f));
		const float divisor = std::sin(angle);
		x = std::sin((1-t)*angle)/divisor;
		y = std::sin(t*angle)/divisor;
	}
	for (unsigned k=0; k<4; ++k) a[k] = a[k]*x + b[k]*y;
	return normalizedQuaternion(a);
}

std::vector<uint8_t> readFile(const std::filesystem::path &path)
{
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	if (!file) throw std::runtime_error("cannot open model resource: " + path.string());
	const auto end = file.tellg();
	require(end >= 0 && static_cast<uint64_t>(end) <= MAX_FILE_BYTES, "resource exceeds the 512 MiB file limit");
	std::vector<uint8_t> bytes(static_cast<size_t>(end));
	file.seekg(0);
	if (!bytes.empty()) file.read(reinterpret_cast<char *>(bytes.data()), bytes.size());
	require(file.good(), "model resource is truncated");
	return bytes;
}
cgltf_result readBuffer(const cgltf_memory_options *memory, const cgltf_file_options *,
                       const char *path, cgltf_size *size, void **data)
{
	try
	{
		const std::vector<uint8_t> bytes = readFile(std::filesystem::u8path(path));
		const size_t count = *size ? *size : bytes.size();
		if (count > bytes.size()) return cgltf_result_io_error;
		void *out = memory->alloc_func ? memory->alloc_func(memory->user_data, count ? count : 1) : std::malloc(count ? count : 1);
		if (!out) return cgltf_result_out_of_memory;
		if (count) std::memcpy(out, bytes.data(), count);
		*data = out;
		*size = count;
		return cgltf_result_success;
	}
	catch (...) { return cgltf_result_io_error; }
}
void releaseBuffer(const cgltf_memory_options *memory, const cgltf_file_options *, void *data)
{
	if (memory->free_func) memory->free_func(memory->user_data, data);
	else std::free(data);
}
const char *resultName(cgltf_result r)
{
	static const char *names[] = {"success", "truncated input", "unknown format", "invalid JSON", "invalid glTF",
		"invalid options", "file not found", "resource I/O error", "out of memory", "glTF 1.x is not supported"};
	return r >= 0 && static_cast<size_t>(r) < sizeof(names)/sizeof(names[0]) ? names[r] : "parser error";
}
std::vector<float> floats(const cgltf_accessor *a, size_t components, size_t count = 0)
{
	require(a && cgltf_num_components(a->type) == components, "accessor has the wrong component count");
	require(!count || a->count == count, "attribute/accessor counts do not match");
	require(a->count <= MAX_ELEMENTS / components, "accessor is too large");
	std::vector<float> out(a->count * components);
	require(cgltf_accessor_unpack_floats(a, out.data(), out.size()) == out.size(), "cannot unpack accessor");
	for (float x : out) require(std::isfinite(x), "accessor contains a non-finite value");
	return out;
}
const cgltf_accessor *attribute(const cgltf_attribute *attributes, size_t count, cgltf_attribute_type type, int index=0)
{
	for (size_t i=0; i<count; ++i)
		if (attributes[i].type == type && attributes[i].index == index) return attributes[i].data;
	return nullptr;
}
template<size_t N> std::array<float, N> valuesAt(const std::vector<float> &values, size_t i)
{
	std::array<float, N> r;
	std::copy_n(values.begin() + i*N, N, r.begin());
	return r;
}
std::vector<uint8_t> dataUri(const std::string &uri)
{
	const auto comma = uri.find(',');
	require(comma != std::string::npos && uri.substr(0, comma).find(";base64") != std::string::npos,
	        "image data URI must use base64");
	static const char chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::vector<uint8_t> result;
	uint32_t bits = 0;
	unsigned count = 0;
	bool padding = false;
	for (size_t i=comma+1; i<uri.size(); ++i)
	{
		const char c = uri[i];
		if (c == '=') { padding = true; continue; }
		require(!padding, "invalid base64 image padding");
		const char *value = c ? std::strchr(chars, c) : nullptr;
		require(value != nullptr, "invalid base64 image");
		bits = (bits << 6) | static_cast<uint32_t>(value-chars);
		count += 6;
		if (count >= 8) { count -= 8; result.push_back(static_cast<uint8_t>(bits >> count)); }
	}
	return result;
}
TextureView textureView(const cgltf_data &d, const cgltf_texture_view &view)
{
	TextureView r;
	if (!view.texture) return r;
	r.texture = static_cast<int>(view.texture-d.textures);
	int uv = view.texcoord;
	if (view.has_transform)
	{
		std::copy_n(view.transform.offset, 2, r.offset.begin());
		std::copy_n(view.transform.scale, 2, r.scale.begin());
		r.rotation = view.transform.rotation;
		if (view.transform.has_texcoord) uv = view.transform.texcoord;
	}
	require(uv >= 0 && uv < 2, "only TEXCOORD_0 and TEXCOORD_1 are supported");
	r.texcoord = static_cast<unsigned>(uv);
	return r;
}

void readMaterials(const cgltf_data &d, const std::filesystem::path &path, Scene &scene)
{
	for (size_t i=0; i<d.images_count; ++i)
	{
		const cgltf_image &image = d.images[i];
		Image out;
		out.name = image.name ? image.name : "image_" + std::to_string(i);
		if (image.buffer_view)
		{
			const uint8_t *bytes = cgltf_buffer_view_data(image.buffer_view);
			require(bytes != nullptr, "image buffer view is unavailable");
			out.bytes.assign(bytes, bytes + image.buffer_view->size);
		}
		else if (image.uri)
		{
			std::string uri = image.uri;
			if (uri.compare(0,5,"data:") == 0) out.bytes = dataUri(uri);
			else
			{
				require(uri.find(':') == std::string::npos && uri.compare(0,2,"//") != 0, "image URI must be a relative local path");
				cgltf_decode_uri(&uri[0]);
				uri.resize(std::strlen(uri.c_str()));
				out.bytes = readFile(path.parent_path() / std::filesystem::u8path(uri));
			}
		}
		require(!out.bytes.empty(), "image has no data");
		scene.images.push_back(std::move(out));
	}
	for (size_t i=0; i<d.textures_count; ++i)
	{
		const cgltf_texture &texture = d.textures[i];
		Texture out;
		if (texture.image) out.image = static_cast<int>(texture.image-d.images);
		require(out.image >= 0, "texture needs a PNG/JPEG fallback image (KTX2/WebP are not supported)");
		if (texture.sampler)
		{
			out.wrapS = texture.sampler->wrap_s;
			out.wrapT = texture.sampler->wrap_t;
			if (texture.sampler->mag_filter) out.magFilter = texture.sampler->mag_filter;
			if (texture.sampler->min_filter) out.minFilter = texture.sampler->min_filter;
		}
		scene.textures.push_back(out);
	}
	for (size_t i=0; i<d.materials_count; ++i)
	{
		const cgltf_material &m = d.materials[i];
		Material out;
		out.name = m.name ? m.name : "material_" + std::to_string(i);
		if (m.has_pbr_metallic_roughness)
		{
			const auto &p = m.pbr_metallic_roughness;
			std::copy_n(p.base_color_factor, 4, out.baseColor.begin());
			out.metallic = p.metallic_factor;
			out.roughness = p.roughness_factor;
			out.colorTexture = textureView(d, p.base_color_texture);
			out.metalRoughTexture = textureView(d, p.metallic_roughness_texture);
		}
		std::copy_n(m.emissive_factor, 3, out.emissive.begin());
		if (m.has_emissive_strength) for (float &x : out.emissive) x *= m.emissive_strength.emissive_strength;
		out.normalTexture = textureView(d, m.normal_texture);
		out.occlusionTexture = textureView(d, m.occlusion_texture);
		out.emissiveTexture = textureView(d, m.emissive_texture);
		out.normalScale = m.normal_texture.texture ? m.normal_texture.scale : 1;
		out.occlusionStrength = m.occlusion_texture.texture ? m.occlusion_texture.scale : 1;
		out.doubleSided = m.double_sided != 0;
		out.unlit = m.unlit != 0;
		out.alpha = m.alpha_mode == cgltf_alpha_mode_blend ? Material::ALPHA_BLEND :
		            m.alpha_mode == cgltf_alpha_mode_mask ? Material::ALPHA_MASK : Material::ALPHA_OPAQUE;
		out.alphaCutoff = m.alpha_cutoff;
		scene.materials.push_back(out);
	}
}

Primitive readPrimitive(const cgltf_data &d, const cgltf_primitive &p, const std::string &name)
{
	Primitive out;
	out.name = name;
	if (p.material) out.material = static_cast<int>(p.material-d.materials);
	const cgltf_accessor *position = attribute(p.attributes, p.attributes_count, cgltf_attribute_type_position);
	require(position && position->count, "mesh primitive has no POSITION data (compressed meshes need an uncompressed fallback)");
	const std::vector<float> positions = floats(position, 3);
	out.vertices.resize(position->count);
	for (size_t i=0; i<out.vertices.size(); ++i) out.vertices[i].position = valuesAt<3>(positions, i);
	const cgltf_accessor *normal = attribute(p.attributes, p.attributes_count, cgltf_attribute_type_normal);
	if (normal)
	{
		const auto values = floats(normal, 3, position->count);
		for (size_t i=0; i<out.vertices.size(); ++i) out.vertices[i].normal = normalized(valuesAt<3>(values,i));
	}
	if (const cgltf_accessor *a = attribute(p.attributes,p.attributes_count,cgltf_attribute_type_tangent))
	{
		const auto values = floats(a,4,position->count);
		for (size_t i=0; i<out.vertices.size(); ++i) out.vertices[i].tangent = valuesAt<4>(values,i);
		out.hasTangents = true;
	}
	for (int set=0; set<2; ++set)
	{
		if (const cgltf_accessor *a = attribute(p.attributes,p.attributes_count,cgltf_attribute_type_texcoord,set))
		{
			const auto values = floats(a,2,position->count);
			for (size_t i=0; i<out.vertices.size(); ++i) out.vertices[i].uv[set] = valuesAt<2>(values,i);
		}
		const cgltf_accessor *j = attribute(p.attributes,p.attributes_count,cgltf_attribute_type_joints,set);
		const cgltf_accessor *w = attribute(p.attributes,p.attributes_count,cgltf_attribute_type_weights,set);
		require((j != nullptr) == (w != nullptr), "JOINTS and WEIGHTS attributes must be paired");
		if (j)
		{
			require(!j->normalized && (j->component_type == cgltf_component_type_r_8u || j->component_type == cgltf_component_type_r_16u),
			        "JOINTS must contain unsigned byte or unsigned short indices");
			const auto joints = floats(j,4,position->count), weights = floats(w,4,position->count);
			for (size_t i=0; i<out.vertices.size(); ++i)
				for (unsigned k=0; k<4; ++k)
				{
					out.vertices[i].joints[set*4+k] = static_cast<uint32_t>(joints[i*4+k]);
					require(weights[i*4+k] >= 0, "negative skin weight");
					out.vertices[i].weights[set*4+k] = weights[i*4+k];
				}
			out.hasJoints = true;
		}
	}
	for (size_t i=0; i<p.attributes_count; ++i)
		if (p.attributes[i].type == cgltf_attribute_type_joints || p.attributes[i].type == cgltf_attribute_type_weights)
			require(p.attributes[i].index < 2, "more than eight joint influences per vertex are not supported");
	if (out.hasJoints)
		for (Vertex &v : out.vertices)
		{
			const float sum = std::accumulate(v.weights.begin(),v.weights.end(),0.0f);
			require(sum > 1e-20f, "skin vertex has zero total weight");
			for (float &weight : v.weights) weight /= sum;
		}
	if (const cgltf_accessor *a = attribute(p.attributes,p.attributes_count,cgltf_attribute_type_color))
	{
		const unsigned components = static_cast<unsigned>(cgltf_num_components(a->type));
		require(components == 3 || components == 4, "COLOR_0 must be VEC3 or VEC4");
		const auto values = floats(a,components,position->count);
		for (size_t i=0; i<out.vertices.size(); ++i)
			std::copy_n(values.begin()+i*components,components,out.vertices[i].color.begin());
	}
	std::vector<uint32_t> indices;
	if (p.indices)
	{
		require(p.indices->type == cgltf_type_scalar && !p.indices->normalized && p.indices->count <= MAX_ELEMENTS,
		        "invalid triangle index accessor");
		require(p.indices->component_type == cgltf_component_type_r_8u || p.indices->component_type == cgltf_component_type_r_16u ||
		        p.indices->component_type == cgltf_component_type_r_32u, "indices must be unsigned integers");
		indices.resize(p.indices->count);
		// The accepted vertex count is below 2^24, so every valid index is exact
		// in this unpacked representation, including sparse accessor overrides.
		const auto unpacked = floats(p.indices,1);
		for (size_t i=0; i<indices.size(); ++i)
		{
			require(unpacked[i] >= 0 && unpacked[i] < out.vertices.size(), "triangle index is out of range");
			indices[i] = static_cast<uint32_t>(unpacked[i]);
		}
	}
	else
	{
		indices.resize(out.vertices.size());
		std::iota(indices.begin(),indices.end(),0u);
	}
	if (p.type == cgltf_primitive_type_triangles)
	{
		require(indices.size()%3 == 0, "triangle list index count is not divisible by three");
		out.indices = std::move(indices);
	}
	else if (p.type == cgltf_primitive_type_triangle_strip || p.type == cgltf_primitive_type_triangle_fan)
	{
		for (size_t i=2; i<indices.size(); ++i)
		{
			uint32_t a = p.type == cgltf_primitive_type_triangle_fan ? indices[0] : indices[i-2];
			uint32_t b = indices[i-1], c = indices[i];
			if (p.type == cgltf_primitive_type_triangle_strip && i%2) std::swap(a,b);
			if (a != b && b != c && a != c) out.indices.insert(out.indices.end(),{a,b,c});
		}
	}
	else throw std::runtime_error("point and line primitives are not supported by the model renderer");
	for (size_t i=0; i<p.targets_count; ++i)
	{
		MorphTarget target;
		const cgltf_morph_target &t=p.targets[i];
		for (unsigned kind=0; kind<3; ++kind)
		{
			const cgltf_attribute_type type = kind == 0 ? cgltf_attribute_type_position : kind == 1 ? cgltf_attribute_type_normal : cgltf_attribute_type_tangent;
			if (const cgltf_accessor *a=attribute(t.attributes,t.attributes_count,type))
			{
				const auto values=floats(a,3,position->count);
				auto &destination=kind == 0 ? target.positions : kind == 1 ? target.normals : target.tangents;
				destination.resize(out.vertices.size());
				for (size_t n=0; n<out.vertices.size(); ++n) destination[n]=valuesAt<3>(values,n);
			}
		}
		out.targets.push_back(std::move(target));
	}
	if (!normal)
	{
		// glTF requires flat normals, including after morphing. A shared index
		// cannot represent two face normals, so expand every vertex attribute.
		require(out.indices.size() <= MAX_ELEMENTS/3, "flat-normal mesh exceeds the vertex limit");
		const auto original=std::move(out.vertices);
		out.vertices.reserve(out.indices.size());
		for (uint32_t index : out.indices) out.vertices.push_back(original[index]);
		for (auto &target : out.targets)
			for (auto *values : {&target.positions,&target.normals,&target.tangents})
				if (!values->empty())
				{
					const auto source=std::move(*values); values->reserve(out.indices.size());
					for (uint32_t index : out.indices) values->push_back(source[index]);
				}
		std::iota(out.indices.begin(),out.indices.end(),0u);
		out.flatNormals=true; out.hasTangents=false;
	}
	return out;
}

void readNodes(const cgltf_data &d, Scene &out)
{
	require(d.nodes_count <= 65535, "model has too many nodes");
	out.nodes.resize(d.nodes_count);
	for (size_t i=0; i<d.nodes_count; ++i)
	{
		const cgltf_node &n=d.nodes[i];
		Node &r=out.nodes[i];
		r.name=n.name ? n.name : "node_"+std::to_string(i);
		if (n.parent) r.parent=static_cast<int>(n.parent-d.nodes);
		if (n.mesh) r.mesh=static_cast<int>(n.mesh-d.meshes);
		if (n.skin) r.skin=static_cast<int>(n.skin-d.skins);
		std::copy_n(n.translation,3,r.translation.begin());
		std::copy_n(n.rotation,4,r.rotation.begin());
		std::copy_n(n.scale,3,r.scale.begin());
		std::copy_n(n.matrix,16,r.matrix.v.begin());
		r.hasMatrix=n.has_matrix != 0;
		for (float v : r.translation) require(std::isfinite(v), "non-finite node transform");
		for (float v : r.rotation) require(std::isfinite(v), "non-finite node transform");
		for (float v : r.scale) require(std::isfinite(v), "non-finite node transform");
		if (r.hasMatrix) for (float v : r.matrix.v) require(std::isfinite(v), "non-finite node matrix");
		if (n.weights_count) r.weights.assign(n.weights,n.weights+n.weights_count);
	}
	std::vector<bool> visited(d.nodes_count,false);
	for (size_t i=0; i<out.nodes.size(); ++i)
	{
		std::vector<unsigned> chain;
		int node=static_cast<int>(i);
		while (node >= 0 && !visited[node])
		{
			require(chain.size() < out.nodes.size(), "cyclic node hierarchy");
			chain.push_back(static_cast<unsigned>(node));
			node=out.nodes[node].parent;
		}
		for (auto it=chain.rbegin(); it!=chain.rend(); ++it) { visited[*it]=true; out.order.push_back(*it); }
	}
	std::vector<unsigned> stack;
	const cgltf_scene *scene=d.scene ? d.scene : d.scenes_count ? &d.scenes[0] : nullptr;
	if (scene)
		for (size_t i=scene->nodes_count; i>0; --i) stack.push_back(static_cast<unsigned>(scene->nodes[i-1]-d.nodes));
	else
		for (size_t i=out.nodes.size(); i>0; --i) if (out.nodes[i-1].parent < 0) stack.push_back(static_cast<unsigned>(i-1));
	std::fill(visited.begin(),visited.end(),false);
	while (!stack.empty())
	{
		const unsigned node=stack.back(); stack.pop_back();
		if (visited[node]) continue;
		visited[node]=true;
		if (out.nodes[node].mesh >= 0) out.drawNodes.push_back(node);
		for (size_t i=d.nodes[node].children_count; i>0; --i)
			stack.push_back(static_cast<unsigned>(d.nodes[node].children[i-1]-d.nodes));
	}
	for (size_t i=0; i<d.skins_count; ++i)
	{
		const cgltf_skin &skin=d.skins[i];
		Skin r;
		for (size_t j=0; j<skin.joints_count; ++j) r.joints.push_back(static_cast<unsigned>(skin.joints[j]-d.nodes));
		r.inverseBind.resize(skin.joints_count);
		if (skin.inverse_bind_matrices)
		{
			require(skin.inverse_bind_matrices->count >= skin.joints_count, "not enough inverse bind matrices");
			const auto values=floats(skin.inverse_bind_matrices,16);
			for (size_t j=0; j<r.inverseBind.size(); ++j) std::copy_n(values.begin()+16*j,16,r.inverseBind[j].v.begin());
		}
		out.skins.push_back(std::move(r));
	}
	for (const Node &n : out.nodes)
	{
		if (n.mesh < 0) continue;
		const Mesh &mesh=out.meshes[n.mesh];
		const size_t targets=mesh.primitives.empty() ? 0 : mesh.primitives[0].targets.size();
		require(n.weights.empty() || n.weights.size() == targets, "node morph weight count does not match mesh");
		if (n.skin >= 0)
			for (const Primitive &p : mesh.primitives)
			{
				require(p.hasJoints, "skinned mesh has no joint attributes");
				for (const Vertex &v : p.vertices)
					for (unsigned j=0; j<v.weights.size(); ++j)
						if (v.weights[j] > 0) require(v.joints[j] < out.skins[n.skin].joints.size(), "joint index is out of range");
			}
	}
}

void readAnimations(const cgltf_data &d, Scene &out)
{
	for (size_t i=0; i<d.animations_count; ++i)
	{
		const cgltf_animation &anim=d.animations[i];
		Animation result;
		result.name=anim.name ? anim.name : "animation_"+std::to_string(i);
		std::set<std::pair<unsigned,int>> used;
		for (size_t j=0; j<anim.channels_count; ++j)
		{
			const cgltf_animation_channel &c=anim.channels[j];
			require(c.target_node && c.sampler && c.sampler->input && c.sampler->output, "animation channel is incomplete");
			Channel r;
			r.node=static_cast<unsigned>(c.target_node-d.nodes);
			require(!out.nodes[r.node].hasMatrix, "an animated node must use TRS rather than matrix");
			switch (c.target_path)
			{
			case cgltf_animation_path_type_translation: r.path=Channel::TRANSLATION; r.components=3; break;
			case cgltf_animation_path_type_rotation: r.path=Channel::ROTATION; r.components=4; break;
			case cgltf_animation_path_type_scale: r.path=Channel::SCALE; r.components=3; break;
			case cgltf_animation_path_type_weights:
				r.path=Channel::WEIGHTS;
				require(c.target_node->mesh && c.target_node->mesh->primitives_count, "weight animation has no mesh");
				r.components=static_cast<unsigned>(c.target_node->mesh->primitives[0].targets_count);
				require(r.components > 0, "weight animation has no morph targets");
				break;
			default: throw std::runtime_error("unsupported animation path");
			}
			require(used.insert({r.node,r.path}).second, "animation targets the same node property twice");
			r.interpolation=c.sampler->interpolation == cgltf_interpolation_type_step ? Channel::STEP :
			                c.sampler->interpolation == cgltf_interpolation_type_cubic_spline ? Channel::CUBIC : Channel::LINEAR;
			r.times=floats(c.sampler->input,1);
			require(!r.times.empty() && r.times.front() >= 0, "animation times are empty or negative");
			for (size_t k=1; k<r.times.size(); ++k) require(r.times[k] > r.times[k-1], "animation times must be strictly increasing");
			r.values=floats(c.sampler->output,r.path == Channel::WEIGHTS ? 1 : r.components);
			require(r.values.size() == r.times.size()*r.components*(r.interpolation == Channel::CUBIC ? 3 : 1),
			        "animation output count does not match its times");
			result.duration=std::max(result.duration,r.times.back());
			result.channels.push_back(std::move(r));
		}
		out.animations.push_back(std::move(result));
	}
}
}

Matrix Matrix::operator*(const Matrix &b) const
{
	Matrix r;
	r.v.fill(0);
	for (unsigned c=0; c<4; ++c) for (unsigned row=0; row<4; ++row)
		for (unsigned k=0; k<4; ++k) r.v[c*4+row] += v[k*4+row]*b.v[c*4+k];
	return r;
}
Vec3 Matrix::point(const Vec3 &p) const
{
	Vec3 r=vector(p);
	for (unsigned k=0; k<3; ++k) r[k] += v[12+k];
	return r;
}
Vec3 Matrix::vector(const Vec3 &p) const
{
	return {v[0]*p[0]+v[4]*p[1]+v[8]*p[2], v[1]*p[0]+v[5]*p[1]+v[9]*p[2], v[2]*p[0]+v[6]*p[1]+v[10]*p[2]};
}
Vec3 Matrix::normal(const Vec3 &p) const
{
	const Vec3 a={v[0],v[1],v[2]}, b={v[4],v[5],v[6]}, c={v[8],v[9],v[10]};
	const Vec3 x=cross(b,c), y=cross(c,a), z=cross(a,b);
	const float determinant=dot(a,x);
	if (std::fabs(determinant) < 1e-20f) return normalized(vector(p));
	return normalized({(x[0]*p[0]+y[0]*p[1]+z[0]*p[2])/determinant,
	                   (x[1]*p[0]+y[1]*p[1]+z[1]*p[2])/determinant,
	                   (x[2]*p[0]+y[2]*p[1]+z[2]*p[2])/determinant});
}
Matrix Matrix::trs(const Vec3 &t, const Vec4 &rotation, const Vec3 &s)
{
	const Vec4 q=normalizedQuaternion(rotation);
	const float x=q[0],y=q[1],z=q[2],w=q[3];
	Matrix r;
	r.v={ (1-2*(y*y+z*z))*s[0], 2*(x*y+w*z)*s[0], 2*(x*z-w*y)*s[0], 0,
	       2*(x*y-w*z)*s[1], (1-2*(x*x+z*z))*s[1], 2*(y*z+w*x)*s[1], 0,
	       2*(x*z+w*y)*s[2], 2*(y*z-w*x)*s[2], (1-2*(x*x+y*y))*s[2], 0,
	       t[0],t[1],t[2],1 };
	return r;
}
Vec3 enginePosition(const Vec3 &p) { return {p[0],-p[2],p[1]}; }
Matrix engineMatrix(const Matrix &m)
{
	Matrix basis, inverse;
	basis.v={1,0,0,0, 0,0,1,0, 0,-1,0,0, 0,0,0,1};
	inverse.v={1,0,0,0, 0,0,-1,0, 0,1,0,0, 0,0,0,1};
	return basis*m*inverse;
}
bool isModelPath(const char *path)
{
	if (!path) return false;
	std::string name=path;
	const auto dot=name.find_last_of('.');
	if (dot == std::string::npos) return false;
	std::string extension=name.substr(dot);
	for (char &c : extension) if (c >= 'A' && c <= 'Z') c=static_cast<char>(c-'A'+'a');
	return extension == ".gltf" || extension == ".glb";
}
bool load(const std::string &filename, Scene &out, std::string &error)
{
	out=Scene(); error.clear();
	try
	{
		cgltf_options options={};
		options.file.read=readBuffer;
		options.file.release=releaseBuffer;
		cgltf_data *raw=nullptr;
		cgltf_result result=cgltf_parse_file(&options,filename.c_str(),&raw);
		std::unique_ptr<cgltf_data,decltype(&cgltf_free)> data(raw,cgltf_free);
		if (result != cgltf_result_success) throw std::runtime_error(resultName(result));
		static const std::set<std::string> supported={"KHR_materials_unlit","KHR_texture_transform","KHR_mesh_quantization","KHR_materials_emissive_strength"};
		for (size_t i=0; i<data->extensions_required_count; ++i)
			if (!supported.count(data->extensions_required[i])) throw std::runtime_error("unsupported required extension: "+std::string(data->extensions_required[i]));
		size_t total=0;
		for (size_t i=0; i<data->buffers_count; ++i)
		{
			const auto &b=data->buffers[i];
			require(b.size <= MAX_FILE_BYTES && total <= MAX_FILE_BYTES-b.size, "combined model buffers exceed 512 MiB");
			total += b.size;
			if (b.uri && std::strncmp(b.uri,"data:",5) != 0)
				require(!std::strchr(b.uri,':') && std::strncmp(b.uri,"//",2) != 0, "buffer URI must be a relative local path");
		}
		result=cgltf_load_buffers(&options,data.get(),filename.c_str());
		if (result != cgltf_result_success) throw std::runtime_error(resultName(result));
		result=cgltf_validate(data.get());
		if (result != cgltf_result_success) throw std::runtime_error(resultName(result));
		Scene scene;
		scene.source=filename;
		readMaterials(*data,std::filesystem::u8path(filename),scene);
		for (size_t i=0; i<data->meshes_count; ++i)
		{
			const cgltf_mesh &m=data->meshes[i];
			Mesh mesh;
			for (size_t j=0; j<m.primitives_count; ++j)
			{
				mesh.primitives.push_back(readPrimitive(*data,m.primitives[j],
				    std::string(m.name ? m.name : "mesh")+"/"+std::to_string(j)));
				require(mesh.primitives[j].targets.size() == mesh.primitives[0].targets.size(), "mesh primitives have different morph target counts");
			}
			if (m.weights_count) mesh.weights.assign(m.weights,m.weights+m.weights_count);
			require(mesh.weights.empty() || (!mesh.primitives.empty() && mesh.weights.size() == mesh.primitives[0].targets.size()), "mesh morph weight count mismatch");
			scene.meshes.push_back(std::move(mesh));
		}
		readNodes(*data,scene);
		readAnimations(*data,scene);
		out=std::move(scene);
		return true;
	}
	catch (const std::exception &e) { error=filename+": "+e.what(); return false; }
}

Pose sample(const Scene &scene, int clip, float time, bool loop, const std::vector<Matrix> *localPostTransforms)
{
	Pose result;
	const size_t count=scene.nodes.size();
	result.world.resize(count); result.weights.resize(count);
	std::vector<Vec3> translations(count), scales(count);
	std::vector<Vec4> rotations(count);
	for (size_t i=0; i<count; ++i)
	{
		const Node &n=scene.nodes[i];
		translations[i]=n.translation; scales[i]=n.scale; rotations[i]=n.rotation;
		if (n.mesh >= 0)
		{
			result.weights[i]=n.weights.empty() ? scene.meshes[n.mesh].weights : n.weights;
			if (result.weights[i].empty() && !scene.meshes[n.mesh].primitives.empty())
				result.weights[i].resize(scene.meshes[n.mesh].primitives[0].targets.size(),0);
		}
	}
	if (clip >= 0 && static_cast<size_t>(clip) < scene.animations.size())
	{
		const Animation &a=scene.animations[clip];
		if (!std::isfinite(time)) time=0;
		if (loop && a.duration > 0) { time=std::fmod(time,a.duration); if (time < 0) time+=a.duration; }
		for (const Channel &c : a.channels)
		{
			const auto it=std::upper_bound(c.times.begin(),c.times.end(),time);
			const size_t first=it == c.times.begin() ? 0 : static_cast<size_t>(it-c.times.begin()-1);
			const size_t second=std::min(first+1,c.times.size()-1);
			const float dt=c.times[second]-c.times[first];
			const float t=dt > 0 ? std::clamp((time-c.times[first])/dt,0.0f,1.0f) : 0;
			const size_t stride=c.components*(c.interpolation == Channel::CUBIC ? 3 : 1);
			const size_t offset=c.interpolation == Channel::CUBIC ? c.components : 0;
			const float *v0=&c.values[first*stride+offset], *v1=&c.values[second*stride+offset];
			std::vector<float> v(c.components);
			if (c.path == Channel::ROTATION && c.interpolation == Channel::LINEAR)
			{
				const Vec4 q=slerp({v0[0],v0[1],v0[2],v0[3]}, {v1[0],v1[1],v1[2],v1[3]}, t);
				std::copy(q.begin(),q.end(),v.begin());
			}
			else for (unsigned k=0; k<c.components; ++k)
			{
				if (c.interpolation == Channel::STEP || first == second) v[k]=v0[k];
				else if (c.interpolation == Channel::CUBIC)
				{
					const float t2=t*t,t3=t2*t;
					v[k]=(2*t3-3*t2+1)*v0[k]+(t3-2*t2+t)*dt*v0[c.components+k]+
					     (-2*t3+3*t2)*v1[k]+(t3-t2)*dt*v1[static_cast<int>(k)-static_cast<int>(c.components)];
				}
				else v[k]=v0[k]+(v1[k]-v0[k])*t;
			}
			switch (c.path)
			{
			case Channel::TRANSLATION: std::copy_n(v.begin(),3,translations[c.node].begin()); break;
			case Channel::SCALE: std::copy_n(v.begin(),3,scales[c.node].begin()); break;
			case Channel::ROTATION: rotations[c.node]=normalizedQuaternion({v[0],v[1],v[2],v[3]}); break;
			case Channel::WEIGHTS: result.weights[c.node]=std::move(v); break;
			}
		}
	}
	for (unsigned i : scene.order)
	{
		const Node &n=scene.nodes[i];
		Matrix local=n.hasMatrix ? n.matrix : Matrix::trs(translations[i],rotations[i],scales[i]);
		if (localPostTransforms && i < localPostTransforms->size()) local=local*(*localPostTransforms)[i];
		result.world[i]=n.parent >= 0 ? result.world[n.parent]*local : local;
	}
	return result;
}

void deform(const Scene &scene, unsigned node, const Primitive &primitive, const Pose &pose, std::vector<Vertex> &out)
{
	out=primitive.vertices;
	const Node &n=scene.nodes.at(node);
	std::vector<Matrix> joints;
	if (n.skin >= 0 && primitive.hasJoints)
	{
		const Skin &skin=scene.skins[n.skin];
		for (size_t i=0; i<skin.joints.size(); ++i) joints.push_back(pose.world[skin.joints[i]]*skin.inverseBind[i]);
	}
	for (size_t i=0; i<out.size(); ++i)
	{
		Vertex &v=out[i];
		for (size_t j=0; j<primitive.targets.size() && j<pose.weights[node].size(); ++j)
		{
			const float w=pose.weights[node][j];
			const MorphTarget &target=primitive.targets[j];
			for (unsigned k=0; k<3; ++k)
			{
				if (!target.positions.empty()) v.position[k]+=w*target.positions[i][k];
				if (!target.normals.empty()) v.normal[k]+=w*target.normals[i][k];
				if (!target.tangents.empty()) v.tangent[k]+=w*target.tangents[i][k];
			}
		}
	}
	if (primitive.flatNormals)
		for (size_t i=0; i<out.size(); i+=3)
		{
			Vec3 ab,ac;
			for (unsigned k=0;k<3;++k) { ab[k]=out[i+1].position[k]-out[i].position[k];ac[k]=out[i+2].position[k]-out[i].position[k]; }
			out[i].normal=out[i+1].normal=out[i+2].normal=normalized(cross(ab,ac));
		}
	for (Vertex &v : out)
	{
		Matrix transform=pose.world[node];
		if (!joints.empty())
		{
			transform.v.fill(0);
			for (unsigned j=0; j<v.weights.size(); ++j)
				if (v.weights[j] > 0)
					for (unsigned k=0; k<16; ++k) transform.v[k]+=v.weights[j]*joints[v.joints[j]].v[k];
		}
		v.position=enginePosition(transform.point(v.position));
		v.normal=enginePosition(transform.normal(v.normal));
		Vec3 tangent=enginePosition(transform.vector({v.tangent[0],v.tangent[1],v.tangent[2]}));
		const float projection=dot(tangent,v.normal);
		for (unsigned k=0; k<3; ++k) tangent[k]-=projection*v.normal[k];
		tangent=normalized(tangent);
		std::copy(tangent.begin(),tangent.end(),v.tangent.begin());
		const Vec3 a={transform.v[0],transform.v[1],transform.v[2]}, b={transform.v[4],transform.v[5],transform.v[6]}, c={transform.v[8],transform.v[9],transform.v[10]};
		if (dot(a,cross(b,c)) < 0) v.tangent[3]=-v.tangent[3];
	}
}
Bounds bounds(const Scene &scene, const Pose &pose)
{
	Bounds b;
	std::vector<Vertex> vertices;
	for (unsigned node : scene.drawNodes)
		for (const Primitive &p : scene.meshes[scene.nodes[node].mesh].primitives)
		{
			deform(scene,node,p,pose,vertices);
			for (const Vertex &v : vertices)
			{
				if (b.empty) { b.min=b.max=v.position; b.empty=false; }
				else for (unsigned k=0; k<3; ++k) { b.min[k]=std::min(b.min[k],v.position[k]); b.max[k]=std::max(b.max[k],v.position[k]); }
			}
		}
	return b;
}
int animationIndex(const Scene &scene, const std::string &name)
{
	for (size_t i=0; i<scene.animations.size(); ++i)
		if (scene.animations[i].name == name) return static_cast<int>(i);
	return -1;
}
}
