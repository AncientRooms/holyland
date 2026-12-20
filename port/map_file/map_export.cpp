#include "map_export.hpp"

#include <algorithm>
#include <limits>
#include <memory>
#include <cmath>
#include <utility>

#include "cJSON.h"
#include "little_endian.hpp"
#include "port/sha256.hpp"

// libchdr's miniz, declared as it is built (cmake/libchdr.cmake)
#define MINIZ_NO_STDIO
#define MINIZ_NO_ARCHIVE_APIS
#include "deps/miniz-3.1.2/miniz.h"

namespace port::map {
namespace {

using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;

std::string text_of(const cJSON *json) {
    const std::unique_ptr<char, decltype(&cJSON_free)> text(cJSON_PrintUnformatted(json), cJSON_free);
    return text ? std::string(text.get()) : std::string();
}

cJSON *add_to(cJSON *array, cJSON *item) {
    cJSON_AddItemToArray(array, item);
    return item;
}

void add_text(cJSON *object, std::string_view name, const std::string &text) {
    cJSON_AddStringToObject(object, std::string(name).c_str(), text.c_str());
}

void add_number(cJSON *object, const char *name, std::size_t value) {
    cJSON_AddNumberToObject(object, name, static_cast<double>(value));
}

// ---- glTF -----------------------------------------------------------------------------------------------------------
constexpr int kFloat = 5126, kShort = 5123, kWord = 5125; // glTF's component types (the last two unsigned)
constexpr float kMetres = 0.01F;

// The game's axes to glTF's: y and z the other way round, a half turn, so triangles keep their facing
std::array<float, 3> to_gltf(const std::array<float, 3> &v, float scale) {
    return {v[0] * scale, -v[1] * scale, -v[2] * scale};
}

// The game multiplies texture by colour as the numbers stand; glTF's colours are linear light
std::uint16_t linear_light(std::uint8_t colour) {
    const double c = colour / 255.0;
    const double linear = c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
    return static_cast<std::uint16_t>(std::lround(linear * 65535));
}

class Glb {
public:
    Glb() : root_(cJSON_CreateObject(), cJSON_Delete) {
        cJSON *asset = cJSON_AddObjectToObject(root_.get(), "asset");
        add_text(asset, "version", "2.0");
        add_text(asset, "copyright", "Game data from the player's own disc: not to be shared");
        cJSON *used = cJSON_AddArrayToObject(root_.get(), "extensionsUsed");
        add_to(used, cJSON_CreateString("KHR_materials_unlit"));
        cJSON *scene = add_to(cJSON_AddArrayToObject(root_.get(), "scenes"), cJSON_CreateObject());
        add_number(root_.get(), "scene", 0);
        scene_nodes_ = cJSON_AddArrayToObject(scene, "nodes");
        for (auto &[array, name] : {std::pair{&nodes_, "nodes"}, std::pair{&meshes_, "meshes"},
                                    std::pair{&materials_, "materials"}, std::pair{&textures_, "textures"},
                                    std::pair{&images_, "images"}, std::pair{&accessors_, "accessors"},
                                    std::pair{&views_, "bufferViews"}}) {
            *array = cJSON_CreateArray();
            names_.emplace_back(*array, name);
        }
    }
    ~Glb() {
        for (const auto &[array, name] : names_) { // (those finish() did not give away)
            cJSON_Delete(array);
        }
    }
    Glb(const Glb &) = delete;
    Glb &operator=(const Glb &) = delete;

    void add_picture(const Picture &picture) {
        std::size_t size = 0;
        const std::unique_ptr<void, decltype(&mz_free)> png(
            tdefl_write_image_to_png_file_in_memory_ex(picture.rgba.data(), static_cast<int>(picture.width),
                                                       static_cast<int>(picture.height), 4, &size, 6, MZ_FALSE),
            mz_free);
        const auto *bytes = static_cast<const std::uint8_t *>(png.get());
        cJSON *image = add_to(images_, cJSON_CreateObject());
        add_number(image, "bufferView", add_view({bytes, png ? size : 0}));
        add_text(image, "mimeType", "image/png");
        cJSON *texture = add_to(textures_, cJSON_CreateObject());
        add_number(texture, "source", static_cast<std::size_t>(cJSON_GetArraySize(images_)) - 1);
        bool clear = false;
        for (std::size_t i = 3; i < picture.rgba.size(); i += 4) {
            clear = clear || picture.rgba[i] < 128;
        }
        has_clear_pixels_.push_back(clear);
    }

    void add_model(const Model &model) {
        cJSON *mesh = cJSON_CreateObject();
        add_text(mesh, "name", model.name);
        cJSON *primitives = cJSON_AddArrayToObject(mesh, "primitives");
        for (const Surface &surface : model.surfaces) {
            if (!surface.triangles.empty()) {
                add_surface(primitives, surface);
            }
        }
        cJSON *node = add_to(nodes_, cJSON_CreateObject());
        add_text(node, "name", model.name);
        add_to(scene_nodes_, cJSON_CreateNumber(cJSON_GetArraySize(nodes_) - 1));
        if (cJSON_GetArraySize(primitives) == 0) { // (glTF has no empty mesh: a node alone)
            cJSON_Delete(mesh);
            return;
        }
        add_to(meshes_, mesh);
        cJSON_AddNumberToObject(node, "mesh", cJSON_GetArraySize(meshes_) - 1);
    }

    std::vector<std::uint8_t> finish() {
        cJSON *buffer = add_to(cJSON_AddArrayToObject(root_.get(), "buffers"), cJSON_CreateObject());
        add_number(buffer, "byteLength", data_.size());
        for (const auto &[array, name] : std::exchange(names_, {})) {
            if (cJSON_GetArraySize(array) > 0) {
                cJSON_AddItemToObject(root_.get(), name, array);
            } else {
                cJSON_Delete(array);
            }
        }
        std::string json = text_of(root_.get());
        json.resize((json.size() + 3) / 4 * 4, ' ');

        std::vector<std::uint8_t> out;
        constexpr std::uint32_t kMagic = 0x46546C67, kJsonChunk = 0x4E4F534A, kDataChunk = 0x004E4942;
        const std::size_t size = 12 + 8 + json.size() + 8 + data_.size();
        for (const std::uint32_t word : {kMagic, 2U, static_cast<std::uint32_t>(size),
                                         static_cast<std::uint32_t>(json.size()), kJsonChunk}) {
            put32(out, word);
        }
        out.insert(out.end(), json.begin(), json.end());
        put32(out, static_cast<std::uint32_t>(data_.size()));
        put32(out, kDataChunk);
        out.insert(out.end(), data_.begin(), data_.end());
        return out;
    }

private:
    static void put32(std::vector<std::uint8_t> &out, std::uint32_t word) {
        for (int shift = 0; shift < 32; shift += 8) {
            out.push_back(static_cast<std::uint8_t>(word >> shift));
        }
    }

    std::size_t add_view(std::span<const std::uint8_t> bytes) {
        cJSON *view = add_to(views_, cJSON_CreateObject());
        add_number(view, "buffer", 0);
        add_number(view, "byteOffset", data_.size());
        add_number(view, "byteLength", bytes.size());
        data_.insert(data_.end(), bytes.begin(), bytes.end());
        data_.resize((data_.size() + 3) / 4 * 4);
        return static_cast<std::size_t>(cJSON_GetArraySize(views_)) - 1;
    }

    template <typename T>
    std::size_t add_accessor(const std::vector<T> &values, int component, const char *type, std::size_t count) {
        const std::size_t view = add_view({reinterpret_cast<const std::uint8_t *>(values.data()), values.size() * sizeof(T)});
        cJSON *accessor = add_to(accessors_, cJSON_CreateObject());
        add_number(accessor, "bufferView", view);
        cJSON_AddNumberToObject(accessor, "componentType", component);
        add_number(accessor, "count", count);
        add_text(accessor, "type", type);
        return static_cast<std::size_t>(cJSON_GetArraySize(accessors_)) - 1;
    }

    void add_surface(cJSON *primitives, const Surface &surface) {
        std::vector<float> positions, normals, uvs;
        std::vector<std::uint16_t> colours;
        for (const Vertex &vertex : surface.vertices) {
            const auto position = to_gltf(vertex.position, kMetres), normal = to_gltf(vertex.normal, 1);
            positions.insert(positions.end(), position.begin(), position.end());
            normals.insert(normals.end(), normal.begin(), normal.end());
            uvs.insert(uvs.end(), vertex.uv.begin(), vertex.uv.end());
            colours.insert(colours.end(), {linear_light(vertex.colour[0]), linear_light(vertex.colour[1]),
                                           linear_light(vertex.colour[2]),
                                           static_cast<std::uint16_t>(vertex.colour[3] * 257)});
        }
        const std::size_t count = surface.vertices.size();
        cJSON *primitive = add_to(primitives, cJSON_CreateObject());
        cJSON *attributes = cJSON_AddObjectToObject(primitive, "attributes");
        add_number(attributes, "POSITION", add_accessor(positions, kFloat, "VEC3", count));
        add_bounds(cJSON_GetArrayItem(accessors_, cJSON_GetArraySize(accessors_) - 1), positions);
        if (surface.name.empty()) { // (a collision mesh has only its points)
            add_number(attributes, "NORMAL", add_accessor(normals, kFloat, "VEC3", count));
            add_number(attributes, "TEXCOORD_0", add_accessor(uvs, kFloat, "VEC2", count));
            add_number(attributes, "COLOR_0", add_accessor(colours, kShort, "VEC4", count));
            cJSON_AddTrueToObject(cJSON_GetArrayItem(accessors_, cJSON_GetArraySize(accessors_) - 1), "normalized");
        }
        add_number(primitive, "indices", add_accessor(surface.triangles, kWord, "SCALAR", surface.triangles.size()));
        add_number(primitive, "material", material(surface));
    }

    static void add_bounds(cJSON *accessor, const std::vector<float> &positions) {
        std::array<double, 3> low, high;
        low.fill(std::numeric_limits<double>::max());
        high.fill(std::numeric_limits<double>::lowest());
        for (std::size_t i = 0; i < positions.size(); i++) {
            low[i % 3] = std::min<double>(low[i % 3], positions[i]);
            high[i % 3] = std::max<double>(high[i % 3], positions[i]);
        }
        cJSON_AddItemToObject(accessor, "min", cJSON_CreateDoubleArray(low.data(), 3));
        cJSON_AddItemToObject(accessor, "max", cJSON_CreateDoubleArray(high.data(), 3));
    }

    // Named for what glTF cannot say of it: "added" light, or which collision list ("collision_floor")
    std::size_t material(const Surface &surface) {
        const bool cut_out = surface.picture >= 0 && has_clear_pixels_[static_cast<std::size_t>(surface.picture)];
        const std::string look = !surface.name.empty()                  ? "collision_" + surface.name
                                 : surface.blending == Blending::added ? "added"
                                 : surface.blending == Blending::mixed ? "mixed"
                                 : cut_out                             ? "cutout"
                                                                       : "solid";
        const auto [found, fresh] = material_numbers_.try_emplace({look, surface.picture}, material_numbers_.size());
        if (!fresh) {
            return found->second;
        }
        cJSON *out = add_to(materials_, cJSON_CreateObject());
        add_text(out, "name", surface.name.empty() ? look + "_" + std::to_string(found->second) : look);
        cJSON_AddTrueToObject(out, "doubleSided"); // (the PS2 draws both sides of everything)
        cJSON_AddObjectToObject(cJSON_AddObjectToObject(out, "extensions"), "KHR_materials_unlit");
        if (look == "cutout") {
            add_text(out, "alphaMode", "MASK");
        } else if (look != "solid") {
            add_text(out, "alphaMode", "BLEND");
        }
        cJSON *shading = cJSON_AddObjectToObject(out, "pbrMetallicRoughness");
        if (surface.picture >= 0) {
            add_number(cJSON_AddObjectToObject(shading, "baseColorTexture"), "index",
                       static_cast<std::size_t>(surface.picture));
        }
        return found->second;
    }

    Json root_;
    cJSON *scene_nodes_ = nullptr; // in root_
    cJSON *nodes_, *meshes_, *materials_, *textures_, *images_, *accessors_, *views_;
    std::vector<std::pair<cJSON *, const char *>> names_; // the arrays above, ours until finish()
    std::map<std::pair<std::string, int>, std::size_t> material_numbers_;
    std::vector<bool> has_clear_pixels_;
    std::vector<std::uint8_t> data_;
};

// ---- map.json --------------------------------------------------------------------------------------------------------
const char *type_name(FieldType type) {
    switch (type) {
    case FieldType::f32: return "f32";
    case FieldType::u8: return "u8";
    case FieldType::s16: return "s16";
    case FieldType::u16: return "u16";
    case FieldType::bits: return "bits";
    }
    return "";
}

cJSON *fields_json(const ListInfo &info) {
    cJSON *out = cJSON_CreateArray();
    for (const Field &field : info.fields) {
        cJSON *one = add_to(out, cJSON_CreateObject());
        add_text(one, "name", std::string(field.name));
        add_text(one, "type", type_name(field.type));
        add_number(one, "count", field.count);
        cJSON_AddBoolToObject(one, "editable", field.editable);
        if (field.type == FieldType::bits) {
            add_number(one, "width", field.width);
        }
    }
    return out;
}

cJSON *record_json(Bytes record, const ListInfo &info) {
    cJSON *out = cJSON_CreateObject();
    for (const Field &field : info.fields) {
        const std::string name(field.name);
        if (field.count == 1) {
            cJSON_AddNumberToObject(out, name.c_str(), field_get(record, field));
            continue;
        }
        cJSON *values = cJSON_AddArrayToObject(out, name.c_str());
        for (std::size_t i = 0; i < field.count; i++) {
            add_to(values, cJSON_CreateNumber(field_get(record, field, i)));
        }
    }
    return out;
}

// What map.glb's nodes a record is shown with
void add_shown(cJSON *record, const MapNames &names, ListId list, std::size_t index) {
    constexpr int kNone = 0xFFFF;
    const int model = cJSON_GetObjectItem(record, "model")->valueint;
    const int collision = cJSON_GetObjectItem(record, "collision")->valueint;
    const bool room = list == ListId::rooms;
    const bool jointed = !room && index < names.object_is_jointed.size() && names.object_is_jointed[index];
    const std::string models = room ? "room_" : jointed ? "jointed_" : "plain_";
    add_text(record, "model_node", model == kNone ? "" : models + std::to_string(model));
    add_text(record, "collision_node",
             collision == kNone ? "" : (room ? "room_collision_" : "object_collision_") + std::to_string(collision));
}

cJSON *names_json(const std::map<int, std::string> &names) {
    cJSON *out = cJSON_CreateObject();
    for (const auto &[number, name] : names) {
        add_text(out, std::to_string(number), name);
    }
    return out;
}

} // namespace

std::vector<std::uint8_t> export_glb(const Models &models) {
    Glb glb;
    for (const Picture &picture : models.pictures) {
        glb.add_picture(picture);
    }
    for (const Model &model : models.models) {
        glb.add_model(model);
    }
    return glb.finish();
}

std::string export_json(const MapFile &map, std::span<const std::uint8_t> file, const MapNames &names) {
    const Json root(cJSON_CreateObject(), cJSON_Delete);
    add_number(root.get(), "format", 1);
    cJSON_AddNumberToObject(root.get(), "map", names.map);
    add_text(root.get(), "title", names.title);
    add_text(root.get(), "made_from", map_fingerprint(file));
    cJSON *all_names = cJSON_AddObjectToObject(root.get(), "names");
    cJSON_AddItemToObject(all_names, "objects", names_json(names.object_kinds));
    cJSON_AddItemToObject(all_names, "object_types", names_json(names.object_types));
    cJSON_AddItemToObject(all_names, "enemies", names_json(names.enemy_kinds));
    cJSON_AddItemToObject(all_names, "items", names_json(names.items));
    cJSON_AddItemToObject(root.get(), "lying_items",
                          cJSON_CreateIntArray(names.lying_items.data(), static_cast<int>(names.lying_items.size())));

    cJSON *lists = cJSON_AddObjectToObject(root.get(), "lists");
    for (std::size_t i = 0; i < kListCount; i++) {
        const auto list = static_cast<ListId>(i);
        const ListInfo &info = list_info(list);
        cJSON *out = cJSON_AddObjectToObject(lists, std::string(info.name).c_str());
        add_number(out, "room", info.room);
        cJSON_AddBoolToObject(out, "grows", info.grows);
        cJSON_AddItemToObject(out, "fields", fields_json(info));
        cJSON *records = cJSON_AddArrayToObject(out, "records");
        for (std::size_t index = 0; index < map.count(list); index++) {
            cJSON *record = add_to(records, record_json(map.record(list, index), info));
            if (list == ListId::rooms || list == ListId::objects) {
                add_shown(record, names, list, index);
            }
        }
    }
    return text_of(root.get());
}

std::vector<int> item_model_kinds(const MapFile &map) {
    constexpr std::size_t kRoomsAt = 0x17C0, kFlagBlock = 0x40, kLinks = 0x200, kKinds = 32;
    const auto head = map.bytes_at(0, 0x50);
    std::vector<int> out;
    if (!head) {
        return out;
    }
    std::size_t at = kRoomsAt + get16(*head, 0x3E) * kFlagBlock + kLinks;
    for (const auto &[list, count_at] : {std::pair{ListId::rooms, 0x3CU}, std::pair{ListId::objects, 0x40U},
                                         std::pair{ListId::enemies, 0x42U}, std::pair{ListId::items, 0x44U}}) {
        at += get16(*head, count_at) * list_info(list).record_size;
    }
    const auto kinds = map.bytes_at(at, kKinds * 2);
    for (std::size_t i = 0; kinds && i < kKinds && get16(*kinds, i * 2) != 0xFFFF; i++) {
        out.push_back(get16(*kinds, i * 2));
    }
    return out;
}

std::string map_fingerprint(std::span<const std::uint8_t> file) {
    Sha256Hasher hasher;
    hasher.add({reinterpret_cast<const char *>(file.data()), file.size()});
    return to_hex(hasher.finish());
}

} // namespace port::map
