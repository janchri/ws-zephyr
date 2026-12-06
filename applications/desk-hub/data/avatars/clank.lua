-- Name: Clank
-- An over-caffeinated desk robot with a CRT face, spring neck and questionable firmware.
local moves={
  {"boot",32,"Booting chaos OS..."},
  {"zoom",44,"Important business!"},
  {"radio",36,"Incoming beep-boop"},
  {"juggle",48,"Look, no hands!"},
  {"overload",46,"Too much coffee!!"},
  {"crash",38,"Tried rebooting?"},
  {"rave",44,"Beep-boop beats"},
  {"scan",42,"Scan: 100% dust"},
  {"peek",36,"Checking your code"},
  {"charge",40,"Recharging... zzz"},
}
local sin,cos,abs,pi=math.sin,math.cos,math.abs,math.pi
local function round(n) return math.floor(n+0.5) end
local function clamp(n,a,b) return math.max(a,math.min(b,n)) end

local visit,frame,age=1,0,0
local action,duration,caption=table.unpack(moves[1])
local calm,pinned,pinText,moodAlt=false,nil,nil,0
local moodMap={
  cheer={{"rave",44,"Beep-boop beats"},{"juggle",44,"Look, no hands!"}},
  rain={{"charge",40,"Waterproof mode"},{"radio",36,"Checking radar..."}},
  hurry={{"zoom",44,"Turbo mode!"},{"radio",32,"Incoming beep-boop"}},
  alert={{"overload",46,"Too much coffee!!"},{"rave",38,"Alert!! Alert!!"}},
  sleep={{"charge",40,"Recharging... zzz"}},
}
local embedSkip={scan=true,crash=true}
local ambKeep={boot=true,peek=true,radio=true,juggle=true,rave=true}
local x,target,vx,lean=50,50,0,0
local headPop,antTip,stride,bounce=0,0,0,0
local armL,armR,sit=0,0,0
local NOTE={"00110","00101","00100","11100","11100"}
local SPARK={"101","010","101"}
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
  if m=="calm" then calm=true; pinned=nil; pinText=text; choose("charge",140,text or "Standby...",54)
  elseif m=="lively" then calm=false; pinned=nil; pinText=nil; age=duration
  elseif m=="idle" or not m then calm=false; pinned=nil; pinText=nil; age=duration
  elseif moodMap[m] then
    pinned=m; pinText=text
    local mm=pickMood(m)
    local dest=mm[1]=="zoom" and (x<46 and 64 or 24) or mm[1]=="charge" and 54 or 50
    choose(mm[1],mm[2],text or mm[3],dest)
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
      local dest=ctx.focus_x and clamp(ctx.focus_x,20,64) or (mm[1]=="zoom" and (x<46 and 64 or 24) or mm[1]=="charge" and 54 or 50)
      choose(mm[1],mm[2],pinText or mm[3],dest)
    elseif calm and action~="charge" then
      choose("charge",140,"Standby...",ctx.focus_x and clamp(ctx.focus_x,20,56) or 54)
    else
      local m
      for _=1,#moves do
        visit=visit%#moves+1
        m=moves[visit]
        if (not ctx.ambient or ambKeep[m[1]]) and (not ctx.embedded or not embedSkip[m[1]]) then break end
      end
      local dest=ctx.focus_x and clamp(ctx.focus_x,20,64) or x
      if not ctx.focus_x then
        if m[1]=="zoom" then dest=x<46 and 64 or 24
        elseif m[1]=="juggle" or m[1]=="rave" or m[1]=="peek" then dest=50
        elseif m[1]=="scan" then dest=34
        elseif m[1]=="charge" then dest=54 end
      end
      choose(m[1],m[2],m[3],dest)
    end
  end
  if ctx.focus_x then
    target=clamp(ctx.focus_x,20,action=="charge" and 56 or 64)
  end

  local delta=target-x
  local spd=action=="zoom" and 2.1 or 1.0
  local wantVx=clamp(delta*0.22,-spd,spd)
  vx=vx+(wantVx-vx)*0.26
  x=clamp(x+vx,18,64)
  stride=stride+abs(vx)*0.6

  local wantLean=action=="zoom" and clamp(vx*2.5,-4,4)
    or (action=="crash" and age<30) and 5.5
    or 0
  lean=lean+(wantLean-lean)*0.24

  -- Spring-loaded head pop on overload!
  local wantPop=0
  if action=="overload" then
    if age>=16 and age<38 then
      local t=age-16
      wantPop=5.5+sin(t*0.75)*2.0*math.exp(-t*0.09)
    end
  elseif action=="boot" and age>10 then
    wantPop=1.5*sin((age-10)*0.4)*math.exp(-(age-10)*0.12)
  end
  headPop=headPop+(wantPop-headPop)*0.45

  -- Antenna trails inertia + wobbles
  local wantAnt=-vx*2.2+sin(frame*0.35)*(action=="radio" and 3.5 or 0.9)
  antTip=antTip+(wantAnt-antTip)*0.28

  local wantBounce=action=="rave" and 3.2*abs(sin(frame*0.48))
    or action=="zoom" and abs(sin(stride))*1.4
    or 0
  bounce=bounce+(wantBounce-bounce)*0.38

  local wantSit=(action=="charge" or (action=="crash" and age<30)) and 1 or 0
  sit=sit+(wantSit-sit)*0.22

  local wantL=action=="rave" and (frame%10<5 and -7 or 2)
    or action=="juggle" and sin(frame*0.55)*5-4
    or action=="overload" and -6
    or action=="radio" and -5
    or action=="peek" and -3
    or 2
  local wantR=action=="rave" and (frame%10<5 and 2 or -7)
    or action=="juggle" and -sin(frame*0.55)*5-4
    or action=="overload" and -6
    or action=="scan" and -4
    or action=="peek" and -3
    or 2
  armL=armL+(wantL-armL)*0.34
  armR=armR+(wantR-armR)*0.34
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
  local function rrect(cx,cy,rx,ry,ink)
    rect(cx-rx+1,cy-ry,cx+rx-1,cy+ry,ink)
    rect(cx-rx,cy-ry+1,cx+rx,cy+ry-1,ink)
  end
  local function oval(cx,cy,rx,ry,ink)
    if rx<0.4 or ry<0.4 then return end
    for y=math.ceil(cy-ry),math.floor(cy+ry) do
      local dx=rx*math.sqrt(math.max(0,1-((y-cy)/ry)^2))
      span(y,cx-dx,cx+dx,ink)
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

  if not opts.no_floor then span(ground,1,cols) end

  -- Shake before overload pop!
  local shake=(action=="overload" and age<16) and sin(frame*2.7)*(age*0.14) or 0
  local bx=x+shake
  local footY=ground-1-bounce
  local torsoY=footY-10+sit*3.5
  local torsoX=bx+lean*0.45

  -- Power cord plugged into the right edge when charging
  if action=="charge" then
    for i=0,18 do
      local u=i/18
      local cx=torsoX+8+u*18
      local cy=torsoY+3+sin(u*pi*2)*2.5+u*4
      span(cy,cx,cx)
    end
    rect(torsoX+25,ground-4,torsoX+28,ground-1)
  end

  -- Exhaust puffs while zooming!
  if action=="zoom" and abs(vx)>0.8 then
    local ed=vx>0 and -1 or 1
    for i=1,3 do
      local p=(frame+i*4)%12
      oval(bx+ed*(10+p*1.4),footY-2-p*0.4,math.max(0.7,2.4-p*0.15),math.max(0.7,2-p*0.12))
    end
  end

  -- Legs & chunky robot boots (wheels roll when zooming)
  for d=-1,1,2 do
    local step=abs(vx)>0.2 and sin(stride)*d*2.5 or 0
    local lx=bx+d*4+step
    local ly=footY-math.max(0,step*0.4)
    if sit>0.5 then
      -- Sitting legs sticking slightly forward
      seg(torsoX+d*4,torsoY+5,bx+d*7,ground-2,1)
      rect(bx+d*7-2,ground-4,bx+d*7+2,ground-1)
    else
      seg(torsoX+d*3.5,torsoY+5,lx,ly-2,1)
      rrect(lx,ly-1,2.6,1.6)
    end
  end

  -- Stout tin torso + chest indicator window
  rrect(torsoX,torsoY,7.5,5.5)
  rect(torsoX-4.5,torsoY-2.5,torsoX+4.5,torsoY+2.5,"0")
  -- Animated chest telemetry bar
  local bars=action=="overload" and 4
    or action=="rave" and (1+(frame%4))
    or action=="charge" and (1+((age//6)%4))
    or 2
  for i=0,3 do
    local rx=torsoX-3.5+i*2.2
    if i<bars then rect(rx,torsoY-1,rx+1,torsoY+1.5)
    else span(torsoY+1.5,rx,rx+1) end
  end

  -- Articulated arms with U-shaped robot pincers
  for d=-1,1,2 do
    local aOff=d==-1 and armL or armR
    local sx,sy=torsoX+d*8,torsoY-1.5
    local ex,ey=sx+d*4,sy+aOff*0.5+1
    local hx,hy=ex+d*2.5,ey+aOff*0.65
    seg(sx,sy,ex,ey,0.7)
    seg(ex,ey,hx,hy,0.7)
    -- Pincer claw
    span(hy-1,hx-1,hx+1)
    span(hy+1,hx-1,hx+1)
    span(hy,hx-d,hx-d)
  end

  -- Coiled spring neck (stretches visibly on overload!)
  local headScale=action=="peek" and 1.18 or 1
  local neckTop=torsoY-6-headPop
  local headRx=11*headScale
  local headRy=8*headScale
  local headX=torsoX+lean*0.9
  local headY=neckTop-headRy+1
  local coils=headPop>2 and 5 or 2
  for i=0,coils*4 do
    local u=i/(coils*4)
    local ny=torsoY-5.5-u*(headPop+2)
    local nx=torsoX+(headX-torsoX)*u+sin(u*coils*pi*2)*(headPop>2 and 2.8 or 1.2)
    span(ny,nx-0.6,nx+0.6)
  end

  -- Antenna on top of CRT head
  local ax,ay=headX,headY-headRy
  local tipX,tipY=ax+antTip,ay-6.5
  seg(ax,ay,tipX,tipY,0.5)
  oval(tipX,tipY,1.8,1.8)
  if action=="radio" or (action=="overload" and age%4<2) then
    -- Crackling signal waves / sparks around antenna bulb
    for r=1,2 do
      local rad=4+((frame+r*4)%8)
      for d=-1,1,2 do
        span(tipY-2,tipX+d*rad,tipX+d*rad)
        span(tipY,tipX+d*(rad+1),tipX+d*(rad+1))
        span(tipY+2,tipX+d*rad,tipX+d*rad)
      end
    end
  end

  -- Side ear knobs on the CRT head
  rect(headX-headRx-2,headY-2,headX-headRx,headY+2)
  rect(headX+headRx,headY-2,headX+headRx+2,headY+2)

  -- Steam plumes shooting from ears right before/during overload pop!
  if action=="overload" and age>=8 and age<32 then
    for d=-1,1,2 do
      for i=1,3 do
        local p=(age+i*3)%10
        oval(headX+d*(headRx+4+p*1.2),headY-p*0.6,1.2+p*0.14,1+p*0.1)
      end
    end
  end

  -- CRT Head casing + bright white screen interior!
  rrect(headX,headY,headRx,headRy)
  rrect(headX,headY,headRx-2.2,headRy-2.2,"0")

  -- Expressive CRT Face (black pixels on white screen!)
  local look=action=="juggle" and sin(frame*0.55)*2.2
    or action=="scan" and 2
    or clamp(vx*1.4,-2,2)
  local blink=frame%43<2
  if action=="boot" and age<18 then
    -- Power-on horizontal scanline + blinking boot dots (never blank!)
    if age<6 then span(headY,headX-7,headX+7)
    else
      local dots=1+((age//3)%3)
      for i=0,dots-1 do
        rect(headX-5.5+i*4.5,headY-1,headX-3.5+i*4.5,headY+1)
      end
    end
  elseif action=="rave" then
    -- Live bouncing 5-bar audio equalizer inside the CRT face!
    for i=-2,2 do
      local h=2+round(abs(sin(frame*0.55+i*1.3))*7)
      local ex=headX+i*3.2
      rect(ex-0.8,headY+4.5-h,ex+0.8,headY+4.5)
    end
    -- Floating music notes
    for i=1,2 do
      local p=(age*1.3+i*11)%24
      stamp(headX+(i==1 and -19 or 14)+sin(p*0.3)*2,headY-6-p*0.5,NOTE)
    end
  elseif action=="charge" then
    -- Animated battery charging bar on face
    rect(headX-6,headY-3,headX+5,headY+3)
    rect(headX-5,headY-2,headX+4,headY+2,"0")
    rect(headX+6,headY-1,headX+7,headY+1)
    local lvl=1+((age//8)%4)
    for i=0,lvl-1 do rect(headX-4+i*2.2,headY-1,headX-2.8+i*2.2,headY+1) end
    stamp(headX+12,headY-10-(frame%14)*0.4,ZZZ)
  elseif action=="crash" and age<30 then
    -- Dramatic X _ X crash face + tiny curling smoke wisp
    for d=-1,1,2 do
      local ex=headX+d*4.2
      seg(ex-1.5,headY-2.5,ex+1.5,headY+0.5,0)
      seg(ex+1.5,headY-2.5,ex-1.5,headY+0.5,0)
    end
    span(headY+3,headX-2.5,headX+2.5)
    for i=1,3 do
      local p=(age+i*5)%15
      oval(headX+6+sin(p*0.5)*2,headY-headRy-2-p*0.6,1.2,1)
    end
  elseif action=="overload" then
    if age<16 then
      -- Crisp flashing ! ! warning eyes
      if frame%4<3 then
        for d=-1,1,2 do
          rect(headX+d*4-0.6,headY-4,headX+d*4+0.6,headY-0.8)
          rect(headX+d*4-0.6,headY+1.8,headX+d*4+0.6,headY+3)
        end
      end
    else
      -- Dizzy spiral/ring eyes after spring-pop!
      for d=-1,1,2 do
        local ex=headX+d*4.2
        oval(ex,headY-1,2.5,2.5)
        oval(ex,headY-1,1.2,1.2,"0")
        local a=frame*0.7*d
        span(headY-1+sin(a),ex+cos(a),ex+cos(a))
      end
      -- Wavy mouth
      for dx=-3,3 do span(headY+3+round(sin(dx+frame*0.5)*0.8),headX+dx,headX+dx) end
    end
  elseif action=="scan" then
    -- Visor eye bar sweeping left-right + conical laser beam inspecting a fuzzy dust bunny!
    local sweep=sin(frame*0.24)*5
    rect(headX-6,headY-2,headX+6,headY+1)
    rect(headX+sweep-1.5,headY-1.5,headX+sweep+1.5,headY+0.5,"0")
    local dustX=65
    local beamX=dustX+sin(frame*0.24)*9
    for s=1,16 do
      local u=s/16
      local lx=headX+headRx+1+(beamX-(headX+headRx+1))*u
      local ly=headY-0.5+((ground-1)-(headY-0.5))*u
      if (s+frame)%2==0 then span(ly,lx-u*3.5,lx+u*3.5) end
    end
    oval(dustX,ground-2.2,2.2,1.6)
    span(ground-4,dustX-2,dustX-2); span(ground-4,dustX+2,dustX+2)
  else
    -- Standard super-expressive CRT eyes + smile!
    for d=-1,1,2 do
      local ex=headX+d*4.2*headScale+look
      local ey=headY-1
      if blink then
        span(ey,ex-2,ex+2)
      elseif action=="radio" and d==1 then
        oval(ex,ey,2.5,2.5); oval(ex,ey,1.1,1.1,"0")
      else
        local erx=action=="peek" and 2.6 or 1.8
        local ery=action=="peek" and 3.0 or 2.2
        rrect(ex,ey,erx,ery)
        -- Tiny crisp white eye highlight
        span(ey-1,ex-0.6,ex-0.6,"0")
      end
    end
    -- Mouth
    if action=="zoom" or action=="juggle" then
      span(headY+3,headX-2,headX+2)
      span(headY+2,headX-3,headX-3); span(headY+2,headX+3,headX+3)
    elseif action=="radio" then
      oval(headX,headY+3,1.5,1.5)
    else
      span(headY+3,headX-2,headX+2)
    end
  end

  -- Juggling 3 flying bolts in a crisp overhead cascade!
  if action=="juggle" then
    for i=0,2 do
      local a=frame*0.26+i*2*pi/3
      local jx=headX+cos(a)*17
      local jy=headY-10-abs(sin(a))*9
      oval(jx,jy,2.0,2.0)
      span(jy,jx,jx,"0")
    end
  end

  -- Spark burst when overload first pops
  if action=="overload" and age>=15 and age<23 then
    stamp(headX-14,headY-8,SPARK)
    stamp(headX+12,headY-8,SPARK)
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
    {text="CLANK",x=8,y=2},
    {text=caption,x=70,y=2,width=hub.width-78,align="right"},
  }
end
return {
  name="Clank",interval=100,step=update,draw=draw,draw_into=draw_into,set_mood=set_mood,
  anchor=function() return {x=round(x)} end,
  caption=function() return caption end,
  render=function(e) update(e); return view() end,
}
