#pragma once
#include "raylib.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <fstream>
#include <vector>
#include <cstring>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace Nova {
namespace fs = std::filesystem;
inline bool HasExtension(const fs::path& p, const char* ext) {
    auto value=p.extension().u8string();
    std::transform(value.begin(),value.end(),value.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    return value==ext;
}
struct ImageAsset {
    fs::path path;
    std::string name;
    Texture2D texture{};
    fs::file_time_type modified{};
    void Release() {
        if (texture.id && IsWindowReady()) UnloadTexture(texture);
        texture={};
    }
    ~ImageAsset() { Release(); }
    ImageAsset()=default;
    ImageAsset(const ImageAsset&)=delete;
    ImageAsset& operator=(const ImageAsset&)=delete;
};
class AssetLibrary {
    int nextId = 1;
    fs::path folder;
    std::map<int, ImageAsset> images;
    std::map<std::string,int> byName;
    static bool PNG(const fs::path& path) { return HasExtension(path,".png"); }
    static bool Allowed(const fs::path& path) {
        std::error_code ec;
        return PNG(path) && fs::is_regular_file(fs::symlink_status(path,ec)) &&
            fs::file_size(path,ec)<=64*1024*1024 && !ec;
    }
    int Load(const fs::path& path, std::string& status) {
        const auto name=path.filename().u8string();
        status="Cannot load PNG (invalid or too large): "+name;
        if (!Allowed(path)) return 0;
        std::error_code ec;
        auto modified=fs::last_write_time(path,ec);
        if (ec) return 0;
        int id=FindByName(name);
        if (Get(id) && images.at(id).modified==modified) {status="Ready"; return id;}
        std::ifstream file(path,std::ios::binary|std::ios::ate);
        auto size=file.tellg();
        if (size<33 || size>64*1024*1024) return 0;
        std::vector<unsigned char> bytes(static_cast<size_t>(size));
        file.seekg(0);
        if (!file.read(reinterpret_cast<char*>(bytes.data()),size) ||
            std::memcmp(bytes.data(),"\x89PNG\r\n\x1a\n\0\0\0\rIHDR",16)) return 0;
        auto dimension=[&](int i) {
            unsigned n=0;
            for(int j=0;j<4;++j) n=n*256+bytes[i+j];
            return n;
        };
        unsigned w=dimension(16), h=dimension(20);
        if (!w || !h || w>8192 || h>8192 || w*h>16777216 || !IsWindowReady()) return 0;
        if (!id) id=Reference(name);
        auto& asset=images.at(id);
        Image img=LoadImageFromMemory(".png",bytes.data(),static_cast<int>(bytes.size()));
        if (!img.data) return 0;
        Texture2D tex=LoadTextureFromImage(img);
        UnloadImage(img);
        if (!tex.id || tex.width<1 || tex.height<1) {
            if (tex.id) UnloadTexture(tex);
            return 0;
        }
        asset.Release();
        asset.texture=tex;
        asset.modified=modified;
        SetTextureFilter(tex,TEXTURE_FILTER_POINT);
        status="Loaded "+name;
        return id;
    }
public:
    explicit AssetLibrary(fs::path directory) : folder(std::move(directory)) {}
    AssetLibrary(const AssetLibrary&) = delete;
    AssetLibrary& operator=(const AssetLibrary&) = delete;
    AssetLibrary(AssetLibrary&&)=default;
    AssetLibrary& operator=(AssetLibrary&&)=default;
    const auto& All() const { return images; }
    const ImageAsset* Get(int id) const {
        auto it=images.find(id);
        return it!=images.end() && it->second.texture.id ? &it->second : nullptr;
    }
    int FindByName(const std::string& name) const {
        auto it=byName.find(name);
        return it==byName.end()?0:it->second;
    }
    int Reference(const std::string& name) {
        if (name.empty()) return 0;
        if (int id=FindByName(name)) return id;
        if (name.size()>1024 || name.find_first_of("/\\:")!=std::string::npos ||
            name.find(char(0))!=std::string::npos || !PNG(fs::u8path(name)))
            throw std::runtime_error("Invalid PNG reference.");
        int id=nextId++;
        auto& asset=images[id];
        asset.path=folder/fs::u8path(name);
        asset.name=name;
        byName.emplace(name,id);
        return id;
    }
    // Refresh only after submission so queued UI texture handles remain valid.
    void Scan(std::string& status) {
        try {
            if (fs::is_symlink(folder) || fs::is_symlink(folder.parent_path()))
                throw std::runtime_error("Linked asset folders are not supported.");
            fs::create_directories(folder);
            int failed=0;
            for (auto& entry:images)
                if (!Allowed(entry.second.path)) entry.second.Release();
            for (const auto& entry:fs::directory_iterator(folder))
                if (PNG(entry.path()) && !Load(entry.path(),status)) ++failed;
            status=failed ? std::to_string(failed)+" PNG(s) failed to load." : "Assets refreshed.";
        } catch(const std::exception& ex) { status=ex.what(); }
    }
    int Import(const fs::path& source, std::string& status) {
        std::error_code ec;
        if (!Allowed(source) || fs::is_symlink(folder,ec) || fs::is_symlink(folder.parent_path(),ec)) {
            status = "Import supports PNG images and PNG sprite sheets."; return 0;
        }
        fs::create_directories(folder, ec);
        if (ec) { status = "Cannot create asset folder: " + ec.message(); return 0; }
        for (const auto& [id, asset] : images) {
            ec.clear();
            if (asset.texture.id && fs::equivalent(asset.path, source, ec) && !ec) return id;
        }
        // Copy into the project; never modify the original file or overwrite another asset.
        fs::path destination = folder / source.filename();
        ec.clear();
        bool exists=fs::exists(destination, ec);
        if(ec) {status=ec.message();return 0;}
        if (exists) {
            ec.clear();
            if (fs::equivalent(destination, source, ec) && !ec) return Load(destination, status);
            for (int suffix = 2; ; ++suffix) {
                destination = folder / fs::u8path(source.stem().u8string() + "_" + std::to_string(suffix) + ".png");
                ec.clear();
                if (suffix>10000) {status="Too many duplicate names."; return 0;}
                if (!fs::exists(destination, ec) && !ec) break;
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
        // Undo history may still reference the ID. Preserve the filename.
        if (it != images.end()) it->second.Release();
    }
};
}
