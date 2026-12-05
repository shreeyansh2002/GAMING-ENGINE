#include "Editor/Modules/AssetAttachment.hpp"
#include "Engine/Scene/Project.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace Nova;
static void Require(bool ok,const char* message) { if(!ok) throw std::runtime_error(message); }
int main() try {
    Registry scene;
    Entity bg=scene.Create("Background",{0,0},{960,540},WHITE); scene.sprites[bg].layer=-100;
    Entity platform=scene.Create("Ground",{0,400},{960,50},WHITE);
    scene.bodies[platform]={BodyType::Static}; scene.colliders[platform]={};
    Entity decor=scene.Create("Decor",{0,400},{960,50},WHITE); scene.sprites[decor].layer=5;
    Entity player=scene.Create("Player",{50,380},{20,40},WHITE); scene.bodies[player]={BodyType::Dynamic};
    auto hit=[&](Vector2 p,Entity selected=0) {return Editor::ResolveTextureTarget(scene,p,selected,[](Entity){return false;});};
    Require(hit({300,420})==platform,"Physical platform should beat decoration");
    Require(hit({55,405},player)==player,"Selected physical object should win ties");
    Require(hit({200,100})==bg,"Background must be targetable");
    Require(hit({1000,100})==0,"Empty space must not select an object");
    Editor::ChooseInitialTextureMode(scene,platform,scene.sprites[platform]);
    Require(scene.sprites[platform].textureMode==TextureMode::Tile,"Wide static platform defaults to tile");
    Editor::ChooseInitialTextureMode(scene,bg,scene.sprites[bg]);
    Require(scene.sprites[bg].textureMode==TextureMode::Stretch,"Background defaults to stretch");
    auto bounds=Rendering::TextureBounds(scene.Bounds(platform),scene.sprites[platform],{0,0,600,108});
    Require(bounds.width==960 && bounds.height==50 && bounds.y==400,"Tile visual covers physical bounds");
    int count=0; double total=0; float end=0;
    Rendering::ForEachTextureQuad(bounds,{10,5,600,108},TextureMode::Tile,false,[&](Rectangle src,Rectangle dst){
        Require(src.x>=10 && src.x+src.width<=610.01f,"Tile source must stay in its sprite cell");
        Require(std::abs(dst.x-end)<0.01f,"Tiles must not have gaps");
        end=dst.x+dst.width; total+=dst.width; ++count;
    });
    Require(count==4 && std::abs(total-960)<0.01,"Tiling covers full width and clips final tile");
    SpriteRenderer s; s.preserveAspect=true;
    auto fit=Rendering::TextureBounds({0,0,100,50},s,{0,0,100,100});
    Require(fit.width==50 && fit.height==50 && fit.x==25,"Old scenes keep fit behavior");
    Rendering::ForEachTextureQuad({0,0,100,50},{0,0,100,100},TextureMode::Fill,false,[&](Rectangle src,Rectangle dst){
        Require(src.width==100 && src.height==50 && src.y==25 && dst.width==100,"Fill must crop, not distort");
    });
    AssetLibrary library("unused");
    auto doc=Serialize(scene,library,BLACK); Registry loaded; Color color{};
    Deserialize(doc,library,loaded,color);
    Require(loaded.sprites.at(platform).textureMode==TextureMode::Tile,"Texture mode saved and loaded");
    for(auto& e:doc["entities"]) if(e.contains("sprite")) e["sprite"].erase("textureMode");
    Deserialize(doc,library,loaded,color);
    Require(loaded.sprites.at(platform).textureMode==TextureMode::Legacy,"Legacy JSON loads without new field");
    Require(loaded.colliders.count(platform) && loaded.bodies.at(platform).type==BodyType::Static,"Physics preserved");
    std::cout<<"Nova2D texture tests passed\n"; return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
