#pragma once
#include "Engine/ECS/Registry.hpp"
#include <algorithm>
#include <cmath>
#include <array>

namespace Nova::Rendering {
// Legacy scenes retain their original aspect-ratio setting.
inline TextureMode EffectiveTextureMode(const SpriteRenderer& s) {
    return s.textureMode == TextureMode::Legacy
        ? (s.preserveAspect ? TextureMode::Fit : TextureMode::Stretch) : s.textureMode;
}
inline Rectangle TextureBounds(Rectangle body, const SpriteRenderer& s, Rectangle source) {
    float w=body.width,h=body.height;
    if (EffectiveTextureMode(s)==TextureMode::Fit && source.width>0 && source.height>0) {
        const float scale=std::min(w/source.width,h/source.height);
        w=source.width*scale; h=source.height*scale;
    }
    w*=s.visualScale; h*=s.visualScale;
    return {body.x+(body.width-w)*0.5f+s.visualOffset.x,
            body.y+body.height-h+s.visualOffset.y,w,h};
}
// Produces source rectangles within the selected sheet cell, and visual-only destinations.
// Tile repeats across the width at the object's height, clipping the last tile.
template<class Emit> inline void ForEachTextureQuad(Rectangle visual, Rectangle source,
        TextureMode mode, bool flip, Emit emit) {
    if (visual.width<=0 || visual.height<=0 || source.width<=0 || source.height<=0) return;
    auto emitPart=[&](Rectangle src,Rectangle dst) {
        if(flip) src.width=-src.width;
        emit(src,dst);
    };
    if(mode==TextureMode::Fill) {
        const float ratio=visual.width/visual.height;
        if(source.width/source.height>ratio) {
            float width=source.height*ratio;
            source.x+=(source.width-width)*0.5f; source.width=width;
        } else {
            float height=source.width/ratio;
            source.y+=(source.height-height)*0.5f; source.height=height;
        }
    }
    if(mode!=TextureMode::Tile) { emitPart(source,visual); return; }
    // Bound pathological aspect ratios to at most 2048 quads per sprite.
    const double full=visual.width;
    const double natural=double(visual.height)*source.width/source.height;
    const double tile=std::max(natural,full/2048.0);
    const int count=std::clamp(static_cast<int>(std::ceil(full/tile)),1,2048);
    for(int i=0;i<count;++i) {
        const double start=i*tile;
        const double width=std::min(tile,full-start);
        if(width<=0) break;
        Rectangle src=source;
        src.width=source.width*static_cast<float>(width/tile);
        if(flip) src.x+=source.width-src.width;
        emitPart(src,{visual.x+static_cast<float>(start),visual.y,static_cast<float>(width),visual.height});
    }
}
inline void DrawTextureLayout(Texture2D texture, Rectangle source, Rectangle visual,
                              const SpriteRenderer& s,float angle) {
    const float radians=angle*0.01745329251994329577f;
    const float cs=std::cos(radians),sn=std::sin(radians);
    const float cx=visual.x+visual.width*0.5f,cy=visual.y+visual.height*0.5f;
    ForEachTextureQuad(visual,source,EffectiveTextureMode(s),s.flipWithDirection && s.facingLeft,
        [&](Rectangle src,Rectangle dst) {
            Vector2 pivot{dst.width*0.5f,dst.height*0.5f};
            float dx=dst.x+pivot.x-cx,dy=dst.y+pivot.y-cy;
            dst.x=cx+dx*cs-dy*sn; dst.y=cy+dx*sn+dy*cs;
            DrawTexturePro(texture,src,dst,pivot,angle,s.tint);
        });
}
inline void DrawRepeatingBackground(Texture2D texture,Rectangle source,Rectangle destination,
                                    const SpriteRenderer& s,Camera2D camera,float width,float height){
    // Repeat full selected frame. World-space tile positions are camera-relative;
    // camera bounds account for zoom and rotation.
    float left=1e30f,right=-1e30f,top=1e30f,bottom=-1e30f;
    for(Vector2 corner:std::array<Vector2,4>{{{0,0},{width,0},{0,height},{width,height}}}){
        auto p=GetScreenToWorld2D(corner,camera);left=std::min(left,p.x);right=std::max(right,p.x);top=std::min(top,p.y);bottom=std::max(bottom,p.y);
    }
    float w=std::max(destination.width,(right-left)/64),h=std::max(destination.height,(bottom-top)/64);
    float x=destination.x+(camera.target.x-width/2)*(1-s.parallax);
    float y=destination.y+(camera.target.y-height/2)*(1-s.parallax);
    // Start at or before the visible edge without iterating over old tiles.
    if(s.repeatX)x=left-std::fmod(std::fmod(left-x,w)+w,w);
    if(s.repeatY)y=top-std::fmod(std::fmod(top-y,h)+h,h);
    int nx=s.repeatX?std::clamp(int(std::ceil((right-x)/w)),1,66):1;
    int ny=s.repeatY?std::clamp(int(std::ceil((bottom-y)/h)),1,66):1;
    for(int j=0;j<ny;++j)for(int i=0;i<nx;++i)
        DrawTexturePro(texture,source,{x+i*w,y+j*h,w,h},{0,0},0,s.tint);
}
} // namespace Nova::Rendering
