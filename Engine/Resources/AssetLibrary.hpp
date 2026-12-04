#pragma once
#include "raylib.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <string>
#include <system_error>
#include <utility>

namespace Nova {
namespace fs = std::filesystem;
struct ImageAsset { fs::path path; std::string name; Texture2D texture{}; };
class AssetLibrary {
    int nextId = 1;
    fs::path folder;
    std::map<int, ImageAsset> images;
    static bool PNG(const fs::path& path) {
        std::string ext = path.extension().u8string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c){return static_cast<char>(std::tolower(c));});
        return ext == ".png";
    }
    int Load(const fs::path& path, std::string& status) {
        std::error_code ec;
        for (const auto& [id, asset] : images) {
            ec.clear();
            if (fs::equivalent(asset.path, path, ec) && !ec) return id;
        }
        Texture2D tex = LoadTexture(path.u8string().c_str());
        if (!tex.id || tex.width < 1 || tex.height < 1) {
            status = "Could not load PNG: " + path.filename().u8string();
            return 0;
        }
        SetTextureFilter(tex, TEXTURE_FILTER_POINT);
        int id = nextId++;
        images.emplace(id, ImageAsset{path, path.filename().u8string(), tex});
        status = "Imported " + path.filename().u8string();
        return id;
    }
public:
    explicit AssetLibrary(fs::path directory) : folder(std::move(directory)) {}
    AssetLibrary(const AssetLibrary&) = delete;
    AssetLibrary& operator=(const AssetLibrary&) = delete;
    const std::map<int, ImageAsset>& All() const { return images; }
    const ImageAsset* Get(int id) const {
        auto it = images.find(id);
        return it == images.end() ? nullptr : &it->second;
    }
    void Reset(fs::path directory, std::string& status) {
        Clear(); nextId=1; folder=std::move(directory); Scan(status);
    }
    int FindByName(const std::string& name) const {
        if (name.empty()) return 0;
        for (const auto& [id,a]:images) if(a.name==name) return id;
        return 0;
    }
    void Scan(std::string& status) {
        std::error_code ec;
        fs::create_directories(folder, ec);
        if (ec) { status = "Cannot create asset folder: " + ec.message(); return; }
        fs::directory_iterator it(folder, ec), end;
        while (!ec && it != end) {
            std::error_code entryError;
            if (it->is_regular_file(entryError) && !entryError && PNG(it->path())) Load(it->path(), status);
            it.increment(ec);
        }
        if (ec) status = "Asset scan error: " + ec.message();
    }
    int Import(const fs::path& source, std::string& status) {
        std::error_code ec;
        if (!PNG(source) || !fs::is_regular_file(source, ec) || ec) {
            status = "Import supports PNG images and PNG sprite sheets."; return 0;
        }
        fs::create_directories(folder, ec);
        if (ec) { status = "Cannot create asset folder: " + ec.message(); return 0; }
        for (const auto& [id, asset] : images) {
            ec.clear();
            if (fs::equivalent(asset.path, source, ec) && !ec) return id;
        }
        // Copy into the project; never modify the original file or overwrite another asset.
        fs::path destination = folder / source.filename();
        ec.clear();
        if (fs::exists(destination, ec)) {
            ec.clear();
            if (fs::equivalent(destination, source, ec) && !ec) return Load(destination, status);
            for (int suffix = 2; ; ++suffix) {
                destination = folder / fs::u8path(source.stem().u8string() + "_" + std::to_string(suffix) + ".png");
                ec.clear();
                if (!fs::exists(destination, ec)) break;
                if (ec) { status = "Cannot inspect asset folder."; return 0; }
            }
        }
        ec.clear();
        if (!fs::copy_file(source, destination, fs::copy_options::none, ec) || ec) {
            status = "Could not copy PNG: " + ec.message(); return 0;
        }
        int id = Load(destination, status);
        if (!id) { ec.clear(); fs::remove(destination, ec); }
        return id;
    }
    // Only called after a safe file move and after the graphics frame is submitted.
    void ForgetImportedTexture(int id) {
        auto it = images.find(id);
        if (it != images.end()) { UnloadTexture(it->second.texture); images.erase(it); }
    }
    void Clear() {
        for (const auto& [id, a] : images) UnloadTexture(a.texture);
        images.clear();
    }
};
}
