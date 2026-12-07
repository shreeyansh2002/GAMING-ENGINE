#pragma once
// Included by ScriptEngine.cpp inside its implementation namespace, after the existing Bind helpers.
int KeyReleased(lua_State* L){int k=Key(L);lua_pushboolean(L,Context(L).input.released[k]);return 1;}
int MouseReleased(lua_State* L){int k=MouseButton(L);auto& i=Context(L).input;lua_pushboolean(L,i.mouseInView&&i.mouseReleased[k]);return 1;}
int BindAction(lua_State* L){
    const char* action=luaL_checkstring(L,1);const char* name=luaL_checkstring(L,2);int code=-1;
    for(const auto& k:keys)if(std::strcmp(k.name,name)==0)code=k.key;
    if(code<0||std::strlen(action)>64)return luaL_error(L,"invalid action or key");
    auto& actions=Context(L).actions;if(actions.size()>=128&&!actions.count(action))return luaL_error(L,"too many actions");
    actions[action]=code;return 0;
}
int ActionDown(lua_State* L){auto& c=Context(L);auto it=c.actions.find(luaL_checkstring(L,1));lua_pushboolean(L,it!=c.actions.end()&&c.input.down[it->second]);return 1;}
int ActionPressed(lua_State* L){auto& c=Context(L);auto it=c.actions.find(luaL_checkstring(L,1));lua_pushboolean(L,it!=c.actions.end()&&c.input.pressed[it->second]);return 1;}
int ActionReleased(lua_State* L){auto& c=Context(L);auto it=c.actions.find(luaL_checkstring(L,1));lua_pushboolean(L,it!=c.actions.end()&&c.input.released[it->second]);return 1;}
int FindEntity(lua_State* L){const char* name=luaL_checkstring(L,1);for(const auto& [id,n]:Context(L).scene->names)if(n==name){lua_pushinteger(L,id);return 1;}lua_pushnil(L);return 1;}
Entity OtherEntity(lua_State* L){auto n=luaL_checkinteger(L,1);auto& c=Context(L);if(n<=0||n>100000000||!c.scene->Exists(static_cast<Entity>(n)))luaL_error(L,"unknown entity");return static_cast<Entity>(n);}
int OtherPosition(lua_State* L){auto id=OtherEntity(L);auto p=Context(L).scene->transforms.at(id).position;lua_pushnumber(L,p.x);lua_pushnumber(L,p.y);return 2;}
int OtherSetPosition(lua_State* L){auto id=OtherEntity(L);float x=Num(L,2),y=Num(L,3);Context(L).scene->transforms.at(id).position={x,y};return 0;}
int SetHUD(lua_State* L){int slot=static_cast<int>(luaL_checkinteger(L,1));size_t n=0;const char* s=luaL_checklstring(L,2,&n);if(slot<1||slot>4||n>160)return luaL_error(L,"HUD slot 1-4, text up to 160 bytes");(*Context(L).hud)[slot-1].assign(s,n);return 0;}
int AudioPlay(lua_State* L){const char* name=luaL_checkstring(L,1);float volume=lua_isnoneornil(L,2)?1:Num(L,2,1);lua_pushboolean(L,Context(L).audio->Play(name,volume));return 1;}
int AudioMusic(lua_State* L){const char* name=luaL_checkstring(L,1);float volume=lua_isnoneornil(L,2)?1:Num(L,2,1);bool loop=lua_isnoneornil(L,3)||lua_toboolean(L,3);lua_pushboolean(L,Context(L).audio->PlayMusic(name,volume,loop));return 1;}
int AudioStop(lua_State* L){Context(L).audio->StopMusic();return 0;}
void BindReview(lua_State* L,State& s){
    lua_getglobal(L,"input");Bind(L,s,"is_released",KeyReleased);Bind(L,s,"mouse_released",MouseReleased);Bind(L,s,"bind_action",BindAction);Bind(L,s,"is_action_down",ActionDown);Bind(L,s,"is_action_pressed",ActionPressed);Bind(L,s,"is_action_released",ActionReleased);lua_pop(L,1);
    lua_newtable(L);Bind(L,s,"find",FindEntity);Bind(L,s,"get_position",OtherPosition);Bind(L,s,"set_position",OtherSetPosition);lua_setglobal(L,"scene");
    lua_newtable(L);Bind(L,s,"set",SetHUD);lua_setglobal(L,"hud");
    lua_newtable(L);Bind(L,s,"play",AudioPlay);Bind(L,s,"music",AudioMusic);Bind(L,s,"stop_music",AudioStop);lua_setglobal(L,"audio");
}
int InvokeContact(lua_State* L){const char* name=static_cast<const char*>(lua_touserdata(L,1));lua_getglobal(L,name);if(lua_isnil(L,-1))return 0;if(!lua_isfunction(L,-1))return luaL_error(L,"collision callback must be a function");lua_pushvalue(L,2);auto* otherName=static_cast<const std::string*>(lua_touserdata(L,3));lua_pushlstring(L,otherName->data(),otherName->size());lua_call(L,2,0);return 0;}
void ContactCallback(State& s,const char* event,Entity other,const std::string& name){if(!s.running)return;lua_pushcfunction(s.L,InvokeContact);lua_pushlightuserdata(s.L,const_cast<char*>(event));lua_pushinteger(s.L,other);lua_pushlightuserdata(s.L,const_cast<std::string*>(&name));Protected(s,3);}
