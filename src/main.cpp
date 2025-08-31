#include "tiny_obj_loader.h"

#include <string.h>
#include <array>
#include <iostream>
#include <vector>
#include <unordered_map>
#include <memory>
#include <filesystem>
#include <string>
#include <inttypes.h>
#include <algorithm>
#include <optional>
#include <fstream>
#include <regex>
#include <tuple>

#include "vertex.h"

#include <archive.h>
#include <archive_entry.h>

/*
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "stb_image_resize.h"

#define STB_IMAGE_IMPLEMENTATION
#include <stb/stb_image.h>
*/
#define COMPRESS_VERTICES 1

static int write_tar(
	std::filesystem::path directory,
	const std::vector<vertex_t>& vertices,
	const std::vector<model_t>& models,
	const std::unordered_map<std::string, texture_t>& textures,
	const std::unordered_map<std::string, material_t>& materials
) {
	const std::string dirname = directory.string();

	// write the vertex buffer since it's shared amongs every mesh
	{
		const std::string filename = dirname + "/vertex_buffer";
		std::ofstream outFile(filename, std::ios::binary);
		const size_t vertex_buffer_bytes = vertices.size() * sizeof(vertex_t);
		outFile.write((const char*)vertices.data(), vertex_buffer_bytes);
	}

	std::stringstream textures_filename_builder;
	textures_filename_builder << dirname << "/textures";
	std::filesystem::create_directory(textures_filename_builder.str());

	for (const auto& texture: textures) {
		std::stringstream texture_dirname_builder;
		texture_dirname_builder << textures_filename_builder.str() << "/" << texture.first << "/";
		const std::string texture_dirname = texture_dirname_builder.str();
		std::filesystem::create_directory(texture_dirname);

		std::string texture_data_filename = texture_dirname + "data";
		std::ofstream outFile(texture_data_filename, std::ios::binary);
		const size_t texture_bytes = texture.second.data.size() * sizeof(uint8_t);
		outFile.write((const char*)texture.second.data.data(), texture_bytes);

		std::string width_filename = texture_dirname + "width.txt";
    	std::ofstream widthFile(width_filename);
		widthFile << texture.second.width;

		std::string height_filename = texture_dirname + "height.txt";
    	std::ofstream heightFile(height_filename);
		heightFile << texture.second.height;

		std::string miplevel_filename = texture_dirname + "miplevel.txt";
    	std::ofstream miplevelFile(miplevel_filename);
		miplevelFile << texture.second.miplevel;
	}

	for (const auto& material: materials) {
		std::stringstream material_path_builder;
		material_path_builder << dirname << "/materials/";
		std::filesystem::create_directory(material_path_builder.str());

		material_path_builder << material.first;
		std::filesystem::create_directory(material_path_builder.str());

		if (material.second.diffuse_texture_name.has_value()) {
			const auto texture_name = material.second.diffuse_texture_name.value();
			
			std::stringstream link_name_builder;
			link_name_builder << material_path_builder.str() << "/diffuse_texture";

			std::stringstream link_path_builder;
			link_path_builder << "./../../textures/" << texture_name;

			const std::string link_name = link_name_builder.str();
			const std::string link_path = link_path_builder.str();

			std::filesystem::create_symlink(link_path, link_name);
		}

		if (material.second.reflection_texture_name.has_value()) {
			const auto texture_name = material.second.reflection_texture_name.value();
			
			std::stringstream link_name_builder;
			link_name_builder << material_path_builder.str() << "/reflection_texture";

			std::stringstream link_path_builder;
			link_path_builder << "./../../textures/" << texture_name;

			const std::string link_name = link_name_builder.str();
			const std::string link_path = link_path_builder.str();

			std::filesystem::create_symlink(link_path, link_name);
		}

		if (material.second.normal_texture_name.has_value()) {
			const std::string texture_name = material.second.normal_texture_name.value();

			std::stringstream link_name_builder;
			link_name_builder << material_path_builder.str() << "/normal_texture";

			std::stringstream link_path_builder;
			link_path_builder << "./../../textures/" << texture_name;

			const std::string link_name = link_name_builder.str();
			const std::string link_path = link_path_builder.str();

			std::filesystem::create_symlink(link_path, link_name);
		}

		if (material.second.displacement_texture_name.has_value()) {
			const std::string texture_name = material.second.displacement_texture_name.value();

			std::stringstream link_name_builder;
			link_name_builder << material_path_builder.str() << "/displacement_texture";

			std::stringstream link_path_builder;
			link_path_builder << "./../../textures/" << texture_name;

			const std::string link_name = link_name_builder.str();
			const std::string link_path = link_path_builder.str();

			std::filesystem::create_symlink(link_path, link_name);
		}
	}

	for (const auto& model: models) {
		std::stringstream model_path_builder;
		model_path_builder << dirname << "/models/";
		std::filesystem::create_directory(model_path_builder.str());
		model_path_builder << model.name;
		std::filesystem::create_directory(model_path_builder.str());
		const std::string model_path = model_path_builder.str();

		std::stringstream link_material_name_builder;
		link_material_name_builder << model_path << "/material";

		std::stringstream link_material_path_builder;
		link_material_path_builder << "./../../materials/" << model.material_name;
		std::filesystem::create_symlink(link_material_path_builder.str(), link_material_name_builder.str());

		std::stringstream indexes_filename_builder;
		indexes_filename_builder << model_path << "/indexes";

		std::ofstream outFile(indexes_filename_builder.str(), std::ios::binary);
		outFile.write((const char*)model.indexes.data(), model.indexes.size() * sizeof(uint32_t));
	}

	auto current_path = std::filesystem::current_path();

	std::stringstream cmd_builder;
	cmd_builder << "tar -cf " << current_path << "/" << dirname << ".tar .";

	std::filesystem::current_path(dirname);

	return system(cmd_builder.str().c_str());
}

std::string exec(const char* cmd) {
    std::array<char, 4096> buffer;
    std::string result;
    std::unique_ptr<FILE, decltype(&pclose)> pipe(popen(cmd, "r"), pclose);
    if (!pipe) {
        throw std::runtime_error("popen() failed!");
    }
    while (fgets(buffer.data(), buffer.size(), pipe.get()) != nullptr) {
        result += buffer.data();
    }
    return result;
}

// Function to count the number of miplevels using regex
int countMiplevels(const std::string& output) {
    std::regex mipLevelRegex("Processing miplevel \\d+ for texture...");
    return std::distance(std::sregex_iterator(output.begin(), output.end(), mipLevelRegex),
                         std::sregex_iterator());
}

// Function to extract width and height of miplevel 0
std::tuple<int, int> extractMiplevel0Info(const std::string& output) {
    std::regex mipLevelRegex("Processing miplevel 0 for texture...\\s*Source data size.*?width = (\\d+) px\\s+height = (\\d+) px");
    std::smatch match;

    if (std::regex_search(output, match, mipLevelRegex)) {
        int width = std::stoi(match[1].str());
        int height = std::stoi(match[2].str());
        return std::make_tuple(width, height);
    } else {
        throw std::runtime_error("Miplevel 0 information not found.");
    }
}

static std::optional<texture_t> load_texture(const std::string& path, const std::string& name) noexcept {
	std::string filename = path + "/" + name;
	if (!std::filesystem::exists(filename)) {
		std::cerr << "Path " << filename << " not found" << std::endl;
		return std::optional<texture_t>();
	}

	if (std::filesystem::is_directory(filename)) {
		std::cerr << "Path " << filename << " is a directory, not a file" << std::endl;
		return std::optional<texture_t>();
	}

	std::string out_filename = filename + ".dds";

	std::stringstream cmdline;
	cmdline << "compressonatorcli -noprogress -miplevels 20 -fd BC7 " << filename << " " << out_filename;
	std::string cmd = cmdline.str();

	const auto result = exec(cmd.c_str());

	const auto info = extractMiplevel0Info(result);
	std::cout << "width: " << std::get<0>(info) << std::endl << "height: " << std::get<1>(info) << std::endl;
	const auto miplevels = countMiplevels(result);
	std::cout << "mipmap levels:" << miplevels;

	if (std::get<0>(info) <= 0) {
		std::cerr << "Invalid width!" << std::endl;
		exit(-EINVAL);
	}

	if (std::get<1>(info) <= 0) {
		std::cerr << "Invalid height!" << std::endl;
		exit(-EINVAL);
	}

	if (miplevels <= 0) {
		std::cerr << "Invalid miplevels!" << std::endl;
		exit(-EINVAL);
	}

	std::cout << std::endl;

	//std::cout << result << std::endl;

	if (!std::filesystem::exists(out_filename)) {
		std::cerr << "Path " << out_filename << " not found" << std::endl;
		return std::optional<texture_t>();
	}

	std::ifstream result_file(out_filename, std::ios::binary);

	texture_t texture = {
		.width = static_cast<uint32_t>(std::get<0>(info)),
		.height = static_cast<uint32_t>(std::get<1>(info)),
		.miplevel = static_cast<uint32_t>(miplevels),
		.data = std::vector<uint8_t>((std::istreambuf_iterator<char>(result_file)), std::istreambuf_iterator<char>()),
	};

	std::filesystem::remove(out_filename);

	return texture;
}

int main(int argc, char** argv) {

    if (argc < 2) {
		std::cerr << "Wrong parameters." << std::endl;

		return EXIT_FAILURE;
	}
	
	const std::string filename = std::string(argv[1]);
	std::string dirpath = filename;
	if (!std::filesystem::exists(filename)) {
		std::cerr << "The specified OBJ file " << filename << " could not be found.";

		return EXIT_FAILURE;
	}
	
	while ((dirpath[dirpath.size() - 1] != '/') && (dirpath[dirpath.size() - 1] != '\\') && (dirpath.size() > 0)) {
		dirpath = dirpath.substr(0, dirpath.size() - 1);
	}

	dirpath += "./";

	std::string materialBaseDir(dirpath);

    std::vector<tinyobj::material_t> mat;

    tinyobj::attrib_t attrib;
    std::vector<tinyobj::shape_t> shapes;

	// HERE load filename obj and textures from dirpath
	std::string warn;
	std::string err;

	bool ret = tinyobj::LoadObj(&attrib, &shapes, &mat, &warn, &err, filename.c_str(), materialBaseDir.c_str(), true, true);
	if (!warn.empty()) {
		std::cout << "WARN: " << warn << std::endl;
	}
	if (!err.empty()) {
		std::cerr << "ERR: " << err << std::endl;
	}
    
	std::cout << "Loaded " << shapes.size() << " shapes." << std::endl;

	std::vector<vertex_t> vertices;
	std::vector<model_t> models;
	std::unordered_map<std::string, texture_t> textures;
	std::unordered_map<std::string, material_t> materials;

	uint32_t spared = 0;

	for (const auto& shape : shapes) {
		//uint32_t vertex_index = 0;

		// ATTENZIONE: questo codice assume che una forma abbia un solo materiale associato
		const auto materialIndex = shape.mesh.material_ids[0]; 
		std::string material_name((materialIndex < 0) ? std::string("default_mtl") : mat[materialIndex].name);

		std::string meshCompositeName = shape.name + "/" + material_name;

		std::cout << meshCompositeName << std::endl;

		std::vector<uint32_t> indexes;

		for (const auto& index : shape.mesh.indices) {
			vertex_t vtx = {
				.position_x = attrib.vertices[(index.vertex_index * 3) + 0],
				.position_y = attrib.vertices[(index.vertex_index * 3) + 1],
				.position_z = attrib.vertices[(index.vertex_index * 3) + 2],
				.normal_x = attrib.normals[(index.normal_index * 3) + 0],
				.normal_y = attrib.normals[(index.normal_index * 3) + 1],
				.normal_z = attrib.normals[(index.normal_index * 3) + 2],
				.textcoords_u = attrib.texcoords[(index.texcoord_index * 2) + 0],
				.textcoords_v = attrib.texcoords[(index.texcoord_index * 2) + 1],
			};

			bool found = false;

#if COMPRESS_VERTICES
			for (uint32_t i = 0; i < vertices.size(); i++) {
				if (memcmp((const void*)&vertices[i], (const void*)&vtx, sizeof(vertex_t)) == 0) {
					found = true;
					indexes.push_back(i);
					break;
				}
			}
#endif

			if (!found) {
				indexes.push_back(vertices.size());
				vertices.push_back(vtx);
			} else {
				spared++;
			}
		}

		const std::string diffuse_filename(mat[materialIndex].diffuse_texname);
		std::string diffuse_texture_name = std::string(diffuse_filename);
		std::replace(diffuse_texture_name.begin(), diffuse_texture_name.end(), '/', '_');
		//std::replace(diffuse_texture_name.begin(), diffuse_texture_name.end(), ".tga", ".dds");

		const std::string reflection_filename(mat[materialIndex].reflection_texname);
		std::string reflection_texture_name = std::string(reflection_filename);
		std::replace(reflection_texture_name.begin(), reflection_texture_name.end(), '/', '_');
		//std::replace(reflection_texture_name.begin(), reflection_texture_name.end(), ".tga", ".dds");

		const std::string normal_filename(mat[materialIndex].normal_texname);
		std::string normal_texture_name = std::string(normal_filename);
		std::replace(normal_texture_name.begin(), normal_texture_name.end(), '/', '_');
		//std::replace(normal_texture_name.begin(), normal_texture_name.end(), ".tga", ".dds");

		const std::string displacement_filename(mat[materialIndex].displacement_texname);
		std::string displacement_texture_name = std::string(displacement_filename);
		std::replace(displacement_texture_name.begin(), displacement_texture_name.end(), '/', '_');
		//std::replace(normal_texture_name.begin(), normal_texture_name.end(), ".tga", ".dds");

		auto it = materials.find(material_name);
		if (it == materials.end()) {
			material_t material;
			std::cout << "Loading (diffuse) texture " << diffuse_filename << std::endl;
			const auto diffuse_texture_data = load_texture(materialBaseDir, diffuse_filename);
			if (!diffuse_texture_data.has_value()) {
				material.diffuse_texture_name = std::optional<std::string>();
				std::cerr << "No diffuse texture data" << std::endl;
			} else {
				textures.insert({diffuse_texture_name, diffuse_texture_data.value()});
				material.diffuse_texture_name = diffuse_texture_name;
			}

			std::cout << "Loading (reflection) texture " << diffuse_filename << std::endl;
			const auto reflection_texture_data = load_texture(materialBaseDir, reflection_filename);
			if (!reflection_texture_data.has_value()) {
				material.reflection_texture_name = std::optional<std::string>();
				std::cerr << "No reflection texture data" << std::endl;
			} else {
				textures.insert({reflection_texture_name, reflection_texture_data.value()});
				material.reflection_texture_name = reflection_texture_name;
			}

			std::cout << "Loading (normals) texture " << normal_filename << std::endl;
			const auto normal_texture_data = load_texture(materialBaseDir, normal_filename);
			if (!normal_texture_data.has_value()) {
				material.normal_texture_name = std::optional<std::string>();
				std::cerr << "No reflection texture data" << std::endl;
			} else {
				textures.insert({normal_texture_name, reflection_texture_data.value()});
				material.normal_texture_name = normal_texture_name;
			}

			std::cout << "Loading (normals) texture " << displacement_filename << std::endl;
			const auto displacement_texture_data = load_texture(materialBaseDir, displacement_filename);
			if (!displacement_texture_data.has_value()) {
				material.displacement_texture_name = std::optional<std::string>();
				std::cerr << "No reflection texture data" << std::endl;
			} else {
				textures.insert({displacement_texture_name, displacement_texture_data.value()});
				material.displacement_texture_name = displacement_texture_name;
			}

			materials.insert({material_name, material});
		}

		const model_t model = {
			.name = shape.name,
			.indexes = indexes,
			.material_name = material_name,
		};

		models.push_back(model);
	}

	std::cout << std::endl;
	std::cout << "Done. spared " << spared << " vertices, extracted " << vertices.size() << " vertices" << std::endl;

	std::cout << std::endl;
	std::cout << "models: " << models.size() << std::endl;
	std::cout << "textures: " << textures.size() << std::endl;
	std::cout << "materials: " << materials.size() << std::endl;
	std::cout << std::endl;

	std::filesystem::path directory("./temp");
	std::cout << "Writing " << directory << std::endl;

	if (std::filesystem::exists(directory)) {
		std::filesystem::remove_all(directory);
	}

	if (!std::filesystem::create_directory(directory)) {
		std::cerr << "Couldn't create the '" << directory << "' directory" << std::endl;
		return -EIO;
	}

	return write_tar(directory, vertices, models, textures, materials);
}

static_assert(sizeof(vertex_t) == 4 * (3+3+2));