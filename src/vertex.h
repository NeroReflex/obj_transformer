#pragma once

#include <optional>
#include <vector>

typedef struct vertex {
    float position_x;
    float position_y;
    float position_z;
    float normal_x;
    float normal_y;
    float normal_z;
    float textcoords_u;
    float textcoords_v;
} vertex_t;

typedef struct texture {
    uint32_t width;
    uint32_t height;
    uint32_t miplevel;
    std::vector<uint8_t> data;
} texture_t;

typedef struct material {
    std::optional<std::string> displacement_texture_name;
    std::optional<std::string> normal_texture_name;
    std::optional<std::string> diffuse_texture_name;
    std::optional<std::string> reflection_texture_name;
} material_t;

typedef struct model {
    std::string name;
    std::vector<uint32_t> indexes;
    std::string material_name;
} model_t;
