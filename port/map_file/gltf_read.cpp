#include "gltf_read.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <stdexcept>

#include "cJSON.h"
#include "little_endian.hpp"
#include "png_read.hpp"

namespace port::map {
namespace {

// What is wrong with the file. Thrown and caught in this file only: it can come up anywhere in the tree.
struct Wrong : std::runtime_error {
    using std::runtime_error::runtime_error;
};

using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;
using Matrix = std::array<double, 16>; // by columns, as glTF has them

constexpr Matrix kStill = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
constexpr double kCentimetres = 100;
constexpr std::size_t kMostValues = 16U << 20, kMostDepth = 64;

Matrix operator*(const Matrix &a, const Matrix &b) {
    Matrix out{};
    for (std::size_t column = 0; column < 4; column++) {
        for (std::size_t row = 0; row < 4; row++) {
            for (std::size_t i = 0; i < 4; i++) {
                out[column * 4 + row] += a[i * 4 + row] * b[column * 4 + i];
            }
        }
    }
    return out;
}

const cJSON *get(const cJSON *object, const char *name) { return cJSON_GetObjectItemCaseSensitive(object, name); }

std::size_t number(const cJSON *object, const char *name, std::size_t otherwise) {
    const cJSON *item = get(object, name);
    return cJSON_IsNumber(item) && item->valuedouble >= 0 && item->valuedouble < 4294967296.0
               ? static_cast<std::size_t>(item->valuedouble) : otherwise;
}

template <std::size_t N> std::array<double, N> numbers(const cJSON *object, const char *name, std::array<double, N> otherwise) {
    const cJSON *item = get(object, name);
    if (!cJSON_IsArray(item) || cJSON_GetArraySize(item) != static_cast<int>(N)) {
        return otherwise;
    }
    std::array<double, N> out{};
    for (std::size_t i = 0; i < N; i++) {
        out[i] = cJSON_GetNumberValue(cJSON_GetArrayItem(item, static_cast<int>(i)));
        if (!std::isfinite(out[i])) {
            throw Wrong("a number that is none");
        }
    }
    return out;
}

Matrix node_matrix(const cJSON *node) {
    if (get(node, "matrix") != nullptr) {
        return numbers<16>(node, "matrix", kStill);
    }
    const auto [x, y, z, w] = numbers<4>(node, "rotation", {0, 0, 0, 1});
    const auto scale = numbers<3>(node, "scale", {1, 1, 1});
    const auto move = numbers<3>(node, "translation", {0, 0, 0});
    const Matrix turn = {1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0,
                         2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0,
                         2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0,
                         move[0], move[1], move[2], 1};
    Matrix out = turn;
    for (std::size_t column = 0; column < 3; column++) {
        for (std::size_t row = 0; row < 3; row++) {
            out[column * 4 + row] *= scale[column];
        }
    }
    return out;
}

double determinant(const Matrix &m) {
    return m[0] * (m[5] * m[10] - m[6] * m[9]) - m[4] * (m[1] * m[10] - m[2] * m[9]) + m[8] * (m[1] * m[6] - m[2] * m[5]);
}

// glTF's axes and metres to the game's
std::array<float, 3> to_game(double x, double y, double z, double scale) {
    return {static_cast<float>(x * scale), static_cast<float>(-y * scale), static_cast<float>(-z * scale)};
}

// The game multiplies colours as the numbers stand, glTF's are linear light (map_export.cpp: linear_light)
std::uint8_t game_colour(double linear) {
    const double c = std::clamp(linear, 0.0, 1.0);
    return static_cast<std::uint8_t>(std::lround(255 * (c <= 0.0031308 ? c * 12.92 : 1.055 * std::pow(c, 1 / 2.4) - 0.055)));
}

class Reader {
public:
    explicit Reader(Bytes file) : root_(nullptr, cJSON_Delete) {
        constexpr std::uint32_t kMagic = 0x46546C67, kJson = 0x4E4F534A, kData = 0x004E4942;
        if (file.size() < 20 || get32(file, 0) != kMagic || get32(file, 4) != 2) {
            throw Wrong("not a binary glTF 2 file (.glb)");
        }
        for (std::size_t at = 12; file.size() - at >= 8;) {
            const std::size_t size = get32(file, at);
            if (size > file.size() - at - 8) {
                throw Wrong("cut short");
            }
            const Bytes chunk = file.subspan(at + 8, size);
            if (get32(file, at + 4) == kJson && !root_) {
                root_.reset(cJSON_ParseWithLength(reinterpret_cast<const char *>(chunk.data()), chunk.size()));
            } else if (get32(file, at + 4) == kData && data_.empty()) {
                data_ = chunk;
            }
            at += 8 + size;
        }
        if (!cJSON_IsObject(root_.get())) {
            throw Wrong("its JSON is damaged");
        }
    }

    Geometry read() {
        read_pictures();
        const cJSON *scene = item("scenes", number(root_.get(), "scene", 0));
        const cJSON *node = nullptr;
        cJSON_ArrayForEach(node, get(scene, "nodes")) {
            read_node(static_cast<std::size_t>(std::max(0.0, cJSON_GetNumberValue(node))), kStill, 0, "/");
        }
        return {std::move(out_), std::move(inside_), std::move(markers_)};
    }

private:
    const cJSON *item(const char *list, std::size_t index) const {
        const cJSON *found = index < 0x7FFFFFFF ? cJSON_GetArrayItem(get(root_.get(), list), static_cast<int>(index)) : nullptr;
        if (found == nullptr) {
            throw Wrong(std::string("it names one of its ") + list + " that is not there");
        }
        return found;
    }

    Bytes view(std::size_t index, std::size_t *stride = nullptr) const {
        const cJSON *one = item("bufferViews", index);
        const std::size_t at = number(one, "byteOffset", 0), size = number(one, "byteLength", 0);
        if (number(one, "buffer", 0) != 0 || at > data_.size() || size > data_.size() - at) {
            throw Wrong("its data is not all in the file");
        }
        if (stride != nullptr) {
            *stride = number(one, "byteStride", 0);
        }
        return data_.subspan(at, size);
    }

    // An accessor's values, `width` for each; whole numbers stand for 0 to 1 when it says so
    std::vector<double> values(std::size_t index, std::size_t *width) const {
        constexpr int kByte = 5120, kUbyte = 5121, kShort = 5122, kUshort = 5123, kUint = 5125, kFloat = 5126;
        const cJSON *one = item("accessors", index);
        const std::string type = cJSON_IsString(get(one, "type")) ? get(one, "type")->valuestring : "";
        *width = type == "SCALAR" ? 1 : type == "VEC2" ? 2 : type == "VEC3" ? 3 : type == "VEC4" ? 4 : 0;
        const std::size_t count = number(one, "count", 0), component = number(one, "componentType", 0);
        const std::size_t size = component == kFloat || component == kUint    ? 4
                                 : component == kShort || component == kUshort ? 2
                                 : component == kByte || component == kUbyte   ? 1
                                                                               : 0;
        if (*width == 0 || size == 0 || count > kMostValues) {
            throw Wrong("numbers of a kind that is not read");
        }
        if (get(one, "sparse") != nullptr || get(one, "bufferView") == nullptr) {
            throw Wrong("sparse numbers, which are not read");
        }
        std::size_t stride = 0;
        const Bytes bytes = view(number(one, "bufferView", 0), &stride);
        const std::size_t offset = number(one, "byteOffset", 0), each = *width * size;
        stride = stride != 0 ? stride : each;
        if (count != 0 && (offset > bytes.size() || stride > bytes.size() ||
                           (count - 1) * stride + each > bytes.size() - offset)) {
            throw Wrong("its data is not all in the file");
        }
        const bool parts = cJSON_IsTrue(get(one, "normalized"));
        std::vector<double> out;
        out.reserve(count * *width);
        for (std::size_t i = 0; i < count; i++) {
            for (std::size_t k = 0; k < *width; k++) {
                const std::size_t at = offset + i * stride + k * size;
                switch (component) {
                case kFloat: out.push_back(get_float(bytes, at)); break;
                case kUint: out.push_back(get32(bytes, at)); break;
                case kUshort: out.push_back(get16(bytes, at) / (parts ? 65535.0 : 1.0)); break;
                case kShort: out.push_back(static_cast<std::int16_t>(get16(bytes, at)) / (parts ? 32767.0 : 1.0)); break;
                case kUbyte: out.push_back(bytes[at] / (parts ? 255.0 : 1.0)); break;
                default: out.push_back(static_cast<std::int8_t>(bytes[at]) / (parts ? 127.0 : 1.0)); break;
                }
                if (!std::isfinite(out.back())) {
                    throw Wrong("a number that is none");
                }
            }
        }
        return out;
    }

    void read_pictures() {
        const cJSON *image = nullptr;
        cJSON_ArrayForEach(image, get(root_.get(), "images")) {
            const std::string name = cJSON_IsString(get(image, "name")) ? get(image, "name")->valuestring
                                                                        : std::to_string(out_.pictures.size());
            if (get(image, "bufferView") == nullptr) {
                throw Wrong("texture \"" + name + "\" is not in the file");
            }
            std::string error;
            auto picture = read_png(view(number(image, "bufferView", 0)), &error);
            if (!picture) {
                throw Wrong("texture \"" + name + "\" is " + error);
            }
            out_.pictures.push_back(std::move(*picture));
        }
    }

    void read_node(std::size_t index, const Matrix &parent, std::size_t depth, const std::string &inside) {
        if (depth > kMostDepth) {
            throw Wrong("nodes inside nodes without end");
        }
        const cJSON *node = item("nodes", index);
        const Matrix place = parent * node_matrix(node);
        const std::string name = cJSON_IsString(get(node, "name")) ? get(node, "name")->valuestring : "room_" + std::to_string(index);
        const std::string here = inside + name + "/";
        if (get(node, "mesh") == nullptr) {
            markers_.push_back({name, to_game(place[12], place[13], place[14], kCentimetres)});
        } else {
            Model model;
            model.name = name;
            const cJSON *primitive = nullptr;
            cJSON_ArrayForEach(primitive, get(item("meshes", number(node, "mesh", 0)), "primitives")) {
                constexpr std::size_t kTriangles = 4;
                if (number(primitive, "mode", kTriangles) == kTriangles) { // (points and lines are nothing here)
                    model.surfaces.push_back(read_surface(primitive, place));
                }
            }
            out_.models.push_back(std::move(model));
            inside_.push_back(here);
        }
        const cJSON *child = nullptr;
        cJSON_ArrayForEach(child, get(node, "children")) {
            read_node(static_cast<std::size_t>(std::max(0.0, cJSON_GetNumberValue(child))), place, depth + 1, here);
        }
    }

    Surface read_surface(const cJSON *primitive, const Matrix &place) {
        Surface surface;
        std::array<double, 4> tint = {1, 1, 1, 1};
        if (get(primitive, "material") != nullptr) {
            const cJSON *material = item("materials", number(primitive, "material", 0));
            const cJSON *shading = get(material, "pbrMetallicRoughness");
            const std::string alpha = cJSON_IsString(get(material, "alphaMode")) ? get(material, "alphaMode")->valuestring : "";
            surface.name = cJSON_IsString(get(material, "name")) ? get(material, "name")->valuestring : "";
            surface.blending = alpha == "BLEND" ? Blending::mixed : Blending::none;
            tint = numbers<4>(shading, "baseColorFactor", tint);
            const cJSON *metal = get(shading, "metallicFactor");
            surface.metal = cJSON_IsNumber(metal) && metal->valuedouble >= 0.5;
            if (const cJSON *texture = get(shading, "baseColorTexture")) {
                surface.picture = static_cast<int>(number(item("textures", number(texture, "index", 0)), "source", 0));
                item("images", static_cast<std::size_t>(surface.picture));
            }
        }
        const cJSON *attributes = get(primitive, "attributes");
        std::size_t width = 0;
        const std::vector<double> positions = attribute(attributes, "POSITION", 3, &width);
        const std::size_t count = positions.size() / 3;
        const auto optional = [&](const char *name, std::size_t least, std::size_t *each) {
            std::vector<double> found = get(attributes, name) != nullptr ? attribute(attributes, name, least, each) : std::vector<double>{};
            if (!found.empty() && found.size() != count * *each) {
                throw Wrong(std::string("a mesh with too few of ") + name);
            }
            return found;
        };
        std::size_t colour_width = 4, uv_width = 2, normal_width = 3;
        const std::vector<double> normals = optional("NORMAL", 3, &normal_width), uvs = optional("TEXCOORD_0", 2, &uv_width),
                                  colours = optional("COLOR_0", 3, &colour_width);
        for (std::size_t i = 0; i < count; i++) {
            Vertex vertex;
            const double x = positions[i * 3], y = positions[i * 3 + 1], z = positions[i * 3 + 2];
            vertex.position = to_game(place[0] * x + place[4] * y + place[8] * z + place[12],
                                      place[1] * x + place[5] * y + place[9] * z + place[13],
                                      place[2] * x + place[6] * y + place[10] * z + place[14], kCentimetres);
            for (const float axis : vertex.position) {
                constexpr float kFarthest = 1e6F; // 10 km: past it whole centimetres are no longer exact
                if (!(std::abs(axis) <= kFarthest)) {
                    throw Wrong("a mesh that reaches farther than 10 km");
                }
            }
            if (!normals.empty()) {
                vertex.normal = turned(place, normals[i * 3], normals[i * 3 + 1], normals[i * 3 + 2]);
            }
            if (!uvs.empty()) {
                vertex.uv = {static_cast<float>(uvs[i * 2]), static_cast<float>(uvs[i * 2 + 1])};
            }
            for (std::size_t c = 0; c < 4; c++) {
                const double own = c < colour_width && !colours.empty() ? colours[i * colour_width + c] : 1.0;
                vertex.colour[c] = c < 3 ? game_colour(own * tint[c])
                                         : static_cast<std::uint8_t>(std::lround(255 * std::clamp(own * tint[c], 0.0, 1.0)));
            }
            surface.vertices.push_back(vertex);
        }
        read_triangles(primitive, surface, determinant(place) < 0);
        if (normals.empty()) {
            face_outward(surface);
        }
        return surface;
    }

    std::vector<double> attribute(const cJSON *attributes, const char *name, std::size_t least, std::size_t *width) const {
        if (get(attributes, name) == nullptr) {
            throw Wrong(std::string("a mesh without ") + name);
        }
        std::vector<double> out = values(number(attributes, name, 0), width);
        if (*width < least || (*width != least && *width != 4)) {
            throw Wrong(std::string(name) + " of a kind that is not read");
        }
        return out;
    }

    void read_triangles(const cJSON *primitive, Surface &surface, bool mirrored) const {
        if (get(primitive, "indices") != nullptr) {
            std::size_t width = 0;
            for (const double index : values(number(primitive, "indices", 0), &width)) {
                if (index < 0 || index >= static_cast<double>(surface.vertices.size())) {
                    throw Wrong("a triangle with a corner that is not there");
                }
                surface.triangles.push_back(static_cast<std::uint32_t>(index));
            }
        } else {
            for (std::size_t i = 0; i < surface.vertices.size(); i++) {
                surface.triangles.push_back(static_cast<std::uint32_t>(i));
            }
        }
        surface.triangles.resize(surface.triangles.size() / 3 * 3);
        for (std::size_t i = 0; mirrored && i < surface.triangles.size(); i += 3) {
            std::swap(surface.triangles[i + 1], surface.triangles[i + 2]);
        }
    }

    // A normal goes by the matrix's cofactors, so that a squashed node's still stand upright on its faces
    static std::array<float, 3> turned(const Matrix &m, double x, double y, double z) {
        const double side = determinant(m) < 0 ? -1 : 1;
        const std::array<double, 3> n = {
            side * ((m[5] * m[10] - m[6] * m[9]) * x + (m[2] * m[9] - m[1] * m[10]) * y + (m[1] * m[6] - m[2] * m[5]) * z),
            side * ((m[6] * m[8] - m[4] * m[10]) * x + (m[0] * m[10] - m[2] * m[8]) * y + (m[2] * m[4] - m[0] * m[6]) * z),
            side * ((m[4] * m[9] - m[5] * m[8]) * x + (m[1] * m[8] - m[0] * m[9]) * y + (m[0] * m[5] - m[1] * m[4]) * z)};
        const double length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        return length > 0 ? to_game(n[0] / length, n[1] / length, n[2] / length, 1) : std::array<float, 3>{0, -1, 0};
    }

    // A mesh that came without normals: flat faces
    static void face_outward(Surface &surface) {
        Surface flat = surface;
        flat.vertices.clear();
        for (std::size_t i = 0; i < surface.triangles.size(); i += 3) {
            std::array<Vertex, 3> t = {surface.vertices[surface.triangles[i]], surface.vertices[surface.triangles[i + 1]],
                                       surface.vertices[surface.triangles[i + 2]]};
            std::array<float, 3> u{}, v{};
            for (std::size_t k = 0; k < 3; k++) {
                u[k] = t[1].position[k] - t[0].position[k];
                v[k] = t[2].position[k] - t[0].position[k];
            }
            const std::array<float, 3> n = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
            const float length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            for (std::size_t k = 0; k < 3; k++) {
                if (length > 0) {
                    t[k].normal = {n[0] / length, n[1] / length, n[2] / length};
                }
                flat.triangles[i + k] = static_cast<std::uint32_t>(flat.vertices.size());
                flat.vertices.push_back(t[k]);
            }
        }
        surface = std::move(flat);
    }

    Json root_;
    Bytes data_;
    Models out_;
    std::vector<std::string> inside_;
    std::vector<Marker> markers_;
};

} // namespace

std::optional<Geometry> read_glb(Bytes file, std::string *error) {
    try {
        return Reader(file).read();
    } catch (const Wrong &wrong) {
        if (error != nullptr) {
            *error = wrong.what();
        }
        return std::nullopt;
    }
}

} // namespace port::map
