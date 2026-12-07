#pragma once
#include "raylib.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <string>
namespace Nova {
class AudioSystem {
    struct Cached { Sound sound{}; bool suspended=false; };
    std::map<std::string,Cached> sounds;
    std::filesystem::path root;
    Music music{}; std::string musicFile;
    bool deviceOwned=false, musicLoaded=false, musicSuspended=false, paused=false;
    bool Ready(){
        if(IsAudioDeviceReady())return true;
        InitAudioDevice();deviceOwned=IsAudioDeviceReady();return deviceOwned;
    }
    std::string File(const std::string& name){
        namespace fs=std::filesystem;
        if(name.empty()||name.size()>128)return {};
        for(unsigned char c:name)if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'||c==' '))return {};
        try{auto dir=fs::canonical(root/"Audio");auto p=fs::canonical(dir/fs::u8path(name));
            if(p.parent_path()!=dir||!fs::is_regular_file(p))return {};
            auto ext=p.extension().string();std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return char(std::tolower(c));});
            if(ext!=".wav"&&ext!=".ogg"&&ext!=".mp3")return {};
            return p.u8string();}catch(...){return {};}
    }
public:
    AudioSystem()=default; AudioSystem(const AudioSystem&)=delete; AudioSystem& operator=(const AudioSystem&)=delete;
    ~AudioSystem(){Clear();}
    void SetProject(const std::filesystem::path& project){Clear();root=project;}
    bool Play(const std::string& name,float volume){
        if(paused)return false;
        auto it=sounds.find(name);if(it==sounds.end()){
            auto path=File(name);if(path.empty()||!Ready()||sounds.size()>=128)return false;
            auto sound=LoadSound(path.c_str());if(!IsSoundValid(sound))return false;
            it=sounds.emplace(name,Cached{sound,false}).first;
        }
        SetSoundVolume(it->second.sound,std::clamp(volume,0.0f,1.0f));PlaySound(it->second.sound);return true;
    }
    bool PlayMusic(const std::string& name,float volume,bool loop){
        if(paused)return false;
        if(!musicLoaded||musicFile!=name){
            auto path=File(name);if(path.empty()||!Ready())return false;
            auto next=LoadMusicStream(path.c_str());if(!IsMusicValid(next))return false;
            StopMusic();music=next;musicLoaded=true;musicFile=name;
        }
        music.looping=loop;SetMusicVolume(music,std::clamp(volume,0.0f,1.0f));PlayMusicStream(music);return true;
    }
    void StopMusic(){if(musicLoaded){StopMusicStream(music);UnloadMusicStream(music);}music={};musicLoaded=false;musicSuspended=false;musicFile.clear();}
    void Update(bool pause){
        if(pause!=paused){
            for(auto& [key,s]:sounds){if(pause){s.suspended=IsSoundPlaying(s.sound);if(s.suspended)PauseSound(s.sound);}else if(s.suspended){ResumeSound(s.sound);s.suspended=false;}}
            if(musicLoaded){if(pause){musicSuspended=IsMusicStreamPlaying(music);if(musicSuspended)PauseMusicStream(music);}else if(musicSuspended){ResumeMusicStream(music);musicSuspended=false;}}
            paused=pause;
        }
        if(musicLoaded&&!paused)UpdateMusicStream(music);
    }
    void Clear(){StopMusic();for(auto& [name,s]:sounds){StopSound(s.sound);UnloadSound(s.sound);}sounds.clear();paused=false;if(deviceOwned){CloseAudioDevice();deviceOwned=false;}}
};
}
