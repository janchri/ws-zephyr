-- Name: Hex
-- An overconfident tiny desk wizard whose giant hat and spells constantly backfire.
local moves={
  {"strut",28,"Behold, magic!"},
  {"frog",54,"Abracadabra!!"},
  {"levitate",46,"Wingardium... whoa!"},
  {"portal",50,"Summoning a dragon!"},
  {"storm",44,"Let there be sun!"},
  {"hatdrop",40,"Who turned off the light?!"},
  {"firework",42,"Wait... it worked!!"},
  {"orb",36,"Pondering the orb..."},
  {"bow",30,"No applause needed."},
  {"snooze",36,"Mana depleted... zzz"},
}
local sin,cos,abs,pi=math.sin,math.cos,math.abs,math.pi
local function round(n) return math.floor(n+0.5) end
local function clamp(n,a,b) return math.max(a,math.min(b,n)) end

local visit,frame,age=1,0,0
local action,duration,caption=table.unpack(moves[1])
local calm,pinned,pinText,moodAlt=false,nil,nil,0
local moodMap={
  cheer={{"firework",42,"Wait... it worked!!"},{"bow",30,"No applause needed."}},
  rain={{"storm",44,"Wrong spell! *ZAP*"},{"orb",36,"Checking the forecast..."}},
  hurry={{"hatdrop",38,"Who turned off the light?!"},{"strut",28,"Hurry, magic!"}},
  alert={{"levitate",44,"Wingardium... whoa!"},{"firework",36,"Heads up!!"}},
  sleep={{"snooze",40,"Mana depleted... zzz"}},
}
local embedSkip={portal=true,frog=true}
local ambKeep={strut=true,orb=true,bow=true,levitate=true,firework=true}
local x,target,vx,yaw=46,64,0,1
local lift,stride,hatLag=0,0,0
local STAR={"010","111","010"}
local BANG={"11","11","11","00","11"}
local QMARK={"1110","0011","0110","0000","0100"}
local ZZZ={"1111","0010","0100","1111"}

local function choose(name,frames,label,dest)
  action,duration,caption,age=name,frames,label,0
  target=dest or x
end

local function pickMood(m)
  local list=moodMap[m]
  moodAlt=moodAlt+1
  return list[(moodAlt-1)%#list+1]
end

local function set_mood(m,text)
  if m=="calm" then calm=true; pinned=nil; pinText=text; choose("orb",140,text or "Pondering...",50)
  elseif m=="lively" then calm=false; pinned=nil; pinText=nil; age=duration
  elseif m=="idle" or not m then calm=false; pinned=nil; pinText=nil; age=duration
  elseif moodMap[m] then
    pinned=m; pinText=text
    local mm=pickMood(m)
    choose(mm[1],mm[2],text or mm[3],mm[1]=="hatdrop" and 64 or 50)
  else
    for _,mv in ipairs(moves) do if mv[1]==m then calm=false; pinned=nil; pinText=text; choose(m,80,text or mv[3],x); return end end
  end
end

local function update(e,ctx)
  if e~="tick" then return end
  ctx=ctx or {}
  frame,age=frame+1,age+1
  if age>=duration then
    if pinned and moodMap[pinned] then
      local mm=pickMood(pinned)
      local dest=ctx.focus_x and clamp(ctx.focus_x,20,64) or (mm[1]=="hatdrop" and 64 or 50)
      choose(mm[1],mm[2],pinText or mm[3],dest)
    elseif calm and action~="orb" then
      choose("orb",140,"Pondering...",ctx.focus_x and clamp(ctx.focus_x,20,64) or 50)
    else
      local m
      for _=1,#moves do
        visit=visit%#moves+1
        m=moves[visit]
        if (not ctx.ambient or ambKeep[m[1]]) and (not ctx.embedded or not embedSkip[m[1]]) then break end
      end
      local dest=ctx.focus_x and clamp(ctx.focus_x,20,64) or x
      if not ctx.focus_x then
        if m[1]=="strut" then dest=x<48 and 64 or 30
        elseif m[1]=="portal" then dest=34
        elseif m[1]=="frog" or m[1]=="levitate" or m[1]=="storm"
          or m[1]=="firework" or m[1]=="orb" or m[1]=="bow" or m[1]=="snooze" then dest=50
        elseif m[1]=="hatdrop" then dest=64 end
      end
      choose(m[1],m[2],m[3],dest)
    end
  end
  if ctx.focus_x and action~="hatdrop" then
    target=clamp(ctx.focus_x,20,64)
  end

  -- Story beats & dynamic captions
  if action=="frog" then
    if age==18 then caption="*POOF* ...Ribbit?!"
    elseif age==47 then caption="*POOF* Nobody saw that." end
  elseif action=="levitate" then
    if age==15 then caption="Wait, how do I stop?!" end
  elseif action=="portal" then
    if age==25 then caption="...an old boot?!" end
  elseif action=="storm" then
    if age==16 then caption="Wrong spell! *ZAP*" end
  elseif action=="hatdrop" then
    if age==14 then target=34
    elseif age==28 then target=56 end
  end

  local delta=target-x
  local spd=action=="hatdrop" and 1.4 or 1.15
  local wantVx=clamp(delta*0.2,-spd,spd)
  if action=="frog" and age>=20 and age<46 then
    wantVx=0
  end
  vx=vx+(wantVx-vx)*0.28
  x=clamp(x+vx,18,64)
  stride=stride+abs(vx)*0.6

  local face=abs(delta)>1.5 and (delta>0 and 1 or -1) or yaw
  if ctx.focus_x and abs(ctx.focus_x-x)>6 and action~="snooze" then face=ctx.focus_x>x and 1 or -1
  elseif action=="portal" or action=="orb" then face=1
  elseif action=="frog" or action=="levitate" or action=="storm"
    or action=="firework" or action=="bow" or action=="snooze" then face=0 end
  yaw=yaw+(face-yaw)*0.26

  local wantLift=0
  if action=="levitate" then
    wantLift=age<40 and (9+2*sin(age*0.3)) or 0
  elseif action=="frog" and age>=24 and age<44 then
    local hop=(age-24)%10
    wantLift=hop<5 and 6*sin(hop*pi/5) or 0
  elseif action=="firework" and age>=24 and age<38 then
    wantLift=3*abs(sin(frame*0.5))
  end
  lift=lift+(wantLift-lift)*0.34

  local wantLag=-vx*3+sin(frame*0.22)*1.5
  hatLag=hatLag+(wantLag-hatLag)*0.25
end

local function draw_into(grid,opts)
  opts=opts or {}
  local rows=#grid
  local cols=opts.cols or #grid[1]
  local ground=opts.ground or (rows-6)

  local function span(y,a,b,ink)
    y,a,b=round(y),math.max(1,round(a)),math.min(cols,round(b))
    if grid[y] and a<=b then
      grid[y]=grid[y]:sub(1,a-1)..string.rep(ink or "1",b-a+1)..grid[y]:sub(b+1)
    end
  end
  local function rect(x1,y1,x2,y2,ink)
    for y=round(y1),round(y2) do span(y,x1,x2,ink) end
  end
  local function oval(cx,cy,rx,ry,ink)
    if rx<0.4 or ry<0.4 then return end
    for y=math.ceil(cy-ry),math.floor(cy+ry) do
      local dx=rx*math.sqrt(math.max(0,1-((y-cy)/ry)^2))
      span(y,cx-dx,cx+dx,ink)
    end
  end
  local function tri(ax,ay,bx,by,cx,cy,ink)
    if ay>by then ax,bx,ay,by=bx,ax,by,ay end
    if by>cy then bx,cx,by,cy=cx,bx,cy,by end
    if ay>by then ax,bx,ay,by=bx,ax,by,ay end
    for y=math.ceil(ay),math.floor(cy) do
      local a=ax+(cx-ax)*(y-ay)/math.max(0.01,cy-ay)
      local b=y<by and ax+(bx-ax)*(y-ay)/math.max(0.01,by-ay)
        or bx+(cx-bx)*(y-by)/math.max(0.01,cy-by)
      span(y,math.min(a,b),math.max(a,b),ink)
    end
  end
  local function seg(x1,y1,x2,y2,w,ink)
    local n=math.max(abs(x2-x1),abs(y2-y1),1)
    for i=0,n do
      local u=i/n
      local px,py=x1+(x2-x1)*u,y1+(y2-y1)*u
      span(py,px-w,px+w,ink)
    end
  end
  local function stamp(px,py,shape)
    px,py=round(px),round(py)
    for i,line in ipairs(shape) do
      local y=py+i-1
      if y>=1 and y<=rows then
        for j=1,#line do
          if line:sub(j,j)=="1" then span(y,px+j-1,px+j-1) end
        end
      end
    end
  end

  local function drawHat(hx,hy,lag,flip)
    -- Giant iconic floppy wizard hat with crisp white band!
    local s=flip and -1 or 1
    -- Wide curved brim
    oval(hx,hy,12.5,2.6)
    -- Tall conical crown + floppy bent tip
    local midX=hx+lag*0.45
    local midY=hy-s*11
    local tipX=midX+lag*0.85+(lag>=0 and 5.5 or -5.5)
    local tipY=midY-s*4.5
    tri(hx-7.2,hy-s*1,hx+7.2,hy-s*1,midX,midY)
    tri(midX-2.8,midY+s*3,midX+2.8,midY+s*3,tipX,tipY)
    -- Crisp white hatband + buckle notch
    span(hy-s*2.2,hx-6.8,hx+6.8,"0")
    span(hy-s*2.2,hx-0.8,hx+0.8)
    -- Tiny white star on the crown
    span(hy-s*6,hx+lag*0.2,hx+lag*0.2,"0")
  end

  local function drawWand(wx,wy,angle,spark)
    local tx=wx+cos(angle)*10
    local ty=wy+sin(angle)*10
    seg(wx,wy,tx,ty,0.5)
    if spark then
      stamp(tx-1,ty-1,STAR)
    else
      oval(tx,ty,1.3,1.3)
    end
  end

  local function drawPoof(px,py,r)
    for i=0,5 do
      local a=i*pi/3+frame*0.2
      oval(px+cos(a)*r*0.65,py+sin(a)*r*0.65,r*0.55,r*0.55)
    end
    oval(px,py,r*0.62,r*0.62,"0")
  end

  if not opts.no_floor then span(ground,1,cols) end

  local bx=x
  local footY=ground-1-lift
  local isFrog=action=="frog" and age>=20 and age<47
  local isPoof=action=="frog" and ((age>=16 and age<21) or (age>=46 and age<51))
  local upsideDown=action=="levitate" and age>=12 and age<38
  local blindHat=action=="hatdrop" and age>=4 and age<34

  if isPoof then
    -- Dramatic smoke cloud transformation!
    local r=age<25 and (8+sin((age-16)*pi/5)*5) or (8+sin((age-46)*pi/5)*5)
    drawPoof(bx,ground-12,r)
    stamp(bx-14,ground-22,STAR)
    stamp(bx+12,ground-20,STAR)
  elseif isFrog then
    -- Hilarious backfire: tiny bewildered frog wearing the HUGE oversized wizard hat!
    local fy=footY-5
    oval(bx,fy,6.5,4.6)
    -- Frog hind legs
    for d=-1,1,2 do
      seg(bx+d*5,fy+2,bx+d*9,footY-1,0.8)
      span(footY,bx+d*7,bx+d*10)
    end
    -- Big bulging frog eyes
    for d=-1,1,2 do
      oval(bx+d*3.4,fy-4,2.4,2.4)
      oval(bx+d*3.4,fy-4,1.3,1.3,"0")
      span(fy-4,bx+d*3.4,bx+d*3.4)
    end
    span(fy+1,bx-3,bx+3,"0")
    -- Giant wizard hat resting way too big on the tiny frog!
    drawHat(bx,fy-8.8,hatLag,false)
    if frame%12<8 then stamp(bx+11,fy-18,QMARK) end
  elseif blindHat then
    -- Giant hat slid all the way over his body: walking hat cone with stumbling feet!
    for d=-1,1,2 do
      local step=sin(stride+d*pi)*3.2
      seg(bx+d*3,ground-6,bx+d*3.5+step,ground-1,1.0)
      span(ground-1,bx+d*3.5+step-2,bx+d*3.5+step+2)
    end
    drawHat(bx,ground-7,hatLag*1.3,false)
    if frame%8<5 then stamp(bx+12,ground-24,QMARK) end
  elseif upsideDown then
    -- Hovering completely UPSIDE DOWN with kicking boots and dangling pointy hat!
    local cy=math.max(opts.no_sky and 28 or 16,footY-10)
    -- Kicking boots sticking straight up in the air!
    for d=-1,1,2 do
      local kick=sin(frame*0.95+d*pi)*3.5
      seg(bx+d*3,cy-7,bx+d*4.5+kick*0.4,cy-13+kick*0.5,1.0)
      oval(bx+d*4.5+kick*0.4,cy-14+kick*0.5,2.2,1.3)
    end
    -- Upside-down robe
    tri(bx-7.5,cy-7,bx+7.5,cy-7,bx,cy+4)
    span(cy-5,bx-5.5,bx+5.5,"0")
    -- Shadowed face + wide panicked glowing eyes
    oval(bx,cy+3,5.5,4.8)
    for d=-1,1,2 do
      oval(bx+d*2.4,cy+3,1.7,1.9,"0")
      span(cy+3,bx+d*2.4,bx+d*2.4)
    end
    -- Upside-down wizard hat dangling beneath!
    drawHat(bx,cy+7,sin(frame*0.4)*3,true)
    -- Frantically waving wand
    drawWand(bx+7,cy-1,sin(frame*0.7)*1.2,frame%4<2)
    stamp(bx-14,cy-12,BANG)
  else
    -- Standard articulated tiny wizard!
    local dir=yaw>=0 and 1 or -1
    local zapped=action=="storm" and age>=16 and age<26 and frame%4<2
    local jx=zapped and sin(frame*2.7)*1.6 or 0
    local wx=bx+jx
    local bowTilt=action=="bow" and sin(clamp(age/28,0,1)*pi)*6.5 or 0
    local snoozing=action=="snooze"

    -- Nimble little wizard boots
    if not snoozing then
      for d=-1,1,2 do
        local step=abs(vx)>0.15 and sin(stride)*d*3 or 0
        local fx=wx+d*3.2+step
        local fy=footY-math.max(0,step*0.6)
        seg(wx+d*2.5,footY-5,fx,fy,1.0)
        oval(fx+dir*0.8,fy-0.6,2.1,1.2)
      end
    end

    -- Bell-shaped wizard robe with crisp white magic hem stripe!
    local robeTop=footY-(snoozing and 11 or 16)+bowTilt*0.5
    local robeBot=footY-(snoozing and 1 or 4)
    tri(wx,robeTop-2,wx-8.5,robeBot,wx+8.5,robeBot)
    span(robeBot-2,wx-6.8,wx+6.8,"0")

    -- Shadowed face under the giant brim with TWO BRIGHT GLOWING EYES!
    local hx=wx+yaw*1.8+bowTilt*0.7
    local hy=robeTop-2.5+bowTilt*0.8
    oval(hx,hy,5.8,5.0)
    local blink=snoozing or frame%47<2
    local happy=action=="firework" and age>=22
    local shocked=zapped or (action=="portal" and age>=25)
    for d=-1,1,2 do
      local ex=hx+d*2.5+yaw*1.0
      local ey=hy-0.3
      if blink then
        span(ey,ex-1.4,ex+1.4,"0")
      elseif happy then
        span(ey,ex-1.6,ex+1.6,"0"); span(ey-1,ex-0.6,ex+0.6,"0")
      elseif shocked then
        oval(ex,ey,2.0,2.1,"0"); span(ey,ex,ex)
      else
        oval(ex,ey,1.6,2.0,"0")
      end
    end

    -- Giant floppy wizard hat!
    local hatY=hy-4.2+(snoozing and 1.8 or 0)
    local lag=snoozing and 4 or (hatLag+bowTilt*1.1)
    drawHat(hx,hatY,lag,false)
    if action=="bow" and bowTilt>2.5 then
      stamp(wx-13,hatY-6,STAR); stamp(wx+15,hatY-4,STAR)
    end

    -- Magic wand + expressive casting hand!
    if snoozing then
      -- Wand resting on the desk beside snoozing wizard
      drawWand(wx+9,ground-1,-0.15,false)
      stamp(hx+11,hatY-8-(frame%16)*0.4,ZZZ)
    else
      local wave=action=="frog" and (-1.1+sin(frame*0.8)*0.7)
        or action=="portal" and (age<25 and (-0.4+sin(frame*0.6)*0.4) or 0.4)
        or action=="firework" and (-1.4)
        or action=="storm" and (age<15 and -1.2 or 0.5)
        or action=="bow" and (-0.3+bowTilt*0.2)
        or (-0.6+sin(frame*0.25)*0.3)
      local spark=action=="frog" or (action=="portal" and age<25) or (action=="firework" and age<24) or (action=="storm" and age<15)
      local armX=wx+(dir>=0 and 6 or -6)
      local armY=robeTop+3
      local ang=dir>=0 and wave or (pi-wave)
      drawWand(armX,armY,ang,spark)
    end

    -- Spell props & backfire spectacles!
    if action=="portal" then
      local px,py=68,ground-14
      if age<34 then
        -- Swirling tall magic portal!
        local r=clamp(age*0.8,2,8.5)
        oval(px,py,r*0.75,r*1.45)
        oval(px,py,math.max(1,r*0.45),math.max(1,r*0.95),"0")
        for i=1,4 do
          local a=frame*0.35+i*pi/2
          span(py+sin(a)*r*1.2,px+cos(a)*r*0.7,px+cos(a)*r*0.7)
        end
      end
      if age>=22 then
        -- Out pops ONE SINGLE OLD BOOT!
        local t=clamp((age-22)/8,0,1)
        local btx=px-t*14
        local bty=py+t*(ground-py-2)-sin(t*pi)*8
        rect(btx-2,bty-7,btx+2,bty)
        rect(btx-5,bty-3,btx+2,bty)
        span(bty-5,btx-1,btx+1,"0")
        if age>=26 and age<46 then stamp(hx-1,hatY-17,QMARK) end
      end
    elseif action=="storm" then
      -- Grumpy personal raincloud zapping Hex's own hat!
      local cx,cy=wx,opts.no_sky and 16 or 9
      oval(cx-6,cy+1.5,5.5,3.2); oval(cx+6,cy+1.5,5.5,3.2)
      oval(cx-1,cy-0.5,6.5,4.2); oval(cx+3,cy,5,3.5)
      span(cy+4,cx-10,cx+10)
      for i=1,5 do
        local rx=cx-8+i*3
        local ry=cy+6+((frame*2+i*5)%math.max(1,hatY-cy-10))
        seg(rx,ry,rx-1,ry+2.5,0)
      end
      if age>=16 and age<26 and frame%4<2 then
        -- Jagged lightning bolt right onto the hat tip!
        seg(cx,cy+4,cx-3,cy+10,0.4)
        seg(cx-3,cy+10,cx+2,cy+11,0.4)
        seg(cx+2,cy+11,hx,hatY-11,0.4)
      elseif age>=26 then
        -- Little smoke puffs rising from singed hat!
        for i=1,2 do
          local p=(age+i*5)%12
          oval(hx+sin(p*0.5)*2,hatY-14-p*0.4,1.2,1)
        end
      end
    elseif action=="firework" then
      if age<20 then
        -- Rising sparkling rocket trail
        local ry=ground-14-age*1.4
        stamp(wx+15,ry,STAR)
        span(ry+4,wx+16,wx+16)
      else
        -- Bursting ring of celebratory stars!
        local t=age-20
        local r=2+t*0.55
        local fy0=opts.no_sky and 24 or 13
        for i=0,7 do
          local a=i*pi/4+t*0.06
          local sx=wx+12+cos(a)*r
          local sy=fy0+sin(a)*r*0.7
          if i%2==0 then stamp(sx-1,sy-1,STAR) else span(sy,sx,sx) end
        end
      end
    elseif action=="orb" then
      -- Glowing crystal ball on a tiny pedestal!
      local ox,oy=wx+16,ground-9
      rect(ox-3,ground-3,ox+3,ground-1)
      oval(ox,oy,5.5,5.5)
      oval(ox,oy,4.0,4.0,"0")
      local sa=frame*0.28
      oval(ox+cos(sa)*1.8,oy+sin(sa)*1.8,1.2,1.2)
      if frame%8<4 then stamp(ox-1,oy-10,STAR) end
    end
  end

  return grid
end
local function draw(opts)
  opts=opts or {}
  local cols,scale=opts.cols or 100,opts.scale or 4
  local x0,y0=opts.x or 0,opts.y or 24
  local rows=opts.rows or math.min(60,(hub.height-y0-20)//scale)
  local grid={}
  for i=1,rows do grid[i]=string.rep("0",cols) end
  draw_into(grid,opts)
  return {type="grid",x=x0,y=y0,cols=cols,rows=rows,scale=scale,cells=table.concat(grid)}
end
local function view()
  return {
    draw(),
    {text="HEX",x=8,y=2},
    {text=caption,x=70,y=2,width=hub.width-78,align="right"},
  }
end
return {
  name="Hex",interval=100,step=update,draw=draw,draw_into=draw_into,set_mood=set_mood,
  anchor=function() return {x=round(x)} end,
  caption=function() return pinText or caption end,
  render=function(e) update(e); return view() end,
}
