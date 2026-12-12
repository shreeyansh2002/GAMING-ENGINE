#pragma once
#include "Engine/Scene/Project.hpp"
namespace Nova {
inline fs::path ExportGame(const fs::path& root,const fs::path& player) {
    auto start=LastScene(root);
    auto dist=root/"Dist";
    if(fs::is_symlink(dist)) throw std::runtime_error("Linked export folder.");
    fs::create_directories(dist);
    auto stamp=std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    auto staging=dist/(".building-"+stamp);
    auto result=dist/("Build-"+stamp);
    if(!fs::create_directory(staging)) throw std::runtime_error("Cannot stage export.");
    try {
        auto game=staging/"Game";
        EnsureFolders(game);
        fs::copy_file(player,staging/player.filename());
        fs::copy_file(player.parent_path()/"Nova2D-Notices.txt",staging/"Nova2D-Notices.txt");
        fs::copy_file(root/"project.json",game/"project.json");
        AssetLibrary assets(root/"Assets"/"Imported");
        Registry scene;
        Color bg{};
        LoadScene(root,start,assets,scene,bg);
        for(auto& name:ListNames(root/"Scenes",false)) {
            LoadScene(root,name,assets,scene,bg);
            fs::copy_file(ScenePath(root,name),ScenePath(game,name));
            for(auto& [id,script]:scene.scripts) {
                if(!script.enabled || script.file.empty()) continue;
                auto path=root/"Scripts"/fs::u8path(script.file);
                if(fs::is_symlink(root/"Scripts") || !fs::is_regular_file(fs::symlink_status(path)))
                    throw std::runtime_error("Missing or linked script: "+script.file);
                fs::copy_file(path,game/"Scripts"/path.filename(),fs::copy_options::skip_existing);
            }
        }
        for(auto& entry:assets.All()) {
            auto& asset=entry.second;
            if(fs::is_symlink(root/"Assets") || fs::is_symlink(asset.path.parent_path()) ||
               !fs::is_regular_file(fs::symlink_status(asset.path)))
                throw std::runtime_error("Missing or linked PNG: "+asset.name);
            fs::copy_file(asset.path,game/"Assets"/"Imported"/asset.path.filename());
        }
        auto audio=root/"Audio";
        if(fs::is_directory(audio) && !fs::is_symlink(audio))
            for(auto& file:fs::directory_iterator(audio))
                if(HasExtension(file.path(),".wav") && fs::is_regular_file(file.symlink_status()))
                    fs::copy_file(file.path(),game/"Audio"/file.path().filename());
        fs::rename(staging,result);
        return result;
    } catch(...) {
        std::error_code ec;
        fs::remove_all(staging,ec);
        throw;
    }
}
}
