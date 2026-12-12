#pragma once
#include "Engine/Resources/AssetLibrary.hpp"

namespace Nova {
// Short, project-local sound effects. An unopened mixer is silent in headless mode.
class Audio {
    struct Clip {
        Sound sound{};
        bool paused=false;
        ~Clip(){ if(IsSoundValid(sound)) UnloadSound(sound); }
    };
    std::map<std::string,Clip> clips;
    bool opened=false;
public:
    Audio()=default;
    Audio(const Audio&)=delete;
    Audio& operator=(const Audio&)=delete;
    ~Audio(){ Stop(); }
    void Stop() {
        clips.clear();
        if(opened) CloseAudioDevice();
        opened=false;
    }
    void Pause(bool pause) {
        for(auto& entry:clips) {
            auto& c=entry.second;
            if(pause && IsSoundPlaying(c.sound)) { PauseSound(c.sound); c.paused=true; }
            if(!pause && c.paused) { ResumeSound(c.sound); c.paused=false; }
        }
    }
    void Start(const fs::path& root,std::string& status);
    void Play(const std::string& name,float volume) {
        auto it=clips.find(name);
        if(it==clips.end()) return;
        SetSoundVolume(it->second.sound,volume);
        PlaySound(it->second.sound);
    }
};
}
