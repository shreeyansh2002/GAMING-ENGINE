-- Stickman Rivals / Rooftop. All timing is in fixed 60 Hz ticks.
local min,max,abs,sin,cos,floor=math.min,math.max,math.abs,math.sin,math.cos,math.floor
local ink,navy,white,blue,red,gold=0x15152b,0x272240,0xfff3cf,0x43f4e2,0xff516e,0xffc458
local tick,round,clock,ready,freeze,delay,seed=0,0,0,0,0,0,17
local player,cpu,hit,winner,done,wasRestart
local heldPunch,heldKick,buffer,queued=false,false,0,0
local wins={0,0}
local moves={
    {wind=6,active=4,total=21,reach=107,damage=10,push=13,stun=10},
    {wind=14,active=5,total=38,reach=147,damage=19,push=32,stun=16}
}
local function random(n)
    seed=(seed*48271)%2147483647
    return seed%n
end
local function fighter(px,face,color)
    return {px=px,up=0,dy=0,face=face,color=color,hp=100,stun=0,guard=false,
        move=0,frame=0,step=0,walk=0,hit=false,combo=0,chain=0,think=0,wait=0}
end
local function nextRound()
    buffer,queued=0,0
    round=round+1
    player=fighter(265,1,blue)
    cpu=fighter(695,-1,red)
    ready,clock,delay,freeze=85,60*60,0,0
    winner,hit=nil,nil
end
local function reset()
    wins,round,done,seed={0,0},0,false,17
    nextRound()
end
function on_start() reset() end

local function bot()
    local gap=abs(cpu.px-player.px)
    cpu.wait=max(0,cpu.wait-1)
    cpu.think=cpu.think-1
    if cpu.think<=0 then
        cpu.think=10+random(11)
        cpu.guardPlan=(gap<165 and player.move>0 and random(100)<48)
        cpu.retreat=(gap<125 and random(100)<18)
        cpu.wantJump=(gap>155 and gap<330 and random(100)<12)
    end
    local walk=gap>112 and cpu.face or 0
    if cpu.retreat then walk=-cpu.face end
    local attack=0
    if not cpu.guardPlan and cpu.wait==0 and cpu.stun==0 and cpu.move==0 and gap<141 then
        attack=(gap>102 or random(100)<38) and 2 or 1
        cpu.wait=moves[attack].total+11+random(20)
    end
    local leap=cpu.wantJump
    cpu.wantJump=false
    return walk,leap,attack,cpu.guardPlan
end
local function advance(f,walk,leap,attack,guard)
    f.walk=0
    f.guard=false
    f.chain=max(0,f.chain-1)
    if f.chain==0 then f.combo=0 end
    if f.stun>0 then
        f.stun=f.stun-1
    elseif f.move>0 then
        f.frame=f.frame+1
        if f.frame>=moves[f.move].total then f.move=0 end
    else
        f.guard=guard and f.up==0
        if not f.guard then
            if leap and f.up==0 then f.dy=12.4 end
            if attack>0 then
                f.move,f.frame,f.hit=attack,0,false
            else
                f.walk=walk
                f.step=f.step+walk*.2
            end
        end
    end
    f.up=max(0,f.up+f.dy)
    f.dy=f.up>0 and f.dy-.64 or 0
    f.px=max(54,min(906,f.px+f.walk*(f==cpu and 3.65 or 4.85)))
end
local function connect(a,b)
    local m=moves[a.move]
    if not m or a.hit or a.frame<m.wind or a.frame>=m.wind+m.active then return end
    if abs(a.up-b.up)>67 or abs(a.px-b.px)>m.reach then return end
    a.hit=true
    local guarded=b.guard
    b.hp=max(0,b.hp-(guarded and 2 or m.damage))
    b.px=max(54,min(906,b.px+a.face*(guarded and 6 or m.push)))
    if not guarded then
        b.stun,b.move,b.combo=m.stun,0,0
        a.combo,a.chain=a.combo+1,52
    end
    hit={px=b.px-a.face*18,py=333-b.up,life=13,color=guarded and blue or white}
    freeze=guarded and 2 or 4
    play_sound(guarded and "guard.wav" or "strike.wav",.65)
end
local function update()
    tick=tick+1
    if restart and not wasRestart then reset() end
    wasRestart=restart
    -- Buffer a tap through the last few ticks of recovery. Holding won't auto-attack.
    if (punch and not heldPunch) or (kick and not heldKick) then
        buffer,queued=9,kick and 2 or 1
    end
    heldPunch,heldKick=punch,kick
    buffer=max(0,buffer-1)
    if freeze>0 then freeze=freeze-1 return end
    if hit then hit.life=hit.life-1 if hit.life<=0 then hit=nil end end
    if delay>0 then
        delay=delay-1
        if delay==0 and not done then nextRound() end
        return
    end
    if done then return end
    if ready>0 then
        ready=ready-1
        if ready==0 then play_sound("bell.wav",.4) end
        return
    end
    clock=clock-1
    local attack=buffer>0 and queued or 0
    if player.move==0 and player.stun==0 and not block then buffer=0 end
    advance(player,direction,jump,attack,block)
    advance(cpu,bot())
    if player.up<80 and cpu.up<80 then
        local gap=(cpu.px-player.px)*player.face
        if gap>=0 and gap<59 then
            local middle=min(876,max(84,(player.px+cpu.px)/2))
            player.px=middle-30*player.face
            cpu.px=middle+30*player.face
        end
    end
    player.face=player.px<=cpu.px and 1 or -1
    cpu.face=-player.face
    connect(player,cpu)
    connect(cpu,player)
    if clock<=0 or player.hp==0 or cpu.hp==0 then
        winner=player.hp==cpu.hp and 0 or (player.hp>cpu.hp and 1 or 2)
        if winner>0 then wins[winner]=wins[winner]+1 end
        done=wins[1]==2 or wins[2]==2
        delay=122
        play_sound("finish.wav",.45)
    end
end
function on_update()
    update()
    -- Expose the two scores to headless scene snapshots.
    x,y=wins[1],wins[2]
end

local function city()
    gradient(0,0,960,345,0x453574,0xff9376)
    disc(480,243,125,0xffb978)
    disc(480,243,111,0xffdf98)
    for i=0,5 do rect(360,234+i*14,240,2+i,0xffb978) end
    for i=1,22 do
        local px=(i*167+tick*.14)%1110-150
        local py=92+(i*43)%129
        line(px,py,px+32+(i*19)%122,py,2+i%3,0xe88a93)
    end
    for i=0,2 do
        local px=570+i*24+sin(tick*.012)*18
        local py=172-i*9+sin(tick*.035+i)*4
        line(px-6,py-2,px,py+1,2,navy)
        line(px,py+1,px+5,py-3,2,navy)
    end
    for layer=1,2 do
        local c=layer==1 and 0x93537c or 0x694474
        for i=0,23 do
            local px=i*44-12*layer
            local py=242+layer*38-(i*37+layer*11)%79+floor(52*sin(i*.15))
            rect(px,py,43,400-py,c)
            rect(px+7,py-10,18,11,c)
            if i%3==0 then line(px+22,py,px+22,py-41,3,c) end
            for j=0,3 do
                rect(px+6+j*8,py+11,4,6,(i+j)%3==0 and gold or 0xbb6b86)
            end
        end
    end
    -- Rooftop air handlers, beacon masts and safety rails.
    gradient(0,338,960,90,0x715079,0xb46782)
    for i=0,16 do
        rect(i*60,321,5,97,navy)
        rect(i*60,320,5,4,gold)
    end
    for i=0,2 do rect(0,324+i*24,960,4,navy) end
    for _,px in ipairs({64,896}) do
        rect(px-28,240,56,177,navy)
        rect(px-18,193,36,49,ink)
        rect(px-3,113,6,82,ink)
        disc(px,113,5,red)
        for i=0,5 do rect(px-18,254+i*21,36,5,0xeb7986) end
        for i=0,3 do rect(px-12,199+i*10,24,5,gold) end
    end
    gradient(0,416,960,124,0x514268,ink)
    rect(0,415,960,4,0xffcf99)
    for i=-10,10 do line(480+i*55,421,480+i*83,493,2,0x292340) end
    for _,py in ipairs({431,451,481}) do rect(0,py,960,2,0x292340) end
    for i=0,14 do line(420+i*8,443,425+i*8,437,3,0x936380) end
end

local function drawFighter(f)
    local d,c=f.face,f.color
    local px,py=f.px,419-f.up
    local shadow=46-f.up*.14
    line(px-shadow,423,px+shadow,423,10,ink)
    local function limb(x1,y1,x2,y2,w,col)
        local ax,ay,bx,by=px+x1*d,py+y1,px+x2*d,py+y2
        line(ax,ay,bx,by,w,col)
        disc(ax,ay,w/2,col)
        disc(bx,by,w/2,col)
    end
    local function joint(ax,ay,bx,by,cx,cy,w,col)
        limb(ax,ay,bx,by,w,col)
        limb(bx,by,cx,cy,w,col)
    end
    if f.hp==0 then
        joint(-43,-14,2,-15,50,-8,17,ink)
        limb(-20,-10,-44,-5,11,ink)
        disc(px-56*d,py-15,17,ink)
        limb(-66,-21,-45,-20,5,c)
        return
    end
    local m=moves[f.move]
    local ext,wind=0,0
    if m then
        wind=sin(math.pi*min(1,f.frame/m.wind))
        ext=max(0,min(1,(f.frame-m.wind+5)/5,(m.wind+m.active+10-f.frame)/10))
    end
    local jab=f.move==1 and ext or 0
    local boot=f.move==2 and ext or 0
    local wave=sin(f.step)*abs(f.walk)
    local bob=sin(tick*.105+f.px*.01)*2+abs(wave)*4
    local high=f.up>0
    local hurt=f.stun>0
    local gx=f.guard and 1 or 0
    local sx=6+15*jab-19*boot-8*wind-(hurt and 23 or 0)
    local sy=-91+bob+10*gx+wind*6
    local hip=-51+bob
    local back=-35+wave*27
    local front=34-wave*27
    local lift=high and 28 or 0
    local rear=high and 21 or max(0,wave)*15
    local fy=-6-lift-boot*(78-lift)-max(0,-wave)*13
    local fx=front+boot*(119-front)
    local body=hurt and freeze>0 and white or ink
    -- Far limbs, spine, leading knee, wrapped hands and a trailing headband.
    joint(0,hip,-23+wave*9,-32-rear,back,-6-rear,15,navy)
    limb(back,-6-rear,back+10,-6-rear,11,navy)
    joint(sx,sy,27+13*jab,-73+gx*-14,38+65*jab-14*gx,-99+6*jab-12*gx,12,navy)
    limb(34+62*jab-14*gx,-95+6*jab-12*gx,40+65*jab-14*gx,-101+6*jab-12*gx,14,c)
    limb(0,hip,sx,sy,20,body)
    joint(1,hip,30+35*boot,-40-41*boot-lift,fx,fy,16,body)
    limb(fx,fy,fx+11-boot*6,fy-9*boot,12,body)
    limb(fx-3,fy-6,fx+4,fy-6,5,c)
    local hx,hy=sx+4,sy-26
    limb(sx,sy,hx,hy,11,body)
    local tail=sin(tick*.2)*5
    joint(hx-10,hy-6,hx-37,hy-10+tail,hx-61,hy+tail*1.6,5,c)
    limb(hx-14,hy-4,hx-36,hy+6-tail,4,c)
    disc(px+hx*d,py+hy,20,body)
    limb(hx-17,hy-6,hx+17,hy-6,5,c)
    limb(hx+6,hy+1,hx+15,hy-1,3,white)
    local fist=19+10*gx-27*jab-(hurt and 31 or 0)
    joint(sx,sy,-9+25*gx-14*jab,sy+26,fist,sy-6-14*gx+25*jab,13,body)
    limb(fist-5,sy-1-14*gx+25*jab,fist,sy-6-14*gx+25*jab,16,c)
    if f.guard then
        for i=-3,3 do
            limb(49-abs(i)*4,-82+i*10,49-abs(i+1)*4,-72+i*10,3,c)
        end
    end
    if f.combo>=2 then label(px,py-167,f.combo.." HIT",21,white,true) end
end
local function hud(f,i,name)
    local left=i==1
    local px=left and 42 or 548
    rect(px-4,39,378,28,ink)
    rect(px,43,370,20,0x553556)
    local width=floor(f.hp*3.7)
    local start=left and px or px+370-width
    rect(start,43,width,20,f.color)
    rect(start,43,width,3,white)
    for j=1,9 do rect(px+j*37,43,2,20,ink) end
    label(px,13,name,21,white)
    label(px+346,14,f.hp,18,white,true)
    for j=1,2 do disc(px+(left and 374-j*20 or j*20-4),79,6,wins[i]>=j and gold or ink) end
end
function on_draw()
    if not player then return end
    city()
    drawFighter(cpu)
    drawFighter(player)
    if hit then
        for i=1,11 do
            local angle=i*math.pi*2/11
            local r=13+(13-hit.life)*3
            local l=r+hit.life*(i%3+1)
            line(hit.px+cos(angle)*r,hit.py+sin(angle)*r,hit.px+cos(angle)*l,hit.py+sin(angle)*l,3,hit.color)
        end
    end
    hud(player,1,"01   /   TIDE")
    hud(cpu,2,"CPU   /   EMBER")
    rect(434,0,92,79,ink)
    label(480,10,math.ceil(clock/60),39,white,true)
    label(480,55,"ROUND "..round,13,gold,true)
    rect(0,487,960,53,ink)
    local hints={{"A D","MOVE",38},{"SPACE","JUMP",175},{"J","JAB",365},{"K","KICK",486},{"L","GUARD",614},{"R","RESTART",774}}
    for _,v in ipairs(hints) do
        local w=#v[1]*11+18
        rect(v[3],501,w,25,navy)
        label(v[3]+w/2,506,v[1],15,blue,true)
        label(v[3]+w+9,506,v[2],15,white)
    end
    if winner or ready>0 then
        local main,sub
        if winner then
            main=winner==0 and "DRAW" or winner==1 and "TIDE WINS" or "EMBER WINS"
            sub=done and "MATCH OVER    /    R TO REMATCH" or "NEXT ROUND"
        else
            main=ready>24 and "STICKMAN RIVALS" or "FIGHT"
            sub="ROOFTOP    /    FIRST TO TWO"
        end
        rect(255,149,450,91,ink)
        rect(255,149,6,91,blue)
        rect(699,149,6,91,red)
        label(480,163,main,40,white,true)
        label(480,211,sub,16,gold,true)
    end
end
